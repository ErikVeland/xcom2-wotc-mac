#pragma once
// Original native retained preload records for selected actual cooked map
// components. Does not construct an original live UObject or scene proxy.
#include "wotc_world_graph.hpp"
namespace xcom_native {
struct ComponentPropertyRecord{
 ScriptRef declaration{};NameRef name{};uint32_t index=0;std::string kind;
 std::vector<uint8_t> value;std::vector<int32_t> refs;
};
struct ComponentPreloadRecord{
 int32_t ref=0,owner=0,prefixWord=0;ScriptRef cls{},defaultObject{};
 std::vector<ComponentPropertyRecord> properties;std::vector<uint8_t> opaqueNativeTail;
};
struct ComponentPreloadArena{
 std::map<int32_t,ComponentPreloadRecord> records;
 size_t retainedBytes=0;
};
inline ComponentPreloadArena preload_world_components(const PackageMetadata&m,const WorldMapRoots& roots,const ScriptBindings& b,const std::function<std::vector<uint8_t>(int32_t)>& payload){
 ComponentPreloadArena arena;std::set<int32_t> owners;
 for(auto r:roots.actorRefs)if(r)owners.insert(r);
 std::vector<std::pair<int32_t,ScriptRef>> pending;
 for(size_t i=0;i<m.exports.size();++i){
  auto r=int32_t(i+1);auto& o=m.object(r);if(!owners.contains(o.outer)||o.cls>=0)continue;
  auto [pkg,name]=world_class_identity(m,o.cls);
  size_t source=0;while(source<3&&b.package(source).exactAlias!=pkg)++source;
  if(source==3)continue;
  auto cls=b.root_class(source,name);if(!cls)continue;
  auto line=world_ancestry(b,*cls);
  if(std::none_of(line.begin(),line.end(),[&](auto c){return b.qualified(c)=="Core.Component";}))continue;
  require(pending.size()<4096,"component arena cap");pending.emplace_back(r,*cls);
 }
 std::sort(pending.begin(),pending.end(),[&](auto a,auto b){return m.object(a.first).offset<m.object(b.first).offset;});
 for(auto [r,cls]:pending){
  auto& o=m.object(r);auto bytes=payload(r);
  require(bytes.size()==o.size&&bytes.size()>=16&&bytes.size()<=1024*1024&&arena.retainedBytes+bytes.size()<=8*1024*1024,"component payload cap");
  ComponentPreloadRecord rec;rec.ref=r;rec.owner=o.outer;rec.cls=cls;
  const auto& cm=b.package(cls.source).meta;rec.defaultObject={cls.source,class_default_ref(cm,cls.object,b.payload(cls))};
  Cursor c{bytes};require(c.i32()==0,"unqualified nonzero component template prefix");rec.prefixWord=c.i32();
  require(rec.prefixWord>=0,"component prefix word");
  auto name=[&](){auto i=c.i32(),n=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&n>=0,"component name extent");return NameRef{m.nameTable[i],n};};
  auto line=world_ancestry(b,cls);
  while(true){
   auto field=name();if(exact_world_name(m,field,"None"))break;
   auto typ=name();auto kind=ascii_name(m,typ);require(!typ.instance&&rec.properties.size()<4096,"component tag extent");
   auto size=c.u32(),index=c.u32();require(size<=1024*1024,"component property size");
   if(kind=="StructProperty"||kind=="ByteProperty")(void)name();
   std::optional<ScriptRef> prop;
   for(auto owner:line){
    const auto& pm=b.package(owner.source).meta;
    for(size_t a=0;a<pm.atoms.size();++a)if(pm.atoms[a]==m.atoms[field.atom]){
      auto ids=pm.candidates(owner.object,{uint32_t(a),field.instance});if(ids.empty())break;
      require(ids.size()==1&&ids[0]>0,"component field ambiguity");prop=ScriptRef{owner.source,ids[0]};break;
    }
    if(prop)break;
   }
   require(prop.has_value(),"component field declaration absent");auto& pm=b.package(prop->source).meta;
   auto declKind=object_name(pm,pm.object(prop->object).cls);
   require(declKind==kind||(kind=="ObjectProperty"&&declKind=="ComponentProperty"),"component field type mismatch");
   auto db=b.payload(*prop);require(db.size()>=28,"component property declaration extent");
   Cursor dim{db,16};require(index<dim.u32(),"component property index");
   ComponentPropertyRecord value{*prop,field,index,kind,{},{}};
   auto ref=[&](int32_t target){if(target)m.object(target);value.refs.push_back(target);};
   auto at=c.p;
   if(kind=="BoolProperty"){require(size==0,"component bool width");c.need(1);require(c.b[c.p]<=1,"component bool value");++c.p;size=1;}
   else{
    c.need(size);
    if(kind=="ObjectProperty"){require(size==4,"component object width");ref(c.i32());}
    else if(kind=="ArrayProperty"){
     require(db.size()==52&&size>=4,"component array extent");Cursor innerRef{db,48};auto inner=innerRef.i32();
     require(inner>0&&pm.object(inner).outer==prop->object,"component inner declaration");
     auto innerKind=object_name(pm,pm.object(inner).cls);
     auto n=c.u32();require(n<=65536,"component array count");
     if(innerKind=="ObjectProperty"||innerKind=="ComponentProperty"){
      require(uint64_t(n)*4+4==size,"component reference array width");
      for(uint32_t j=0;j<n;++j)ref(c.i32());
     }else require(innerKind=="StructProperty","unqualified component array inner");
    }else if(kind=="IntProperty"||kind=="FloatProperty")require(size==4,"component scalar width");
    else if(kind=="ByteProperty"||kind=="NameProperty"){require(size==8,"component name width");(void)name();}
    else if(kind=="StrProperty"){require(size>=4,"component string width");auto n=c.i32();require(n!=INT32_MIN&&uint64_t(n<0?-int64_t(n):n)*(n<0?2:1)+4==size,"component string count");}
    else require(kind=="StructProperty","unqualified component tag kind");
    c.p=at+size;
   }
   value.value.assign(bytes.begin()+at,bytes.begin()+c.p);rec.properties.push_back(std::move(value));
  }
  rec.opaqueNativeTail.assign(bytes.begin()+c.p,bytes.end());
  arena.retainedBytes+=bytes.size();require(arena.records.emplace(r,std::move(rec)).second,"duplicate component record");
 }
 return arena;
}
}
