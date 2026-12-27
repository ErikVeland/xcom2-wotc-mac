#pragma once
// Bounded actual map actor/class/default/property link witness. No live
// object is allocated and no actor state-frame/array/physics is executed.
#include "wotc_world_map.hpp"
#include "wotc_startup_baseline.hpp"
#include <cmath>
#include <map>
namespace xcom_native {
struct WorldActorLink {
 int32_t actor=0,archetype=0;ScriptRef cls{},defaultObject{};
 size_t depth=0,archetypeDepth=0,tags=0,components=0,owned=0,other=0,negative=0,zero=0,location=0,rotation=0;
 std::vector<std::pair<int32_t,std::string>> objectLinks;
};
inline std::pair<std::string,std::string> world_class_identity(const PackageMetadata&m,int32_t cl){
 require(cl<0,"unqualified locally exported map class");auto& c=m.object(cl);
 require(exact_world_name(m,c.classPackage,"Core")&&exact_world_name(m,c.className,"Class")&&c.name.instance==0,"map class import identity");
 require(c.outer!=0,"map class package absent");auto& outer=m.object(c.outer);
 require(outer.outer==0&&outer.name.instance==0,"map class package ancestry");
 if(c.outer<0)require(exact_world_name(m,outer.classPackage,"Core")&&exact_world_name(m,outer.className,"Package"),"map class import package identity");
 else{
  require(outer.cls<0,"mixed map class package anchor");auto& k=m.object(outer.cls);
  require(exact_world_name(m,k.name,"Package")&&exact_world_name(m,k.classPackage,"Core")&&exact_world_name(m,k.className,"Class")&&k.outer<0,"mixed map class package meta");
  auto& o=m.object(k.outer);require(o.outer==0&&exact_world_name(m,o.name,"Core")&&exact_world_name(m,o.className,"Package"),"mixed map class package Core anchor");
 }
 return {ascii_name(m,outer.name),ascii_name(m,c.name)};
}
inline ScriptRef world_class_link(const PackageMetadata&m,int32_t cl,const ScriptBindings& bindings){
 auto [pkg,name]=world_class_identity(m,cl);size_t source=0;
 for(;source<3;++source)if(bindings.package(source).exactAlias==pkg)break;
 require(source<3,"unqualified map class source");
 auto found=bindings.root_class(source,name);require(found.has_value(),"map class not uniquely linked");return *found;
}
inline std::vector<ScriptRef> world_ancestry(const ScriptBindings& b,ScriptRef cls){
 std::set<ScriptRef,ScriptRefLess> seen;std::vector<ScriptRef> line;
 for(auto r=std::optional<ScriptRef>(cls);r;r=b.super(*r)){
  require(line.size()<64&&seen.insert(*r).second&&b.is_kind(*r,"Class"),"linked class ancestry");line.push_back(*r);
 }
 require(!line.empty()&&b.qualified(line.back())=="Core.Object","class ancestry root");return line;
}
struct BuilderDefaults{int32_t brush=0,brushCDO=0,brushComponentClass=0,brushComponentCDO=0,component=0,broadcast=0,broadcastCDO=0;};
inline BuilderDefaults builder_default_links(const ScriptBindings& b){
 auto brush=b.root_class(1,"Brush"),component=b.root_class(1,"BrushComponent"),broadcast=b.root_class(1,"BroadcastHandler");
 require(brush&&component&&broadcast,"builder class declarations");
 auto& m=b.package(1).meta;
 auto defaultRef=[&](ScriptRef r){return class_default_ref(m,r.object,b.payload(r));};
 BuilderDefaults out{brush->object,defaultRef(*brush),component->object,defaultRef(*component),0,broadcast->object,defaultRef(*broadcast)};
 auto bytes=b.payload({1,out.brushCDO});auto tags=read_cdo_envelopes(m,out.brushCDO,bytes);
 int32_t comp=0,collision=0,array=0;
 for(auto t:tags){
  auto field=ascii_name(m,t.name),kind=ascii_name(m,t.type);Cursor c{bytes,t.valueOffset};
  if(field=="BrushComponent"){require(kind=="ObjectProperty"&&t.valueSize==4,"builder component tag");comp=c.i32();}
  else if(field=="CollisionComponent"){require(kind=="ObjectProperty"&&t.valueSize==4,"builder collision component tag");collision=c.i32();}
  else if(field=="Components"){require(kind=="ArrayProperty"&&t.valueSize==8&&c.i32()==1,"builder component array");array=c.i32();}
  else require(field!="Brush","builder model must not be assumed from absent tag");
 }
 require(comp>0&&comp==collision&&comp==array&&m.object(comp).outer==out.brushCDO&&m.object(comp).cls==out.brushComponentClass,"actual builder default component identity");
 out.component=comp;auto componentData=b.payload({1,out.brushComponentCDO});(void)read_cdo_envelopes(m,out.brushComponentCDO,componentData);
 auto broadcastData=b.payload({1,out.broadcastCDO});auto bt=read_cdo_envelopes(m,out.broadcastCDO,broadcastData);require(bt.size()==1&&ascii_name(m,bt[0].name)=="TickGroup","actual broadcast CDO profile");
 return out;
}
inline std::vector<WorldActorLink> world_actor_links(const PackageMetadata&m,const WorldMapRoots& roots,const ScriptBindings& bindings,const std::function<std::vector<uint8_t>(int32_t)>& payload){
 std::vector<WorldActorLink> out;std::map<int32_t,ScriptRef> classes;
 auto linked=[&](int32_t ref){auto [i,newKey]=classes.try_emplace(ref);if(newKey)i->second=world_class_link(m,ref,bindings);return i->second;};
 std::map<ScriptRef,std::vector<ScriptRef>,ScriptRefLess> lineCache;
 auto line=[&](ScriptRef cls)->const std::vector<ScriptRef>&{auto [i,newKey]=lineCache.try_emplace(cls);if(newKey)i->second=world_ancestry(bindings,cls);return i->second;};
 // Sort reads by physical/logical extent for bounded cache locality, then
 // restore stable roster order in receipts.
 std::vector<int32_t> actors;for(auto r:roots.actorRefs)if(r)actors.push_back(r);
 std::sort(actors.begin(),actors.end(),[&](int32_t a,int32_t b){return m.object(a).offset<m.object(b).offset;});
 for(auto actor:actors){
  auto& o=m.object(actor);WorldActorLink result;result.actor=actor;result.archetype=o.archetype;result.cls=linked(o.cls);
  const auto& ancestry=line(result.cls);result.depth=ancestry.size();require(std::any_of(ancestry.begin(),ancestry.end(),[&](auto c){return bindings.qualified(c)=="Engine.Actor";}),"world roster class is not Actor");
  const auto& cm=bindings.package(result.cls.source).meta;auto cdo=class_default_ref(cm,result.cls.object,bindings.payload(result.cls));result.defaultObject={result.cls.source,cdo};
  std::set<int32_t> seen;
  for(auto r=o.archetype;r;r=m.object(r).archetype){
   require(r>0&&m.object(r).cls==o.cls&&seen.insert(r).second&&seen.size()<=32,"actor archetype reference/class/cycle");
   ++result.archetypeDepth;
  }
  auto bytes=payload(actor);require(bytes.size()==o.size&&bytes.size()>=34&&bytes.size()<=1024*1024,"actor payload extent");
  Cursor c{bytes};require(c.i32()==o.cls&&c.i32()==o.cls,"actual actor state-prefix class refs");c.skip(18); // remaining state prefix opaque
  auto name=[&](){auto i=c.i32(),n=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&n>=0,"actor tag name extent");return NameRef{m.nameTable[i],n};};
  while(true){
   auto field=name();auto f=ascii_name(m,field);
   if(f=="None"){require(!field.instance&&c.p==bytes.size(),"actor tag terminator");break;}
   require(++result.tags<=4096,"actor tag cap");
   auto type=name();auto typ=ascii_name(m,type);require(!type.instance,"actor tag type number");
   uint32_t size=c.u32(),index=c.u32();require(size<=1024*1024,"actor tag payload cap");
   std::optional<NameRef> extra;
   if(typ=="StructProperty"||typ=="ByteProperty")extra=name();
   std::optional<ScriptRef> declaration;std::string declaredKind;
   for(auto owner:ancestry){
    const auto& pm=bindings.package(owner.source).meta;
    for(size_t a=0;a<pm.atoms.size();++a)if(pm.atoms[a]==m.atoms[field.atom]){
     auto ids=pm.candidates(owner.object,{uint32_t(a),field.instance});
     if(ids.empty())break;
     require(ids.size()==1&&ids[0]>0,"actor property declaration ambiguity");
     declaration=ScriptRef{owner.source,ids[0]};declaredKind=object_name(pm,pm.object(ids[0]).cls);break;
    }
    if(declaration)break;
   }
   require(declaration.has_value()&&(declaredKind==typ||(typ=="ObjectProperty"&&declaredKind=="ComponentProperty")),"actor property declaration/type mismatch");
   auto db=bindings.payload(*declaration);require(db.size()>=28,"actor property declaration extent");Cursor dim{db,16};require(index<dim.u32(),"actor property array index");
   if(typ=="BoolProperty"){require(!size,"actor bool size");c.need(1);require(c.b[c.p++]<=1,"actor bool value");continue;}
   c.need(size);auto start=c.p;
   if(typ=="ObjectProperty"){
    require(size==4,"actor object size");auto r=c.i32();if(r)m.object(r);
    if(declaredKind=="ComponentProperty"){++result.components;require(r>0,"nonpositive component reference");}
    if(r>0){if(m.object(r).outer==actor)++result.owned;else ++result.other;
     Cursor flagCursor{db,20};auto flags=flagCursor.u32();
     require(db.size()==((flags&0x20)?54:52),"object property class constraint extent");
     Cursor expectedClass{db,db.size()-4};auto expectedRef=expectedClass.i32();
     auto actualName=world_class_identity(m,m.object(r).cls);
     if(actualName==std::pair<std::string,std::string>{"Engine","Model"}){
      require(f=="Brush"&&declaredKind=="ObjectProperty"&&expectedRef<0&&world_class_identity(bindings.package(declaration->source).meta,expectedRef)==actualName,"native-only Model exact type constraint");
      result.objectLinks.push_back({r,"Engine.Model[native-only]"});
     }else{
      auto target=linked(m.object(r).cls);auto wanted=bindings.resolve(declaration->source,expectedRef);
      auto& targetLine=line(target);
      require(wanted&&std::find(targetLine.begin(),targetLine.end(),*wanted)!=targetLine.end(),"actor object reference class compatibility");
      result.objectLinks.push_back({r,bindings.qualified(target)});
     }
    }else if(r<0)++result.negative;else ++result.zero;
   }else if(typ=="IntProperty"||typ=="FloatProperty"){require(size==4,"actor scalar width");}
   else if(typ=="NameProperty"||typ=="ByteProperty"){require(size==8,"actor serialized name/enum width");(void)name();}
   else if(typ=="StrProperty"){auto units=c.i32();require(units!=INT32_MIN,"actor string count");uint64_t n=uint64_t(units<0?-int64_t(units):units),w=units<0?2:1;require(n<=65536&&4+n*w==size,"actor string extent");}
   else if(typ=="StructProperty"){
    if(f=="Location"||f=="Rotation"){require(extra&&size==12,"actor transform extent");
     require(exact_world_name(m,*extra,f=="Location"?"Vector":"Rotator"),"actor transform type");
     if(f=="Location"){for(int a=0;a<3;++a)require(std::isfinite(std::bit_cast<float>(c.u32())),"actor location finite");++result.location;}
     else{for(int a=0;a<3;++a)(void)c.i32();++result.rotation;}
    }
   }else require(typ=="ArrayProperty","unqualified actor tag kind");
   c.p=start+size;
  }
  out.push_back(std::move(result));
 }
 std::sort(out.begin(),out.end(),[](auto&a,auto&b){return a.actor<b.actor;});
 return out;
}
}
