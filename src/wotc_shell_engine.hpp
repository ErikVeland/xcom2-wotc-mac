#pragma once
// Bounded source-backed engine construction before the actual native
// initialization dependencies; no installed binary calls or fabricated
// initialization-success flags. The transient package identity is declared
// as the already initialized Core package scope, not a native UE3 pointer.
#include "wotc_shell_actor_runtime.hpp"
#include <filesystem>
#include <fstream>
namespace xcom_native {
struct EngineConfigLayer{std::string gameEngine;};
inline EngineConfigLayer read_engine_class_layer(const std::filesystem::path&path){
 require(std::filesystem::is_regular_file(path)&&std::filesystem::file_size(path)<4*1024*1024,"engine source config extent");
 std::ifstream f(path);require(bool(f),"engine source config open");std::string line;bool section=false;EngineConfigLayer out;
 while(std::getline(f,line)){
  require(line.size()<65536,"engine config line cap");if(!line.empty()&&line.back()=='\r')line.pop_back();
  auto trim=[](std::string x){auto a=x.find_first_not_of(" \t"),b=x.find_last_not_of(" \t");return a==std::string::npos?std::string():x.substr(a,b-a+1);};
  line=trim(line);if(line.empty()||line[0]==';'||line[0]=='#')continue;
  if(line[0]=='['){section=line=="[Engine.Engine]";continue;}
  if(!section)continue;auto eq=line.find('=');if(eq==std::string::npos)continue;
  if(trim(line.substr(0,eq))=="GameEngine"){require(out.gameEngine.empty(),"ambiguous engine class in source layer");out.gameEngine=trim(line.substr(eq+1));}
 }
 require(f.eof()&&!out.gameEngine.empty(),"missing engine class source layer");return out;
}
struct BootObject{RuntimeHandle handle{},outer{};ScriptRef cls{},cdo{};ExactName name;std::string nativeScopeIdentity;std::map<std::string,RuntimeField> defaults;};
struct EngineContentPlan{
 ScriptRef engine{},red{},content{},contentField{},redField{},getEngine{},getContent{},virtualContent{},requestContent{};
 BootObject contentCandidate;size_t loadingEvents=0;
};
class EngineBootRuntime{
 const ScriptBindings&b_;std::vector<BootObject> records_;RuntimeHandle transient_{},engine_{},red_{},content_{};
 bool redActivated_=false,complete_=false;uint32_t epoch_=1;uint64_t scriptWarningFlags_=0;
 static std::string stringValue(const RuntimeField&f){
  require(f.kind=="StrProperty","engine string field");Cursor c{f.payload};auto n=c.i32();require(n>0&&size_t(n)==c.b.size()-4&&c.b.back()==0,"engine ANSI string");return std::string(reinterpret_cast<const char*>(c.b.data()+4),size_t(n)-1);
 }
 BootObject defaults(ScriptRef cls){
  BootObject o;o.cls=cls;auto& m=b_.package(cls.source).meta;o.cdo={cls.source,class_default_ref(m,cls.object,b_.payload(cls))};
  auto line=world_ancestry(b_,cls);for(auto i=line.rbegin();i!=line.rend();++i){
   auto& layer=b_.package(i->source).meta;auto r=class_default_ref(layer,i->object,b_.payload(*i));auto raw=b_.payload({i->source,r});
   for(auto t:read_cdo_envelopes(layer,r,raw)){
    require(!t.name.instance&&!t.arrayIndex,"unsupported engine fixed array profile");auto n=ascii_name(layer,t.name),kind=ascii_name(layer,t.type);size_t size=kind=="BoolProperty"?1:t.valueSize;
    require(t.valueOffset+size<=raw.size(),"engine default extent");o.defaults[n]={{i->source,r},kind,std::vector<uint8_t>(raw.begin()+t.valueOffset,raw.begin()+t.valueOffset+size)};
   }
  }
  o.name=ExactName::ansi(b_.name(cls));o.name.instance=1;return o;
 }
 RuntimeHandle insert(BootObject o,RuntimeHandle outer){
  require(records_.size()<16,"engine boot registry cap");o.outer=outer;o.handle={uint32_t(records_.size()+1),epoch_};records_.push_back(std::move(o));return records_.back().handle;
 }
 ScriptRef member(ScriptRef cl,const char*n,const char*k){auto q=b_.child(cl,ExactName::ansi(n),k);require(q.has_value(),"actual boot member");return *q;}
 ScriptRef nativeMethod(ScriptRef cl,const char*n){auto q=b_.method(cl,std::nullopt,ExactName::ansi(n));require(q.has_value(),"actual engine native method");auto f=read_frontend_field(b_.package(q->source).meta,q->object,b_.payload(*q));require(f.funcFlags&0x400,"actual native function");return *q;}
 size_t ansiArray(const RuntimeField&f){
  require(f.kind=="ArrayProperty","actual content reference array");Cursor c{f.payload};auto count=c.u32();require(count<256,"content reference array cap");
  for(size_t i=0;i<count;++i){auto n=c.i32();require(n>0&&n<1024,"content reference path count");c.need(n);require(c.b[c.p+n-1]==0,"content reference terminator");c.skip(n);}require(c.p==c.b.size(),"actual content references complete");return count;
 }
public:
 explicit EngineBootRuntime(const ScriptBindings&b):b_(b){}
 EngineContentPlan begin(const EngineConfigLayer&base,const EngineConfigLayer&game){
  require(records_.empty()&&base.gameEngine=="Engine.GameEngine"&&game.gameEngine=="XComGame.XComEngine","actual installed base/default game engine selection");
  auto root=[&](size_t i,const char*n){auto c=b_.root_class(i,n);if(!c)throw std::runtime_error(std::string("actual engine root class: ")+n);return *c;};
  auto e=root(2,"XComEngine"),se=root(1,"GameEngine"),be=root(1,"Engine"),red=root(2,"RedScreenManager"),cm=root(2,"XComContentManager");
  auto line=world_ancestry(b_,e);require(line.size()==5&&line[0]==e&&line[1]==se&&line[2]==be,"actual engine inheritance");
  auto get=nativeMethod(be,"GetEngine"),getContent=nativeMethod(be,"GetContentManager"),vget=nativeMethod(e,"GetContentManager"),request=nativeMethod(cm,"LoadObjectFromContentPackage");
  auto rf=member(e,"m_RedScreenManager","ObjectProperty"),cf=member(e,"ContentManager","ObjectProperty");
  auto target=[&](ScriptRef field,ScriptRef expected){auto raw=b_.payload(field);require(raw.size()>=4,"native object field declaration");Cursor c{raw,raw.size()-4};require(b_.resolve(field.source,c.i32())==expected,"actual engine pointer field type");};
  target(rf,red);target(cf,cm);
  auto eobj=defaults(e),r=defaults(red),candidate=defaults(cm);
  require(!eobj.defaults.contains("ContentManager")&&!eobj.defaults.contains("m_RedScreenManager")&&r.defaults.empty(),"native constructor default pointer branch");
  auto f=eobj.defaults.find("OnlineEventMgrClassName");require(f!=eobj.defaults.end()&&stringValue(f->second)=="XComGame.XComOnlineEventMgr","actual engine CDO subclass override");
  auto bank=candidate.defaults.find("LoadingMovieAudioEventPaths");require(bank!=candidate.defaults.end(),"actual content loading event references");auto banks=ansiArray(bank->second);
  BootObject pkg;pkg.nativeScopeIdentity="Core.Package";pkg.name=ExactName::ansi("Transient");transient_=insert(std::move(pkg),{});
  engine_=insert(std::move(eobj),transient_); // FEngineLoop publishes GEngine before Init.
  // Declared no AutoTest launch branch. Original first XComEngine::Init
  // constructs RedScreenManager with Engine as Outer; OR bit0 at +0x60.
  red_=insert(std::move(r),engine_);redActivated_=true;
  // Native FName::StaticInit assigns hardcoded 0x301 to ScriptWarning;
  // native FNameEntry constructor initializes flags zero. Original
  // RedScreen activation changes that entry by OR 0x100000000000.
  // This bounded name record is not a replacement for global name table.
  scriptWarningFlags_|=0x100000000000ull;
  // Next actual native GetARandomSeed/SetRandomSeeds call requires the
  // qualified CDO fixed-seed field and platform counter context. No skip.
  // Content construction is a source-derived candidate only; original
  // Init has not reached that instruction or invoked ContentManager::Init.
  candidate.outer=engine_;
  return {e,red,cm,cf,rf,get,getContent,vget,request,std::move(candidate),banks};
 }
 const BootObject& object(RuntimeHandle h)const{require(h&&h.generation==epoch_&&h.slot<=records_.size()&&records_[h.slot-1].handle==h,"stale engine boot handle");return records_[h.slot-1];}
 RuntimeHandle getEngine()const{return engine_;}
 RuntimeHandle getContentManager(RuntimeHandle h)const{require(h==engine_&&engine_,"actual engine handle required");return content_;} // native +0xcd8 is null before assignment
 RuntimeHandle red()const{return red_;}
 bool redActivated()const{return redActivated_;}
 uint64_t scriptWarningFlags()const{return scriptWarningFlags_;}
 bool complete()const{return complete_;}
 void rollback(){require(epoch_!=UINT32_MAX,"boot generation cap");++epoch_;records_.clear();transient_={};engine_={};red_={};content_={};redActivated_=false;scriptWarningFlags_=0;complete_=false;}
};
}
