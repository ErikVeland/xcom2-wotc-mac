#pragma once
// Bounded static world-space instance scene: the actual stored actors,
// selected CDO archetype chains and mesh streams. No dynamic actors,
// texture/material shaders, original engine state, or menu emulation.
#include "wotc_static_mesh.hpp"
#include <numbers>
namespace xcom_native {
using SceneMatrix=std::array<float,16>; // UE row vectors; translation row 3
using SceneRotator=std::array<int32_t,3>;
struct SceneTransform {ModelVector location{},pivot{},scale3D{1,1,1};float scale=1;SceneRotator rotation{};bool hidden=false,based=false,absolute=false,haveLocation=false,haveScale=false,haveScale3D=false,forceLPV=false;};
struct StaticSceneInstance {int32_t actor=0,component=0,mesh=0;SceneTransform actorTransform{},componentTransform{};SceneMatrix world{};};
struct StaticScene {std::vector<StaticSceneInstance> instances;size_t skipped=0;ModelVector lower{},upper{};};
inline float cooked_sin(int32_t angle){uint32_t i=(uint32_t(angle)>>2)&0x3fff;return std::sin(float((double(i)*2.0*std::numbers::pi)*0.00006103515625));}
inline SceneMatrix scene_matrix(const SceneTransform&t){
 float sp=cooked_sin(t.rotation[0]),sy=cooked_sin(t.rotation[1]),sr=cooked_sin(t.rotation[2]);
 float cp=cooked_sin(int32_t(uint32_t(t.rotation[0])+0x4000)),cy=cooked_sin(int32_t(uint32_t(t.rotation[1])+0x4000)),cr=cooked_sin(int32_t(uint32_t(t.rotation[2])+0x4000));
 float sx=t.scale*t.scale3D[0],sY=t.scale*t.scale3D[1],sz=t.scale*t.scale3D[2];
 SceneMatrix m{(cp*cy)*sx,(cp*sy)*sx,sp*sx,0,
  ((sr*sp*cy)-(cr*sy))*sY,((sr*sp*sy)+(cr*cy))*sY,(-sr*cp)*sY,0,
  -((cr*sp*cy)+(sr*sy))*sz,((sr*cy)-(cr*sp*sy))*sz,(cr*cp)*sz,0,
  0,0,0,1};
 for(size_t k=0;k<3;++k)m[12+k]=t.location[k]-t.pivot[0]*m[k]-t.pivot[1]*m[4+k]-t.pivot[2]*m[8+k];
 return m;
}
inline SceneMatrix scene_product(const SceneMatrix&a,const SceneMatrix&b){SceneMatrix r{};for(size_t i=0;i<4;++i)for(size_t j=0;j<4;++j)for(size_t k=0;k<4;++k)r[i*4+j]+=a[i*4+k]*b[k*4+j];return r;}
inline ModelVector scene_point(const ModelVector&p,const SceneMatrix&m){ModelVector r{};for(size_t j=0;j<3;++j)r[j]=p[0]*m[j]+p[1]*m[4+j]+p[2]*m[8+j]+m[12+j];return r;}
inline void apply_scene_tag(SceneTransform&t,const std::string&name,const std::string&kind,std::span<const uint8_t> value,bool actor){
 Cursor c{value};
 auto vec=[&](){require(kind=="StructProperty"&&value.size()==12,"scene transform vector extent");ModelVector v;for(auto&x:v){x=std::bit_cast<float>(c.u32());require(std::isfinite(x),"scene transform finite");}return v;};
 auto scalar=[&](){require(kind=="FloatProperty"&&value.size()==4,"scene scale extent");auto x=std::bit_cast<float>(c.u32());require(std::isfinite(x),"scene scale finite");return x;};
 auto boolean=[&](){require(kind=="BoolProperty"&&value.size()==1&&value[0]<=1,"scene bool extent");return value[0]!=0;};
 if(name==(actor?"Location":"Translation")){t.location=vec();t.haveLocation=true;}
 else if(name=="Rotation"){require(kind=="StructProperty"&&value.size()==12,"scene rotation extent");for(auto&r:t.rotation)r=c.i32();}
 else if(name==(actor?"DrawScale":"Scale")){t.scale=scalar();t.haveScale=true;}
 else if(name==(actor?"DrawScale3D":"Scale3D")){t.scale3D=vec();t.haveScale3D=true;}
 else if(actor&&name=="PrePivot")t.pivot=vec();
 else if(name==(actor?"bHidden":"HiddenGame"))t.hidden=boolean();
 else if(actor&&name=="Base"){require(kind=="ObjectProperty"&&value.size()==4,"scene base ref");t.based=c.i32()!=0;}
 else if(!actor&&name=="bForceLPVBilinearFiltering")t.forceLPV=boolean();
 else if(!actor&&(name=="AbsoluteTranslation"||name=="AbsoluteRotation"||name=="AbsoluteScale"||name=="bAbsoluteTranslation"||name=="bAbsoluteRotation"||name=="bAbsoluteScale"))t.absolute|=boolean();
}
inline void parse_scene_tags(SceneTransform&t,const PackageMetadata&m,std::span<const uint8_t> bytes,size_t prefix,bool actor,size_t tail){
 Cursor c{bytes,prefix};
 auto name=[&](){auto i=c.i32(),n=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&n>=0,"scene stored name");return NameRef{m.nameTable[i],n};};
 std::set<std::pair<std::string,uint32_t>> seen;
 while(true){
  auto f=name();auto field=ascii_name(m,f);if(field=="None"){require(!f.instance&&bytes.size()-c.p==tail,"scene tag endpoint");break;}
  auto kind=ascii_name(m,name());uint32_t size=c.u32(),index=c.u32();require(seen.size()<4096&&seen.emplace(field,index).second,"scene tag duplicate");
  if(kind=="StructProperty"||kind=="ByteProperty"){
   auto subtype=name();
   if(field=="Rotation")require(index==0&&kind=="StructProperty"&&exact_world_name(m,subtype,"Rotator"),"scene exact rotator type");
   else if(field==(actor?"Location":"Translation")||field==(actor?"DrawScale3D":"Scale3D")||(actor&&field=="PrePivot"))require(index==0&&kind=="StructProperty"&&exact_world_name(m,subtype,"Vector"),"scene exact vector type");
  }
  if(kind=="BoolProperty"){require(!size,"scene bool tag size");size=1;}
  c.need(size);
  apply_scene_tag(t,field,kind,bytes.subspan(c.p,size),actor);c.skip(size);
 }
}
inline void apply_scene_cdos(SceneTransform&t,const ScriptBindings&b,ScriptRef cls,bool actor){
 auto line=world_ancestry(b,cls);std::reverse(line.begin(),line.end());
 for(auto cl:line){
  const auto&m=b.package(cl.source).meta;auto cdo=class_default_ref(m,cl.object,b.payload(cl));auto bytes=b.payload({cl.source,cdo});
  parse_scene_tags(t,m,bytes,4,actor,0);
 }
}
inline ScriptRef selected_component_template(const ScriptBindings&b,ScriptRef actorCls,ScriptRef componentCls,SceneTransform&t){
 auto& m=b.package(actorCls.source).meta;auto cdo=class_default_ref(m,actorCls.object,b.payload(actorCls));
 std::vector<int32_t> hit;for(size_t i=0;i<m.atoms.size();++i)if(m.atoms[i]==ExactName::ansi("StaticMeshComponent0").encoded)for(auto r:m.candidates(cdo,{uint32_t(i),0}))if(r>0)hit.push_back(r);
 require(hit.size()==1,"scene unique class-owned component template");ScriptRef ref{actorCls.source,hit[0]};
 auto actual=b.resolve(ref.source,m.object(ref.object).cls);require(actual&&*actual==componentCls,"scene component template class");
 auto templateKind=b.qualified(actorCls);
 if(templateKind=="XComGame.XComLevelActor"){
  auto ar=m.object(ref.object).archetype;require(ar<0,"scene template inherited archetype");
  auto root=b.root_class(1,"StaticMeshActor");require(root.has_value(),"scene base actor class");
  auto& ri=m.object(ar);require(exact_world_name(m,ri.name,"StaticMeshComponent0")&&exact_world_name(m,ri.classPackage,"Engine")&&exact_world_name(m,ri.className,"StaticMeshComponent")&&ri.outer<0,"scene imported template identity");
  const auto& o=m.object(ri.outer);require(exact_world_name(m,o.name,"Default__StaticMeshActor")&&o.outer<0,"scene imported CDO identity");
  const auto& p=m.object(o.outer);require(!p.outer&&exact_world_name(m,p.name,"Engine")&&exact_world_name(m,p.classPackage,"Core")&&exact_world_name(m,p.className,"Package"),"scene imported package identity");
  (void)selected_component_template(b,*root,componentCls,t);
 }else require(templateKind=="Engine.StaticMeshActor"&&m.object(ref.object).archetype==0,"scene template unsupported class/default");
 auto bytes=b.payload(ref);require(bytes.size()>=74,"scene CDO subobject extent");parse_scene_tags(t,m,bytes,16,false,50);
 return ref;
}
inline StaticScene build_static_scene(const PackageMetadata&m,const ScriptBindings&b,const ComponentPreloadArena&components,const StaticMeshArena&meshes,const std::function<std::vector<uint8_t>(int32_t)>&payload){
 StaticScene out;bool first=true;
 for(auto [comp,mesh]:meshes.componentResources){
  auto& rec=components.records.at(comp);auto& co=m.object(comp);auto actor=rec.owner;auto& ao=m.object(actor);
  auto cls=world_class_link(m,ao.cls,b);auto name=b.qualified(cls);
  // Only observed stationary unbased classes with verified constructor/
  // CDO/template profile. Other real instances withheld, not guessed.
  if((name!="Engine.StaticMeshActor"&&name!="XComGame.XComLevelActor")||ao.archetype||co.archetype>=0){++out.skipped;continue;}
  StaticSceneInstance instance;instance.actor=actor;instance.component=comp;instance.mesh=mesh;
  auto cdo=class_default_ref(b.package(cls.source).meta,cls.object,b.payload(cls));const auto& ar=m.object(co.archetype);
  require(exact_world_name(m,ar.name,"StaticMeshComponent0")&&exact_world_name(m,ar.classPackage,"Engine")&&exact_world_name(m,ar.className,"StaticMeshComponent")&&ar.outer<0,"scene map template import");
  auto& owner=m.object(ar.outer);require(exact_world_name(m,owner.name,b.name({cls.source,cdo}))&&owner.outer!=0&&exact_world_name(m,owner.classPackage,b.package(cls.source).exactAlias)&&exact_world_name(m,owner.className,b.name(cls)),"scene map template CDO");
  auto& pkg=m.object(owner.outer);require(!pkg.outer&&exact_world_name(m,pkg.name,b.package(cls.source).exactAlias),"scene map CDO package");
  require(b.qualified(rec.cls)=="Engine.StaticMeshComponent","scene component class");
  apply_scene_cdos(instance.actorTransform,b,cls,true);
  apply_scene_cdos(instance.componentTransform,b,rec.cls,false);
  (void)selected_component_template(b,cls,rec.cls,instance.componentTransform);
  auto ab=payload(actor);parse_scene_tags(instance.actorTransform,m,ab,26,true,0);
  for(auto&p:rec.properties)apply_scene_tag(instance.componentTransform,ascii_name(m,p.name),p.kind,p.value,false);
  auto&a=instance.actorTransform;auto&c=instance.componentTransform;require(a.haveScale&&a.haveScale3D&&c.haveScale&&c.haveScale3D,"scene declared scale baseline absent");
  if(!a.haveLocation||a.hidden||a.based||c.hidden||c.absolute){++out.skipped;continue;}
  auto matrix=scene_product(scene_matrix(c),scene_matrix(a));instance.world=matrix;
  for(const auto& v:meshes.meshes.at(mesh).positions){
   auto w=scene_point(v,matrix);for(size_t i=0;i<3;++i){require(std::isfinite(w[i]),"scene world position finite");if(first)out.lower[i]=out.upper[i]=w[i];else{out.lower[i]=std::min(out.lower[i],w[i]);out.upper[i]=std::max(out.upper[i],w[i]);}}first=false;
  }
  out.instances.push_back(instance);
 }
 require(!out.instances.empty(),"no qualified static scene");return out;
}
}
