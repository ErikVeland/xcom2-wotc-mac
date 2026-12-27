#pragma once
#include "wotc_diffuse_resources.hpp"
namespace xcom_native {
// One exact authored world-space Matinee key, not runtime selection.
struct AuthoredCamera{int32_t timeline=0,action=0,director=0,group=0,moveTrack=0,fovTrack=0,actor=0;float time=0,cutTime=0,fov=0,aspect=0;ModelVector position{},euler{};SceneRotator rotation{};};
inline std::vector<int32_t> resource_refs(const PackageMetadata&m,const ResourceTag&t){
 require(t.kind=="ArrayProperty"&&t.index==0,"camera reference array");Cursor c{t.data};auto n=c.u32();require(n<=1024&&t.data.size()==4+size_t(n)*4,"camera reference array size");std::vector<int32_t> out;
 for(uint32_t i=0;i<n;++i){auto r=c.i32();require(r>0,"camera local ref");m.object(r);out.push_back(r);}return out;
}
inline float resource_float(const ResourceTag&t){require(t.kind=="FloatProperty"&&t.data.size()==4&&t.index==0,"camera scalar");Cursor c{t.data};auto v=std::bit_cast<float>(c.u32());require(std::isfinite(v),"camera finite scalar");return v;}
inline ModelVector resource_vec(const ResourceTag&t){require(t.kind=="StructProperty"&&t.extra=="Vector"&&t.data.size()==12&&t.index==0,"camera vector");Cursor c{t.data};ModelVector v;for(auto&x:v){x=std::bit_cast<float>(c.u32());require(std::isfinite(x),"camera finite vector");}return v;}
inline std::string resource_tag_name(const PackageMetadata&m,const ResourceTag&t){require(t.kind=="NameProperty"&&t.data.size()==8&&t.index==0,"camera name");Cursor c{t.data};auto r=resource_name(m,c);require(!r.instance,"camera name number");return ascii_name(m,r);}
inline std::vector<std::vector<ResourceTag>> resource_struct_array(const PackageMetadata&m,const ResourceTag&t){
 require(t.kind=="ArrayProperty"&&t.index==0,"camera struct array");Cursor c{t.data};auto n=c.u32();require(n>0&&n<=1024,"camera struct array count");std::vector<std::vector<ResourceTag>> out;
 for(uint32_t i=0;i<n;++i)out.push_back(resource_tags(m,c));require(c.p==c.b.size(),"camera struct array endpoint");return out;
}
inline std::optional<AuthoredCamera> authored_intro_camera(const PackageMetadata&m,const WorldMapRoots&roots,const ScriptBindings&b,const std::function<std::vector<uint8_t>(int32_t)>&payload){
 // Exact intro map witness has authored single world-space camera key in
 // InterpData#3. Other map/multikey profiles are withheld, not sampled.
 auto timeline=int32_t(2771);if(size_t(timeline)>m.exports.size()||m.object(timeline).cls>=0||!exact_world_class(m,timeline,"InterpData")||!exact_world_name(m,m.object(timeline).name,"InterpData",3))return std::nullopt;
 auto sequence=m.object(timeline).outer;require(sequence>0&&m.object(sequence).outer==roots.level,"camera timeline owner");
 AuthoredCamera a;a.timeline=timeline;
 auto child=[&](int32_t owner,std::string_view cls){std::vector<int32_t> out;for(size_t i=0;i<m.exports.size();++i){auto r=int32_t(i+1);if(m.object(r).outer==owner&&exact_world_class(m,r,cls))out.push_back(r);}return out;};
 auto directors=child(timeline,"InterpGroupDirector");require(directors.size()==1,"camera unique director group");auto tracks=child(directors[0],"InterpTrackDirector");require(tracks.size()==1,"camera unique director track");a.director=tracks[0];
 auto directorBytes=payload(a.director);Cursor dc{directorBytes,4};std::string target;
 for(auto t:resource_tags(m,dc))if(t.field=="CutTrack"){
  auto keys=resource_struct_array(m,t);require(keys.size()==1,"camera single director cut");for(auto k:keys[0]){if(k.field=="Time")a.cutTime=resource_float(k);else if(k.field=="TargetCamGroup")target=resource_tag_name(m,k);}
 }
 require(target=="Cam1"&&a.cutTime<0,"camera authored cut selection");
 for(auto g:child(timeline,"InterpGroup")){auto bytes=payload(g);Cursor c{bytes,4};for(auto t:resource_tags(m,c))if(t.field=="GroupName"&&resource_tag_name(m,t)==target){require(!a.group,"camera ambiguous named group");a.group=g;}}
 require(a.group,"camera group missing");
 auto moves=child(a.group,"InterpTrackMove");require(moves.size()==1,"camera unique move track");a.moveTrack=moves[0];
 auto vectorKey=[&](const ResourceTag&t){require(t.kind=="StructProperty","camera curve struct");Cursor c{t.data};auto props=resource_tags(m,c);require(c.p==c.b.size()&&props.size()==1&&props[0].field=="Points","camera curve profile");auto keys=resource_struct_array(m,props[0]);require(keys.size()==1,"camera single key");float when=0;std::optional<ModelVector> v;for(auto k:keys[0]){if(k.field=="InVal")when=resource_float(k);else if(k.field=="OutVal")v=resource_vec(k);else require(k.field=="InterpMode","camera key unsupported tangent");}require(v.has_value(),"camera key value");return std::pair{when,*v};};
 auto moveBytes=payload(a.moveTrack);Cursor mc{moveBytes,4};std::optional<float> eTime;bool havePos=false,haveEuler=false,lookup=false;
 for(auto t:resource_tags(m,mc)){
  if(t.field=="PosTrack"){auto [time,p]=vectorKey(t);a.time=time;a.position=p;havePos=true;}
  else if(t.field=="EulerTrack"){auto [time,p]=vectorKey(t);eTime=time;a.euler=p;haveEuler=true;}
  else if(t.field=="LookupTrack"){
   Cursor v{t.data};auto props=resource_tags(m,v);require(props.size()==1&&props[0].field=="Points"&&v.p==v.b.size(),"camera lookup track profile");auto keys=resource_struct_array(m,props[0]);require(keys.size()==1&&keys[0].size()==1&&keys[0][0].field=="Time","camera nonempty group lookup");lookup=true;
  }else require(t.field!="MoveFrame"&&t.field!="RotMode","camera explicit alternate move frame/mode");
 }
 require(havePos&&haveEuler&&lookup&&eTime==a.time&&a.time>=0&&a.cutTime<a.time,"camera authored synchronized key");
 // Actual Engine.InterpTrackMove enum 0 is IMF_World, IMR_Keyframed.
 auto cl=b.root_class(1,"InterpTrackMove");require(cl.has_value(),"camera move class");
 auto& pm=b.package(1).meta;
 for(auto [en,want]:{std::pair{"EInterpTrackMoveFrame","IMF_World"},std::pair{"EInterpTrackMoveRotMode","IMR_Keyframed"}}){
  auto decl=b.child(*cl,ExactName::ansi(en),"Enum");require(decl.has_value(),"camera movement enum");auto bytes=b.payload(*decl);Cursor c{bytes,16};auto n=c.u32();require(n>=2&&exact_world_name(pm,resource_name(pm,c),want),"camera enum zero value");
 }
 auto lineage=world_ancestry(b,*cl);for(auto k:lineage){auto&meta=b.package(k.source).meta;auto cd=class_default_ref(meta,k.object,b.payload(k));auto bytes=b.payload({k.source,cd});Cursor c{bytes,4};for(auto t:resource_tags(meta,c))require(t.field!="MoveFrame"&&t.field!="RotMode","camera inherited alternate movement mode");}
 for(auto tr:child(a.group,"InterpTrackFloatProp")){
  auto bytes=payload(tr);Cursor c{bytes,4};auto props=resource_tags(m,c);
  auto prop=std::find_if(props.begin(),props.end(),[](auto&t){return t.field=="PropertyName";});
  if(prop==props.end()||resource_tag_name(m,*prop)!="FOVAngle")continue;
  require(!a.fovTrack,"camera multiple FOV tracks");a.fovTrack=tr;
  for(auto t:props)if(t.field=="FloatTrack"){Cursor v{t.data};auto props=resource_tags(m,v);require(props.size()==1&&props[0].field=="Points"&&v.p==v.b.size(),"camera FOV curve");auto keys=resource_struct_array(m,props[0]);require(keys.size()==1,"camera FOV multiple keys");for(auto k:keys[0])if(k.field=="OutVal")a.fov=resource_float(k);}
 }
 require(a.fovTrack&&a.fov>1&&a.fov<179,"camera authored FOV");
 for(auto act:child(sequence,"SeqAct_Interp")){
  auto bytes=payload(act);Cursor c{bytes,4};int32_t data=0,camVar=0;
  for(auto t:resource_tags(m,c))if(t.field=="VariableLinks"){
   for(auto link:resource_struct_array(m,t)){
    std::string label;std::vector<int32_t> refs;
    for(auto k:link)if(k.field=="LinkDesc"){require(k.kind=="StrProperty"&&k.data.size()>=5,"camera variable label");Cursor v{k.data};auto encoded=v.name(64);label=encoded.substr(1);}
    else if(k.field=="LinkedVariables")refs=resource_refs(m,k);
    if(label=="Data"&&refs.size()==1)data=refs[0];else if(label==target&&refs.size()==1)camVar=refs[0];
   }
  }
  if(data!=a.timeline)continue;
  require(!a.action&&camVar>0&&exact_world_class(m,camVar,"SeqVar_Object"),"camera Matinee variable target");a.action=act;
  auto b=payload(camVar);Cursor v{b,4};for(auto t:resource_tags(m,v))if(t.field=="ObjValue")a.actor=object_tag(m,t);
 }
 require(a.action&&a.actor>0&&exact_world_class(m,a.actor,"CameraActor")&&m.object(a.actor).outer==roots.level,"camera actual actor binding");
 auto cb=payload(a.actor);Cursor cc{cb,26};for(auto t:resource_tags(m,cc)){if(t.field=="Base")require(object_tag(m,t)==0,"camera based actor");if(t.field=="AspectRatio")a.aspect=resource_float(t);}
 if(!a.aspect){
  auto cl=b.root_class(1,"CameraActor");require(cl.has_value(),"camera class");
  for(auto k:world_ancestry(b,*cl)){auto& meta=b.package(k.source).meta;auto cd=class_default_ref(meta,k.object,b.payload(k));auto bytes=b.payload({k.source,cd});Cursor c{bytes,4};for(auto t:resource_tags(meta,c))if(t.field=="AspectRatio"){a.aspect=resource_float(t);break;}if(a.aspect)break;}
 }
 require(a.aspect>1&&a.aspect<3,"camera aspect");
 // Original FRotator::MakeFromEuler uses Y,Z,X with 65536/360
 // binary32 ratio and truncation. This is authored key, no interpolation.
 constexpr float ratio=182.04444885253906f;a.rotation={int32_t(a.euler[1]*ratio),int32_t(a.euler[2]*ratio),int32_t(a.euler[0]*ratio)};
 return a;
}
}
