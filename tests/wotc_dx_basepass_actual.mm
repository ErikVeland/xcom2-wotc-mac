#include "../src/wotc_diffuse_resources.hpp"
#include "wotc_dx_basepass_metal.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
#include <filesystem>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=7)return 1;
 try{
 std::vector<std::unique_ptr<LogicalReader>> readers;std::vector<ScriptPackage> sources;
 auto decoder=[](size_t i){return [i](uint32_t flag,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<i<<' '<<flag<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();std::string status;std::getline(std::cin,status);
  if(status!="OK")throw std::runtime_error("decoder refusal");std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 };};
 const char*aliases[]={"Core","Engine","XComGame"};
 for(size_t i=0;i<3;++i){
  auto r=std::make_unique<LogicalReader>(argv[i+1],decoder(i),4u*1024*1024,PackageLayout::outerWrapper);
  auto h=r->metadata_header();auto m=read_wotc_header(h,r->map().logicalEnd);
  std::vector<std::pair<uint32_t,uint32_t>> extents;for(auto&o:m.exports)extents.push_back({o.offset,o.size});auto ptr=r.get();
  sources.push_back({aliases[i],std::move(m),[ptr,extents=std::move(extents)](int32_t r){auto [off,size]=extents.at(size_t(r-1));return ptr->read(off,size);}});readers.push_back(std::move(r));
 }
 ScriptBindings bindings(std::move(sources));
 LogicalReader map(argv[4],decoder(3),8u*1024*1024,PackageLayout::internalChunks);
 auto m=read_wotc_header(map.metadata_header(),map.map().logicalEnd);
 auto payload=[&](int32_t r){auto&o=m.object(r);return map.read(o.offset,o.size);};
 auto roots=world_map_roots(m,payload);
 auto arena=preload_world_components(m,roots,bindings,payload);
 auto meshes=load_actual_static_meshes(m,arena,payload);auto scene=build_static_scene(m,bindings,arena,meshes,payload);
 LogicalReader cache(argv[5],decoder(4),4u*1024*1024);auto cm=read_wotc_header(cache.metadata_header(),cache.map().logicalEnd);
 auto read=[&](uint64_t a,size_t n){return cache.read(a,n);};auto directory=index_actual_shader_directory(cm,1,read);ShaderKeyMatcher match(cm,directory);
 std::vector<VertexActualDraw>draws;std::optional<OriginalVertexProgram>program;std::optional<ShaderGuid>shader;std::optional<RSMProgram>pixel;std::vector<std::vector<TextureMip>>textures;BasePassUniforms pu;
 for(auto&v:scene.instances){auto&mesh=meshes.meshes.at(v.mesh);std::vector<int32_t>overrides;
  for(auto&p:arena.records.at(v.component).properties)if(ascii_name(m,p.name)=="Materials")overrides=p.refs;
  for(size_t j=0;j<mesh.sections.size();++j){auto&s=mesh.sections[j];int32_t mat=j<overrides.size()&&overrides[j]?overrides[j]:s.material;
   if(mat<=0||ascii_name(m,m.object(mat).name)!="AdventFloorDetailsA")continue;
   auto b=payload(mat);auto bound=bind_actual_material_variant(m,mat,b,match);require(bound.compiled,"floor original variant unresolved");
   int n=0;for(auto&f:bound.compiled->factories)if(ascii_name(cm,f.factory)=="FLocalVertexFactory")for(auto&r:f.shaders)if(ascii_name(cm,r.type)=="TBasePassVertexShaderFNoLightMapPolicyFNoDensityPolicy"){
    ++n;auto&h=directory.headers.at(r.shader);if(shader)require(*shader==r.shader,"floor variant vertex GUID differs");else{
     shader=r.shader;auto originalCode=read(h.bytecode,h.size);auto original=decode_dxbc(originalCode);program=translate_vertex_tokens(original);bool col=false,uv=false,t0=false,t1=false;for(auto x:original.signatures)if(x.kind=="OSGN"){col|=x.semantic=="COLOR"&&x.index==0&&x.reg==2;uv|=x.semantic=="TEXCOORD"&&x.index==0&&x.reg==3;t0|=x.semantic=="TEXCOORD"&&x.index==10&&x.reg==0;t1|=x.semantic=="TEXCOORD"&&x.index==11&&x.reg==1;}require(col&&uv&&t0&&t1,"RSM VS varying identity");std::cout<<"S "<<mat<<" "<<bound.compiled->offset<<" "<<h.bytecode<<" "<<h.size<<" "<<fingerprint(originalCode)<<" "<<program->instructions.size()<<"\n";
     for(auto[k,mask]:program->constantReads)std::cout<<"K "<<k.first<<" "<<k.second<<" "<<mask<<"\n";
     auto mutated=original;mutated.tokens[51]=(mutated.tokens[51]&~0x7ffu)|0x7ffu;bool refused=false;try{(void)translate_vertex_tokens(mutated);}catch(const std::invalid_argument&){refused=true;}require(refused,"unsupported original shader opcode accepted");
    }
   }
   require(n==1,"floor original shader ambiguity");
   require(!v.componentTransform.forceLPV,"base-pass source requires non-LPV-filtered component");if(!pixel){
    for(auto&f:bound.compiled->factories)if(ascii_name(cm,f.factory)=="FLocalVertexFactory")for(auto&r:f.shaders)if(ascii_name(cm,r.type)=="TBasePassPixelShaderFNoLightMapPolicyNoSkyLightWithoutTranslucentFOW"){
     auto&h=directory.headers.at(r.shader);auto original=original_shader_program(h,read,true);pixel=translate_rsm_tokens(original,true);auto damaged=original;damaged.tokens.at(41)=(damaged.tokens.at(41)&~0x7ffu)|0x7ffu;bool refused=false;try{(void)translate_rsm_tokens(damaged,true);}catch(const std::invalid_argument&){refused=true;}require(refused,"unsupported RSM opcode accepted");require(pixel->reads==std::map<std::pair<uint32_t,uint32_t>,uint32_t>{{{0,26},2},{{0,43},7},{{0,44},7},{{0,45},15},{{0,46},7},{{0,74},7},{{2,3},15},{{2,4},15}},"basepass unknown constant register"); for(auto[k,mask]:pixel->reads)std::cout<<"PK "<<k.first<<" "<<k.second<<" "<<mask<<"\n";
     std::cout<<"PS "<<h.bytecode<<" "<<h.size<<" "<<pixel->instructions.size()<<"\n";
     auto tail=read(bound.compiled->tail,bound.compiled->end-bound.compiled->tail);auto expressions=floor_uniform_expressions(cm,*bound.compiled,tail);auto overrides=floor_material_overrides(m,mat,b);
     for(auto&ex:expressions)if(ex.kind=="VectorParameter"||ex.kind=="ScalarParameter"){
      auto words=ex.words;for(auto&x:overrides)if(x.kind==ex.kind&&x.name==ex.name)words=x.words;
      if(ex.kind=="VectorParameter"){require(ex.index<3&&words.size()==4,"basepass vector expression");for(int j=0;j<4;++j)pu.cb0[43+ex.index][j]=std::bit_cast<float>(words[j]);}
      else {require(ex.index<3&&words.size()==1,"basepass scalar expression");pu.cb0[46][ex.index]=std::bit_cast<float>(words[0]);}
     }
     pu.cb2[3]={0,0,0,1};pu.cb2[4]={0,0,0,1};pu.cb0[26][1]=0;pu.cb0[74]=original_opaque_ambient_sky(original_default_viewport_flags(false));require(pu.cb0[74]==ShaderFloat4{0,0,0,1},"basepass original default ambient/sky branch");
     auto parent=floor_resolve_import(m,bound.parent,bindings.package(2).meta,"Material");require(exact_declared_opaque_material(bindings.package(2).meta,parent,bindings.payload({2,parent})),"basepass source not opaque");
     auto refs=floor_material_resource_refs(m,mat,b);
     auto slots=floor_texture_slots(original,expressions,overrides);require(slots.size()==5,"RSM texture slot count");
     auto&target=bindings.package(2).meta;std::map<std::string,std::unique_ptr<OpenedPackage>> tfcFiles;
     auto textureDecode=[](const std::string&cache,uint64_t off,std::span<const uint8_t>packed,size_t raw){std::cout<<"T "<<cache<<" "<<off<<" "<<packed.size()<<" "<<raw<<"\n";std::cout.write((const char*)packed.data(),packed.size()).flush();std::string status;std::getline(std::cin,status);require(status=="OK","RSM texture decode refused");std::vector<uint8_t>out(raw);std::cin.read((char*)out.data(),out.size());require(size_t(std::cin.gcount())==raw,"RSM texture decode extent");return out;};
     for(auto&slot:slots){require(slot.slot==textures.size(),"RSM texture slot ordering");auto ex=std::find_if(expressions.begin(),expressions.end(),[&](auto&x){return x.kind=="TextureParameter"&&x.index==slot.expression;});require(ex!=expressions.end(),"RSM texture expression");int ref=slot.directOverride;bool cross=!ref;if(cross){require(ex->words.size()==1&&ex->words[0]<refs.size()&&refs[ex->words[0]]<0,"RSM fallback source");ref=floor_resolve_import(m,refs[ex->words[0]],target,"Texture2D");}auto mip=original_rsm_mips(cross?target:m,ref,cross?bindings.payload({2,ref}):payload(ref));for(auto&tex:mip){decode_diffuse_cache(tex,std::filesystem::path(argv[4]).parent_path().string(),tfcFiles,textureDecode);std::cout<<"M "<<slot.slot<<" "<<ref<<" "<<tex.index<<" "<<tex.width<<" "<<tex.height<<" "<<tex.format<<" "<<tex.srgb<<" "<<fingerprint(tex.data)<<"\n";}textures.push_back(std::move(mip));}
    }
   }
   draws.push_back({v.component,v.mesh,s.first,s.triangles,v.world});
  }
 }
 auto camera=authored_intro_camera(m,roots,bindings,payload);require(camera&&program,"original authored floor scene unavailable");
 require(pixel&&textures.size()==5,"RSM source program/material resources unavailable");render_original_basepass(*program,*pixel,textures,draws,meshes,*camera,pu,argv[6]);
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
