#pragma once
// Original bounded cooked MIC Diffuse-parameter and Texture2D mip decoder.
// It retains authentic BC texture bytes, not the unqualified parent
// material shader graph. Direct source identity is never substituted.
#include "wotc_static_scene.hpp"
#include "wotc_logical_reader.hpp"
namespace xcom_native {
struct ResourceTag{
 std::string field,kind,extra;uint32_t index=0;std::span<const uint8_t> data;
};
inline NameRef resource_name(const PackageMetadata&m,Cursor&c){auto i=c.i32(),n=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&n>=0,"resource name");return {m.nameTable[i],n};}
inline std::vector<ResourceTag> resource_tags(const PackageMetadata&m,Cursor&c){
 std::vector<ResourceTag> out;
 for(;;){
  auto f=resource_name(m,c);auto name=ascii_name(m,f);require(!f.instance,"resource tag number");if(name=="None")break;
  auto t=resource_name(m,c);require(!t.instance,"resource type number");auto kind=ascii_name(m,t);
  auto n=c.u32(),i=c.u32();require(out.size()<4096&&n<=4u*1024*1024,"resource property extent");
  std::string extra;if(kind=="StructProperty"||kind=="ByteProperty"){auto x=resource_name(m,c);require(!x.instance,"resource extra type number");extra=ascii_name(m,x);}
  if(kind=="BoolProperty"){require(n==0,"resource bool width");n=1;}
  c.need(n);out.push_back({name,kind,extra,i,c.b.subspan(c.p,n)});c.skip(n);
 }
 return out;
}
inline std::string resource_kind(const PackageMetadata&m,int32_t r){
 require(r!=0,"resource missing identity");
 if(r>0){auto [pkg,cls]=world_class_identity(m,m.object(r).cls);require(pkg=="Engine","resource class package");return cls;}
 auto&i=m.object(r);require(exact_world_name(m,i.classPackage,"Engine"),"resource import class package");return ascii_name(m,i.className);
}
inline int32_t object_tag(const PackageMetadata&m,const ResourceTag&t){require(t.kind=="ObjectProperty"&&t.data.size()==4&&t.index==0,"resource object tag");Cursor c{t.data};auto r=c.i32();if(r)m.object(r);return r;}
struct DiffuseMaterial{int32_t material=0,parent=0,texture=0,declaringMaterial=0;bool explicitNull=false;};
inline DiffuseMaterial diffuse_material(const PackageMetadata&m,int32_t material,const std::function<std::vector<uint8_t>(int32_t)>&payload){
 DiffuseMaterial out;out.material=material;std::set<int32_t> visited;
 for(auto r=material;r>0;){
  require(visited.size()<16&&visited.insert(r).second,"material parent cycle");auto kind=resource_kind(m,r);
  if(kind=="Material")break;
  require(kind=="MaterialInstanceConstant","unqualified material instance class");
  auto bytes=payload(r);require(bytes.size()<=65536&&bytes.size()>=12,"material instance payload");Cursor c{bytes,4};
  int32_t parent=0;std::optional<int32_t> selected;std::set<std::string> names;
  for(auto t:resource_tags(m,c)){
   if(t.field=="Parent"){require(!parent,"material duplicate parent");parent=object_tag(m,t);require(parent!=0,"material parent ref");auto k=resource_kind(m,parent);require(k=="Material"||k=="MaterialInstanceConstant","material parent class");}
   else if(t.field=="TextureParameterValues"){
    require(t.kind=="ArrayProperty"&&t.index==0,"texture parameter array");Cursor a{t.data};auto count=a.u32();require(count<=1024,"texture parameter count");
    for(uint32_t j=0;j<count;++j){
     std::optional<std::string> param;int32_t value=0;bool valueSet=false;
     for(auto p:resource_tags(m,a)){
      if(p.field=="ParameterName"){require(!param&&p.kind=="NameProperty"&&p.data.size()==8&&p.index==0,"texture parameter name");Cursor n{p.data};auto nr=resource_name(m,n);require(!nr.instance,"texture parameter number");param=ascii_name(m,nr);}
      else if(p.field=="ParameterValue"){require(!valueSet,"texture parameter duplicate ref");value=object_tag(m,p);valueSet=true;}
      else require(p.field=="ExpressionGUID"&&p.kind=="StructProperty"&&p.extra=="Guid"&&p.data.size()==16,"texture parameter unqualified field");
     }
     require(param&&names.insert(*param).second,"texture parameter duplicate/name");
     if(*param=="Diffuse")selected=value;
    }
    require(a.p==a.b.size(),"texture parameter endpoint");
   }
  }
  if(r==material)out.parent=parent;
  if(selected&&*selected){out.declaringMaterial=r;if(resource_kind(m,*selected)=="Texture2D")out.texture=*selected;break;}else if(selected)out.explicitNull=true;
  r=parent;
 }
 return out;
}
struct TextureMip{int32_t ref=0;uint32_t width=0,height=0,index=0,flags=0,packed=0,offset=0,raw=0,blockBytes=0;bool srgb=true;std::string cache,format;std::vector<uint8_t> data;};
using TextureDecode=std::function<std::vector<uint8_t>(const std::string&,uint64_t,std::span<const uint8_t>,size_t)>;
inline TextureMip selected_diffuse_mip(const PackageMetadata&m,int32_t ref,std::span<const uint8_t> bytes,bool allowBC5=false){
 require(ref>0&&resource_kind(m,ref)=="Texture2D"&&bytes.size()==m.object(ref).size&&bytes.size()<=4u*1024*1024,"texture object extent");
 TextureMip out;out.ref=ref;Cursor c{bytes,4};uint32_t sx=0,sy=0;std::set<std::string> seen;
 for(auto t:resource_tags(m,c)){
  if(t.field=="SizeX"||t.field=="SizeY"){require(t.kind=="IntProperty"&&t.data.size()==4&&t.index==0&&seen.insert(t.field).second,"texture dimensions tag");Cursor v{t.data};(t.field=="SizeX"?sx:sy)=v.u32();}
  else if(t.field=="Format"||t.field=="TextureFileCacheName"){
   require(t.kind==(t.field=="Format"?"ByteProperty":"NameProperty")&&t.data.size()==8&&seen.insert(t.field).second,"texture format/cache tag");Cursor v{t.data};auto n=resource_name(m,v);require(!n.instance,"texture format/cache number");(t.field=="Format"?out.format:out.cache)=ascii_name(m,n);
  }else if(t.field=="SRGB"){require(t.kind=="BoolProperty"&&t.data.size()==1&&t.data[0]<=1&&seen.insert(t.field).second,"texture SRGB tag");out.srgb=t.data[0];}
 }
 require(sx>0&&sy>0&&sx<=16384&&sy<=16384&&(out.format=="PF_DXT1"||out.format=="PF_DXT5"||(allowBC5&&out.format=="PF_BC5")),"unqualified diffuse format/dimensions");
 out.blockBytes=out.format=="PF_DXT1"?8:16;
 require(c.u32()==0&&c.u32()==0&&c.u32()==0,"Texture2D uncooked source art");auto sourceOffset=c.u32();require(sourceOffset==m.object(ref).offset+c.p,"texture source art logical extent");
 auto count=c.u32();require(count>0&&count<=16,"texture mip count");
 for(uint32_t i=0;i<count;++i){
  auto flags=c.u32(),raw=c.u32(),packed=c.u32(),offset=c.u32();size_t inlineStart=c.p;
  if(flags==0){require(raw==packed&&raw<=4u*1024*1024&&offset==m.object(ref).offset+c.p,"texture inline bulk extent");c.skip(packed);}
  else if(flags==0x21)require(raw==0&&packed==UINT32_MAX&&offset==UINT32_MAX,"texture unused mip sentinel");
  else require(flags==0x101&&raw>0&&packed>24&&packed<=16u*1024*1024,"texture external bulk profile");
  auto w=c.u32(),h=c.u32();require(w==std::max(4u,sx>>i)&&h==std::max(4u,sy>>i),"texture mip dimensions");
  if(flags==0x21)continue;
  require(uint64_t((w+3)/4)*((h+3)/4)*out.blockBytes==raw,"texture BC byte count");
  if(std::max(w,h)>1024)continue;
  out.width=w;out.height=h;out.raw=raw;out.packed=packed;out.offset=offset;out.flags=flags;out.index=i;
  if(!flags)out.data.assign(bytes.begin()+inlineStart,bytes.begin()+inlineStart+raw);
  return out;
 }
 throw std::invalid_argument("no qualified selected diffuse mip");
}
inline std::string texture_cache_file(const std::string& token){
 if(token=="World_XPACK_")return "world_xpack_.tfc";
 if(token=="World-a_XPACK_")return "world-a_xpack_.tfc";
 if(token=="Textures_XPACK_")return "textures_xpack_.tfc";
 if(token=="Lighting")return "lighting.tfc";
 if(token=="Lighting_XPACK_")return "lighting_xpack_.tfc";
 if(token=="World")return "world.tfc";
 throw std::invalid_argument("unqualified TextureFileCacheName");
}
inline void decode_diffuse_cache(TextureMip&tex,const std::string& directory,std::map<std::string,std::unique_ptr<OpenedPackage>>&files,const TextureDecode& decode){
 if(!tex.flags){require(tex.data.size()==tex.raw,"texture inline data");return;}
 auto name=texture_cache_file(tex.cache);auto&source=files[name];if(!source)source=std::make_unique<OpenedPackage>(directory+"/"+name);
 require(tex.offset<=source->revision().size&&tex.packed<=source->revision().size-tex.offset,"TFC mip extent");
 auto read=[&](uint64_t at,std::span<uint8_t> b){return at<=tex.packed&&b.size()<=tex.packed-at&&source->read(tex.offset+at,b);};
 auto chunks=read_outer_wrapper(read,tex.packed);require(chunks.logicalEnd==tex.raw&&chunks.blocks.size()==1,"TFC mip wrapper/raw extent");auto block=chunks.blocks.front();
 require(!block.equalExtent&&block.raw==tex.raw,"TFC compressed mip exact block");
 std::vector<uint8_t> compressed(block.packed);require(read(block.physical,compressed),"TFC block source read");
 auto data=decode(name,tex.offset+block.physical,compressed,block.raw);require(data.size()==tex.raw,"TFC exact decoder output");source->verify();tex.data=std::move(data);
}
struct DiffuseBinding{int32_t component=0,section=0,material=0,declaringMaterial=0,texture=0,parent=0;};
struct DiffuseResources{std::map<int32_t,TextureMip> textures;std::vector<DiffuseBinding> bindings;};
inline DiffuseResources load_actual_diffuse(const PackageMetadata&m,const ScriptBindings&b,const StaticScene&scene,const ComponentPreloadArena&components,const StaticMeshArena& meshes,const std::function<std::vector<uint8_t>(int32_t)>&payload,const std::string& directory,const TextureDecode&decode){
 auto textureClass=b.root_class(1,"Texture2D");require(textureClass.has_value(),"texture class CDO");
 std::optional<bool> srgbDefault;
 auto line=world_ancestry(b,*textureClass);std::reverse(line.begin(),line.end());
 for(auto cl:line){
  auto& pm=b.package(cl.source).meta;auto cd=class_default_ref(pm,cl.object,b.payload(cl));auto bytes=b.payload({cl.source,cd});Cursor c{bytes,4};
  for(auto t:resource_tags(pm,c))if(t.field=="SRGB"){require(t.kind=="BoolProperty"&&t.data.size()==1&&t.data[0]<=1,"texture CDO SRGB flag");srgbDefault=bool(t.data[0]);}
 }
 require(srgbDefault==true,"unqualified texture SRGB default");
 DiffuseResources out;std::map<int32_t,DiffuseMaterial> materials;std::map<std::string,std::unique_ptr<OpenedPackage>> caches;size_t total=0;
 for(auto& v:scene.instances){
  std::vector<int32_t> override;
  for(auto&p:components.records.at(v.component).properties)if(ascii_name(m,p.name)=="Materials"){require(p.kind=="ArrayProperty"&&override.empty(),"component material overrides");override=p.refs;}
  auto& sections=meshes.meshes.at(v.mesh).sections;
  for(size_t j=0;j<sections.size();++j){
   int32_t material=j<override.size()&&override[j]?override[j]:sections[j].material;
   auto k=resource_kind(m,material);require(k=="Material"||k=="MaterialInstanceConstant","component selected material class");
   if(!materials.contains(material))materials.emplace(material,diffuse_material(m,material,payload));
   auto& a=materials.at(material);DiffuseBinding binding{v.component,int32_t(j),material,a.declaringMaterial,a.texture,a.parent};out.bindings.push_back(binding);
   if(a.texture<=0||out.textures.contains(a.texture))continue;
   auto t=selected_diffuse_mip(m,a.texture,payload(a.texture));require(total+t.raw<=64u*1024*1024&&out.textures.size()<128,"texture arena budget");decode_diffuse_cache(t,directory,caches,decode);total+=t.raw;out.textures.emplace(a.texture,std::move(t));
  }
 }
 return out;
}
}
