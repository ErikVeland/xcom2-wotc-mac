#pragma once
// Original scope-limited UE3 845/120 tagged defaults reader. Observed frontend
// scalar/name/object/string/enum tags only, no recursive instances created.
#include "wotc_frontend_field.hpp"
namespace xcom_native {
inline int32_t class_default_ref(const PackageMetadata& m,int32_t classRef,std::span<const uint8_t> bytes){
 const auto& cls=m.object(classRef);require(classRef>0&&!cls.cls&&!cls.outer,"not qualified class");
 auto field=read_frontend_field(m,classRef,bytes);
 require(field.tailSize>=18,"class tail default extent");
 Cursor c{bytes,bytes.size()-4};auto ref=c.i32();require(ref>0,"default ref");
 const auto& d=m.object(ref);
 require(d.cls==classRef&&d.outer==0&&d.name.instance==0&&
   ascii_name(m,d.name)=="Default__"+ascii_name(m,cls.name),"default identity mismatch");
 return ref;
}
struct DefaultTag {
 NameRef name,type;uint32_t arrayIndex=0,valueOffset=0,valueBytes=0;
 NameRef enumType{};
 bool boolean=false;
};
inline std::vector<DefaultTag> read_frontend_defaults(const PackageMetadata& m,int32_t ref,std::span<const uint8_t> bytes){
 const auto& d=m.object(ref);
 require(ref>0&&d.cls>0&&d.outer==0&&d.size==bytes.size()&&bytes.size()<=65536,"default extent");
 require(ascii_name(m,d.name)=="Default__"+ascii_name(m,m.object(d.cls).name),"default object identity");
 Cursor c{bytes};c.skip(4); // observed net index
 auto name=[&](){auto n=c.i32(),i=c.i32();require(n>=0&&size_t(n)<m.nameTable.size()&&i>=0,"default name ref");return NameRef{m.nameTable[n],i};};
 std::vector<DefaultTag> tags;
 while(true){
  auto prop=name();if(ascii_name(m,prop)=="None"){require(!prop.instance&&c.p==bytes.size(),"default terminal extent");break;}
  require(tags.size()<4096,"default tag cap");
  DefaultTag tag;tag.name=prop;tag.type=name();require(!tag.type.instance,"type number");
  auto size=c.i32(),index=c.i32();require(size>=0&&index>=0,"default tag extent");
  tag.arrayIndex=uint32_t(index);tag.valueBytes=uint32_t(size);
  auto kind=ascii_name(m,tag.type);
  if(kind=="BoolProperty"){
   require(!size,"bool size");c.need(1);require(c.b[c.p]<=1,"bool value");tag.boolean=c.b[c.p++]!=0;tag.valueOffset=uint32_t(c.p-1);
  }else if(kind=="ByteProperty"){
   require(size==8,"unsupported byte enum extent");tag.enumType=name();require(!tag.enumType.instance&&ascii_name(m,tag.enumType)!="None","enum name");
   tag.valueOffset=uint32_t(c.p);(void)name();
  }else{
   tag.valueOffset=uint32_t(c.p);
   if(kind=="NameProperty"){require(size==8,"name value size");(void)name();}
   else if(kind=="ObjectProperty"){require(size==4,"object ref size");auto v=c.i32();if(v)m.object(v);}
   else if(kind=="IntProperty"||kind=="FloatProperty"){require(size==4,"scalar size");c.skip(4);}
   else if(kind=="StrProperty"){auto p=c.p;auto units=c.i32();auto width=units<0?2u:1u;
    require(units!=INT32_MIN,"string extent");auto n=uint64_t(units<0?-int64_t(units):units);
    require(n<=16384&&uint64_t(size)==4+n*width,"string extent");c.need(size_t(n)*width);
    if(n)for(size_t i=0;i<width;++i)require(!c.b[c.p+size_t(n)*width-width+i],"string terminator");
    c.skip(size_t(n)*width);require(c.p-p==uint32_t(size),"string bytes");}
   else throw std::invalid_argument("unsupported default tag kind");
  }
  tags.push_back(tag);
 }
 return tags;
}
}
