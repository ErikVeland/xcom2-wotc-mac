#pragma once
// Original bounded field/struct serialization reader for observed local
// 845/120 XComGame frontend exports. Structural slices only; no VM/execution,
// class construction or unqualified property/class tail interpretation.
#include "wotc_metadata.hpp"
namespace xcom_native {
inline std::string ascii_name(const PackageMetadata& m,NameRef r){
 auto a=m.atoms.at(r.atom);require(!a.empty()&&a[0]==1,"unsupported field name encoding");
 return a.substr(1);
}
inline std::string object_name(const PackageMetadata& m,int32_t r){
 return r?ascii_name(m,m.object(r).name):"None";
}
struct SerializedField {
 int32_t next=0,super=0,children=0;
 uint32_t scriptOffset=0,scriptData=0,scriptMemory=0,tailOffset=0,tailSize=0;
 uint32_t stateMapCount=0,funcFlags=0;
 uint16_t nativeToken=0;
};
inline SerializedField read_frontend_field(const PackageMetadata& m,int32_t ref,std::span<const uint8_t> bytes){
 auto& object=m.object(ref);require(ref>0&&bytes.size()==object.size&&bytes.size()<=65536,"field extent");
 auto kind=object_name(m,object.cls);bool cls=object.cls==0;
 auto field=kind=="Function"||kind=="State"||kind=="Enum"||kind=="Const"||kind.ends_with("Property");
 require(cls||field,"unsupported field kind");
 auto name_ref=[&](Cursor& c){auto idx=c.i32(),i=c.i32();require(idx>=0&&size_t(idx)<m.nameTable.size()&&i>=0,"field name ref");return NameRef{m.nameTable[idx],i};};
 auto object_ref=[&](Cursor& c){auto i=c.i32();if(i)m.object(i);return i;};
 Cursor c{bytes};c.skip(4); // observed net index, not interpreted
 if(!cls){auto name=name_ref(c);require(name.instance==0&&ascii_name(m,name)=="None","unsupported field property preamble");}
 SerializedField f;f.next=object_ref(c);
 if(f.next)require(f.next>0&&m.object(f.next).outer==object.outer,"field sibling ownership");
 if(!cls&&kind!="Function"&&kind!="State"){
  f.tailOffset=uint32_t(c.p);f.tailSize=uint32_t(bytes.size()-c.p);return f;
 }
 f.super=object_ref(c);require(f.super==object.super,"serialized super mismatch");
 require(object_ref(c)==0,"unsupported script text");f.children=object_ref(c);
 if(f.children)require(f.children>0&&m.object(f.children).outer==ref,"field child ownership");
 require(object_ref(c)==0,"unsupported cpp text");
 c.skip(8); // line/text position, not interpreted
 auto memory=c.i32(),data=c.i32();require(memory>=0&&data>=0&&data<=memory,"script sizes");
 f.scriptOffset=uint32_t(c.p);f.scriptMemory=uint32_t(memory);f.scriptData=uint32_t(data);c.skip(size_t(data));
 f.tailOffset=uint32_t(c.p);f.tailSize=uint32_t(bytes.size()-c.p);
 if(kind=="Function"){
  require(f.tailSize==15,"unsupported function tail");
  c.need(2);f.nativeToken=uint16_t(c.b[c.p])|uint16_t(c.b[c.p+1])<<8;c.skip(2);
  c.skip(1);f.funcFlags=c.u32();(void)name_ref(c);
  require(c.p==bytes.size(),"function tail remainder");
 }else if(kind=="State"||cls){
  c.skip(4+2+4); // probe mask, label offset and flags
  auto n=c.i32();require(n>=0&&n<=2048,"state map cap");f.stateMapCount=uint32_t(n);
  for(int i=0;i<n;++i){(void)name_ref(c);auto target=object_ref(c);require(target&&object_name(m,m.object(target).cls)=="Function","state map target");}
  if(!cls)require(c.p==bytes.size(),"state tail remainder");
  // Class-specific data after this state prefix deliberately unparsed.
 }
 return f;
}
}
