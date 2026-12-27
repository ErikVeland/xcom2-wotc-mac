#pragma once
// Declared inherited default baseline only. Not an instantiated UE3 UObject,
// and no inference of omitted CDO values or live runtime/config precedence.
#include "wotc_startup_bindings.hpp"
#include <charconv>
#include <bit>
#include <cmath>
#include <map>
#include <variant>
#include <string_view>
namespace xcom_native {
struct CdoEnvelopeTag{
 NameRef name,type;uint32_t arrayIndex=0,tagOffset=0,valueOffset=0,valueSize=0;
 bool boolean=false,opaque=false;
};
inline std::vector<CdoEnvelopeTag> read_cdo_envelopes(const PackageMetadata& m,int32_t ref,std::span<const uint8_t> bytes){
 const auto& o=m.object(ref);
 require(ref>0&&o.cls>0&&o.outer==0&&o.size==bytes.size()&&bytes.size()<=65536,"inherited CDO extent");
 require(ascii_name(m,o.name)=="Default__"+ascii_name(m,m.object(o.cls).name),"CDO identity");
 Cursor c{bytes};c.skip(4);
 auto name=[&](){auto n=c.i32(),i=c.i32();require(n>=0&&size_t(n)<m.nameTable.size()&&i>=0,"CDO tag FName");return NameRef{m.nameTable[n],i};};
 std::vector<CdoEnvelopeTag> tags;
 while(true){
  auto at=uint32_t(c.p);auto prop=name();
  if(ascii_name(m,prop)=="None"){require(!prop.instance&&c.p==bytes.size(),"CDO terminal extent");break;}
  require(tags.size()<4096,"CDO tag cap");
  auto type=name();require(!type.instance,"CDO type number");
  auto size=c.i32(),index=c.i32();require(size>=0&&index>=0,"CDO tag extent");
  CdoEnvelopeTag t{prop,type,uint32_t(index),at,uint32_t(c.p),uint32_t(size)};
  auto kind=ascii_name(m,type);
  if(kind=="BoolProperty"){
   require(!size,"CDO bool extent");c.need(1);require(c.b[c.p]<=1,"CDO bool value");t.boolean=c.b[c.p++]!=0;
  }else{
   if(kind=="ByteProperty"||kind=="StructProperty"){auto extra=name();require(!extra.instance,"CDO extra type number");}
   t.valueOffset=uint32_t(c.p);
   if(kind=="IntProperty"||kind=="FloatProperty"){require(size==4,"CDO scalar extent");c.skip(4);}
   else if(kind=="ObjectProperty"){require(size==4,"CDO object extent");auto r=c.i32();if(r)m.object(r);}
   else if(kind=="NameProperty"){require(size==8,"CDO name extent");(void)name();}
   else if(kind=="ByteProperty"){require(size==8,"CDO enum extent");(void)name();}
   else if(kind=="StrProperty"){
    auto units=c.i32();require(units!=INT32_MIN,"CDO string count");uint64_t n=uint64_t(units<0?-int64_t(units):units),w=units<0?2:1;
    require(n<=16384&&4+n*w==uint32_t(size),"CDO string extent");c.need(size_t(n*w));
    if(n)for(size_t i=0;i<w;++i)require(!c.b[c.p+size_t(n*w)-size_t(w)+i],"CDO string terminator");
    c.skip(size_t(n*w));
   }else if(kind=="ArrayProperty"||kind=="StructProperty"){
    // Envelope qualified from actual CDOs; contents remain opaque, and
    // cannot become a scalar inherited value.
    t.opaque=true;c.skip(size_t(size));
   }else throw std::invalid_argument("unqualified inherited CDO tag kind");
  }
  tags.push_back(t);
 }
 return tags;
}
using DeclaredScalar=std::variant<int32_t,bool,float>;
struct DeclaredField{
 ScriptRef declaration;std::string name,kind;uint64_t flags=0;
 std::optional<DeclaredScalar> value;std::optional<ScriptRef> layer;
 uint32_t tagOffset=0;
};
struct DeclaredBaseline{
 std::vector<ScriptRef> lineage;
 std::vector<DeclaredField> fields;
 size_t cdoCount=0,tagCount=0,opaqueCount=0;
};
inline DeclaredBaseline inherited_baseline(const ScriptBindings& bindings,ScriptRef cls,bool spectators=false){
 DeclaredBaseline result;std::set<ScriptRef,ScriptRefLess> seen;
 auto current=std::optional<ScriptRef>(cls);
 while(current){
  require(result.lineage.size()<64&&seen.insert(*current).second&&bindings.is_kind(*current,"Class"),"inherited CDO class chain");
  result.lineage.push_back(*current);current=bindings.super(*current);
 }
 std::reverse(result.lineage.begin(),result.lineage.end());
 std::vector<std::pair<const char*,const char*>> fields={{"MaxPlayers","IntProperty"},{"MaxPlayersAllowed","IntProperty"},{"bUsingArbitration","BoolProperty"}};
 if(spectators){fields.emplace_back("MaxSpectators","IntProperty");fields.emplace_back("MaxSpectatorsAllowed","IntProperty");fields.emplace_back("GameDifficulty","FloatProperty");fields.emplace_back("TimeLimit","IntProperty");}
 for(auto [name,kind]:fields){
  std::optional<ScriptRef> declaration;
  for(auto c:result.lineage)if(auto f=bindings.child(c,ExactName::ansi(name),kind)){require(!declaration,"ambiguous inherited field declaration");declaration=*f;}
  require(declaration.has_value(),"missing inherited field");
  auto bytes=bindings.payload(*declaration);auto&m=bindings.package(declaration->source).meta;
  (void)read_frontend_field(m,declaration->object,bytes);
  require(bytes.size()==48,"inherited scalar field profile");Cursor cur{bytes,16};
  require(cur.u32()==1,"inherited scalar dimension");uint64_t lo=cur.u32(),hi=cur.u32();
  result.fields.push_back({*declaration,name,kind,lo|(hi<<32),std::nullopt,std::nullopt,0});
 }
 for(auto c:result.lineage){
  const auto&m=bindings.package(c.source).meta;
  auto ref=class_default_ref(m,c.object,bindings.payload(c));auto bytes=bindings.payload({c.source,ref});
  auto tags=read_cdo_envelopes(m,ref,bytes);++result.cdoCount;result.tagCount+=tags.size();
  std::set<std::string> layerFields;
  for(auto t:tags){
   result.opaqueCount+=t.opaque;
   for(auto& f:result.fields){
    if(ascii_name(m,t.name)!=f.name)continue;
    require(!t.name.instance&&!t.arrayIndex&&!t.opaque&&ascii_name(m,t.type)==f.kind&&layerFields.insert(f.name).second,"inherited scalar tag conflict");
    if(f.kind=="IntProperty"){require(t.valueSize==4,"inherited int size");Cursor cursor{bytes,t.valueOffset};f.value=cursor.i32();}
    else if(f.kind=="FloatProperty"){require(t.valueSize==4,"inherited float size");Cursor cursor{bytes,t.valueOffset};auto v=std::bit_cast<float>(cursor.u32());require(std::isfinite(v),"nonfinite declared float");f.value=v;}
    else{require(!t.valueSize,"inherited bool size");f.value=t.boolean;}
    f.layer=c;f.tagOffset=t.tagOffset;
   }
  }
 }
 return result;
}
struct StartupIniEvidence{
 std::string identity;
 std::map<std::pair<std::string,std::string>,std::string> selected;
};
inline std::string_view trim_ini(std::string_view v){
 while(!v.empty()&&(v.front()==' '||v.front()=='\t'||v.front()=='\r'))v.remove_prefix(1);
 while(!v.empty()&&(v.back()==' '||v.back()=='\t'||v.back()=='\r'))v.remove_suffix(1);
 return v;
}
inline StartupIniEvidence startup_ini_evidence(std::string identity,std::string_view content){
 require(!identity.empty()&&content.size()<=4u*1024*1024&&content.find('\0')==std::string_view::npos,"config witness extent");
 if(content.starts_with("\xef\xbb\xbf"))content.remove_prefix(3);
 StartupIniEvidence result{std::move(identity),{}};std::string section;
 while(!content.empty()){
  auto n=content.find('\n');auto line=trim_ini(content.substr(0,n));content=n==std::string_view::npos?std::string_view{}:content.substr(n+1);
  require(line.size()<=65536,"config line extent");
  if(line.empty()||line.front()==';'||line.front()=='#')continue;
  if(line.front()=='['){require(line.back()==']'&&line.size()>2,"config section");section=std::string(line.substr(1,line.size()-2));continue;}
  auto eq=line.find('=');if(eq==std::string_view::npos)continue;
  auto key=trim_ini(line.substr(0,eq)),value=trim_ini(line.substr(eq+1));
  bool relevant=section=="Engine.GameInfo"||section=="XComGame.XComGameInfo"||section=="XComGame.XComStartupGameInfo"||section=="XComGame.XComMainMenuGame"||section=="XComGame.XComMainMenuGameInfoNativeBase";
  if((section=="Configuration"&&key=="BasedOn")||(relevant&&(key=="DefaultGame"||key=="MaxPlayers"||key=="MaxPlayersAllowed"||key=="bUsingArbitration"||key=="MaxSpectators"||key=="MaxSpectatorsAllowed"||key=="GameDifficulty"||key=="TimeLimit")))
   require(result.selected.emplace(std::pair{section,std::string(key)},std::string(value)).second,"duplicate selected config key");
 }
 return result;
}
inline std::optional<std::string> selected_ini(const StartupIniEvidence& ini,const char* section,const char* key){
 auto i=ini.selected.find({section,key});return i==ini.selected.end()?std::nullopt:std::optional<std::string>(i->second);
}
inline bool confirm_baseline_config(const DeclaredBaseline& baseline,const StartupIniEvidence& base,const StartupIniEvidence& installed,const StartupIniEvidence& generated){
 require(selected_ini(installed,"Configuration","BasedOn")=="..\\Engine\\Config\\BaseGame.ini","unqualified config inheritance");
 require(selected_ini(installed,"Engine.GameInfo","DefaultGame")=="XComGame.XComStartupGameInfo"&&
         selected_ini(generated,"Engine.GameInfo","DefaultGame")=="XComGame.XComStartupGameInfo","unqualified selected game");
 auto a=selected_ini(base,"Engine.GameInfo","MaxPlayers"),b=selected_ini(generated,"Engine.GameInfo","MaxPlayers");
 require(a&&b&&*a==*b,"config precedence requires qualification");
 // Reject any other source overrides, even if numeric. This recognizes
 // only the observed agreeing witness, not general UE3 config semantics.
 for(auto* ini:{&base,&installed,&generated})for(auto& [key,value]:ini->selected){
  if(key.second=="MaxPlayers")require(key.first=="Engine.GameInfo"&&value==*a,"unqualified config override");
  if(key.second=="MaxPlayersAllowed"||key.second=="bUsingArbitration")throw std::invalid_argument("unqualified scalar config override");
 }
 int32_t v=0;auto [end,err]=std::from_chars(a->data(),a->data()+a->size(),v);
 require(err==std::errc{}&&end==a->data()+a->size(),"config integer");
 for(auto& f:baseline.fields)if(f.name=="MaxPlayers"){
  require(f.flags==0x44000&&f.value&&std::holds_alternative<int32_t>(*f.value)&&std::get<int32_t>(*f.value)==v,"config/CDO disagreement");
  return true;
 }
 return false;
}
}
