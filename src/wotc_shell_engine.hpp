#pragma once
// Bounded source-backed engine construction before the actual native
// initialization dependencies; no installed binary calls or fabricated
// initialization-success flags. The transient package identity is declared
// as the already initialized Core package scope, not a native UE3 pointer.
#include "wotc_shell_actor_runtime.hpp"
#include <filesystem>
#include <fstream>
#include <mach/mach_time.h>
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
struct SeedState{uint64_t counter=0,requests=0;uint32_t seed=0,globalSRand=0,macdoze=0,engineSync=0,cdoLastInit=0;bool initialized=false;};
inline uint32_t first_macdoze_next(uint32_t state){return ((state*214013u+2531011u)>>16)&0x7fffu;}
struct NameListConfigEvidence{size_t files=0,bytes=0;bool noConfig=false;};
inline NameListConfigEvidence inspect_name_list_config(const std::filesystem::path&game){
 NameListConfigEvidence ev;std::vector<std::filesystem::path> dirs={game/"config",game/"localization/int",game.parent_path()/"engine/config",game.parent_path()/"engine/localization/int"};
 const std::string field="namelistconfig";std::string wide;
 for(char c:field){wide.push_back(c);wide.push_back('\0');}
 for(auto& d:dirs){
  require(std::filesystem::is_directory(d),"actual name list config directory");
  for(auto& f:std::filesystem::directory_iterator(d)){
   auto ext=f.path().extension().string();if(ext!=".ini"&&ext!=".int")continue;
   require(f.is_regular_file()&&!f.is_symlink(),"actual name list config source identity");
   auto size=f.file_size();require(size<8*1024*1024&&ev.bytes+size<64*1024*1024&&ev.files<2000,"bounded name list config scope");
   std::ifstream in(f.path(),std::ios::binary);require(bool(in),"actual config open");std::string data(size,'\0');in.read(data.data(),size);require(size_t(in.gcount())==size,"actual config read");
   for(auto& ch:data)if(ch>='A'&&ch<='Z')ch=char(ch+32);
   require(data.find(field)==std::string::npos&&data.find(wide)==std::string::npos,"actual NameListConfig present; nonempty callback unqualified");ev.bytes+=size;++ev.files;
  }
 }ev.noConfig=true;return ev;
}
struct NativeAnalyticsMetadata{
 std::vector<std::string> metrics;std::vector<std::tuple<std::string,std::string,uint32_t>> rows;std::string category;
};
inline NativeAnalyticsMetadata read_analytics_literals(const std::filesystem::path&path){
 // Read only bounded literal tables from the exact independently pinned
 // installed binary. No original code executes and no telemetry data is read.
 require(std::filesystem::is_regular_file(path)&&std::filesystem::file_size(path)==63732204,"actual native executable extent");std::ifstream f(path,std::ios::binary);require(bool(f),"actual native literal source open");
 auto read=[&](size_t off,size_t size){require(size<=8192&&off+size<=63732204,"bounded native literal range");std::vector<uint8_t> b(size);f.seekg(off);f.read(reinterpret_cast<char*>(b.data()),size);require(size_t(f.gcount())==size,"actual native literal read");return b;};
 auto text=[&](size_t off){auto bytes=read(off,256);auto end=std::find(bytes.begin(),bytes.end(),0);require(end!=bytes.begin()&&end!=bytes.end()&&std::all_of(bytes.begin(),end,[](auto x){return x>=32&&x<127;}),"actual native ASCII literal");return std::string(bytes.begin(),end);};
 auto target=[](std::span<const uint8_t> bytes,size_t off,size_t imm,size_t after){Cursor c{bytes,imm};return size_t(int64_t(off)+after+c.i32());};
 NativeAnalyticsMetadata out;auto code=read(0x12a2ae2,351*22);
 for(size_t i=0;i<351;++i){
  auto b=std::span<const uint8_t>(code).subspan(i*22,22);auto off=0x12a2ae2+i*22;
  require((b[0]==0x48||b[0]==0x4c)&&b[1]==0x8d&&(b[2]==0x1d||b[2]==0x35)&&b[7]==0x48&&b[8]==0x8d&&b[9]==0x35&&b[17]==0xe8,"actual metric initializer envelope");
  require(target(b,off,3,7)==0x340fe90+16*i&&target(b,off,18,22)==0x050d70,"actual native metric entry/constructor");
  out.metrics.push_back(text(target(b,off,10,14)));
 }
 auto name=[&](size_t off){auto bytes=read(off,7);require(bytes[0]==0x48&&bytes[1]==0x8d&&(bytes[2]==0x35||bytes[2]==0x1d),"actual event callback name envelope");return text(target(bytes,off,3,7));};
 for(size_t i=0;i<40;++i){
  size_t a,b,c;
  if(i<22){a=0x8c2192+i*86;b=a+24;c=a+76;}
  else if(i==22){a=0x8c28f6;b=0x8c2911;c=0x8c2945;}
  else if(i==23){a=0x8c28f6;b=0x8c2963;c=0x8c2997;}
  else{a=0x8c29a1+(i-24)*86;b=a+24;c=a+(i==39?70:76);}
  auto mode=read(c,10);require(mode[0]==0xc7&&mode[1]==0x85,"actual analytics registration mode");Cursor mc{mode,6};out.rows.emplace_back(name(a),name(b),mc.u32());
 }
 out.category=text(0x28f7912);require(out.category=="XComGame.AnalyticsManager","actual local registration category");
 return out;
}
struct NativeAchievementMetadata{
 std::vector<std::tuple<std::string,std::string,uint32_t>> rows;std::string category;
};
inline NativeAchievementMetadata read_achievement_literals(const std::filesystem::path&path){
 require(std::filesystem::is_regular_file(path)&&std::filesystem::file_size(path)==63732204,"actual achievement executable extent");std::ifstream f(path,std::ios::binary);require(bool(f),"actual achievement source");
 auto read=[&](size_t off,size_t size){require(size<=256&&off+size<=63732204,"bounded achievement literal");std::vector<uint8_t>b(size);f.seekg(off);f.read(reinterpret_cast<char*>(b.data()),size);require(size_t(f.gcount())==size,"achievement source read");return b;};
 auto name=[&](size_t off){auto b=read(off,7);require(b[0]==0x48&&b[1]==0x8d&&b[2]==0x35,"actual achievement name LEA");Cursor c{b,3};auto str=read(size_t(int64_t(off)+7+c.i32()),256);auto end=std::find(str.begin(),str.end(),0);require(end!=str.begin()&&end!=str.end()&&std::all_of(str.begin(),end,[](auto x){return x>=32&&x<127;}),"actual achievement ASCII literal");return std::string(str.begin(),end);};
 constexpr std::array<size_t,21> callback={0x8e906c,0x8e9236,0x8e940d,0x8e95d3,0x8e9799,0x8e995f,0x8e9b25,0x8e9ceb,0x8e9eb1,0x8ea077,0x8ea23d,0x8ea403,0x8ea5c9,0x8ea78c,0x8ea946,0x8eab00,0x8eacba,0x8eae74,0x8eb02e,0x8eb1e8,0x8eb3a2};
 constexpr std::array<size_t,21> event={0x8e9147,0x8e931a,0x8e94e4,0x8e96aa,0x8e9870,0x8e9a36,0x8e9bfc,0x8e9dc2,0x8e9f88,0x8ea14e,0x8ea314,0x8ea4da,0x8ea6a0,0x8ea85d,0x8eaa17,0x8eabd1,0x8ead8b,0x8eaf45,0x8eb0ff,0x8eb2b9,0x8eb473};
 constexpr std::array<size_t,21> arg={0x8e91ef,0x8e93c6,0x8e958c,0x8e9752,0x8e9918,0x8e9ade,0x8e9ca4,0x8e9e6a,0x8ea030,0x8ea1f6,0x8ea3bc,0x8ea582,0x8ea748,0x8ea902,0x8eaabc,0x8eac76,0x8eae30,0x8eafea,0x8eb1a4,0x8eb35e,0x8eb518};
 NativeAchievementMetadata out;out.category=name(0x8e9085);
 for(size_t i=0;i<callback.size();++i){auto a=read(arg[i],12);require(a[0]==0x41&&a[1]==0xb8&&a[6]==0x41&&a[7]==0xb9,"actual achievement delegate args");Cursor c{a,2};require(c.u32()==1,"actual achievement delegate mode");c.skip(2);auto priority=c.u32();require(priority==(i==4?45:50)&&name(callback[i]+25)==out.category,"actual achievement delegate priority and category");out.rows.emplace_back(name(callback[i]),name(event[i]),priority);}
 return out;
}
struct LocalRegistration{std::string event,callback,category;ScriptRef ownerCDO{},method{};uint8_t mode=0;uint32_t priority=0;};
struct EngineContentPlan{
 ScriptRef engine{},red{},content{},contentField{},redField{},getEngine{},getContent{},virtualContent{},requestContent{};
 BootObject contentCandidate;size_t loadingEvents=0;
};
class EngineBootRuntime{
 const ScriptBindings&b_;std::vector<BootObject> records_;RuntimeHandle transient_{},engine_{},red_{},content_{};
 bool redActivated_=false,complete_=false;uint32_t epoch_=1;uint64_t scriptWarningFlags_=0;SeedState seed_;std::vector<RuntimeHandle> names_,localTags_;std::map<std::string,RuntimeHandle> engineFields_;RuntimeHandle eventManager_,analytics_;std::set<std::string> metricFilter_;std::map<std::string,LocalRegistration> registrations_;bool analyticsInitialized_=false;RuntimeHandle achievement_;std::vector<LocalRegistration> achievementRegistrations_;ScriptRef achievementOnInit_{};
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
  SeedState initializeSeed(uint64_t counter,bool fixedSeed=false){
  require(engine_&&red_&&scriptWarningFlags_==0x100000000000ull&&!seed_.initialized,"actual seed initialization lifecycle");
  auto source=b_.root_class(1,"Engine");require(source.has_value(),"actual UEngine CDO declaration");auto base=defaults(*source);
  // All four adjacent native int members are non-config, omitted from
  // the actual base CDO, and therefore initialized by proven zero-fill.
  for(auto n:{"m_iSyncRandSeed","m_iSeedOverride","m_iLastInitSeed","m_loadRandSeedRestore"}){
   auto r=member(*source,n,"IntProperty");auto raw=b_.payload(r);require(raw.size()==48&&!base.defaults.contains(n),"actual zero source seed field");
   Cursor flags{raw,16};require(flags.u32()==1&&!flags.u32()&&!flags.u32(),"actual seed field is not configured");
  }
  nativeMethod(*source,"GetARandomSeed");nativeMethod(*source,"SetRandomSeeds");
  // Source UEngine::GetARandomSeed reads its own default (override 0),
  // increments request count and returns low32 of QueryPerformanceCounter.
  // Declared cold startup has zero pause correction; actual host binary
  // wrapper ultimately calls mach_absolute_time. Counter is passed in
  // explicitly so independent tests can witness the exact low32.
  seed_.counter=counter;seed_.requests=1;seed_.seed=fixedSeed?0:uint32_t(counter);
  seed_.globalSRand=seed_.macdoze=seed_.engineSync=seed_.cdoLastInit=seed_.seed;
  seed_.initialized=true;return seed_;
 }
 std::vector<RuntimeHandle> initializeNameLists(const NameListConfigEvidence&config){
  require(seed_.initialized&&names_.empty()&&config.noConfig&&config.files&&config.bytes,"actual source-only empty name list context");
  auto base=b_.root_class(1,"NameList"),derived=b_.root_class(2,"XComNameList");require(base&&derived&&b_.super(*derived)==base,"actual NameList hierarchy");
  // Verify no additional derived classes in the admitted script package
  // roots. Native all-loaded-class iteration is not generalized to mods.
  std::vector<ScriptRef> admitted{*base,*derived};
  for(size_t i=0;i<3;++i){auto&m=b_.package(i).meta;for(size_t k=0;k<m.exports.size();++k){
   auto&o=m.exports[k];if(o.cls||o.outer||!o.super)continue;
   auto n=ascii_name(m,m.object(o.super).name);if(n!="NameList"&&n!="XComNameList")continue;
   auto p=b_.resolve(i,o.super);if(p&&std::find(admitted.begin(),admitted.end(),*p)!=admitted.end())require(std::find(admitted.begin(),admitted.end(),ScriptRef{i,int32_t(k+1)})!=admitted.end(),"additional actual NameList subclass");
  }}
  auto data=[&](ScriptRef q){auto raw=b_.payload(q);auto f=read_frontend_field(b_.package(q.source).meta,q.object,raw);return std::vector<uint8_t>(raw.begin()+f.scriptOffset,raw.begin()+f.scriptOffset+f.scriptData);};
  auto bf=b_.method(*base,std::nullopt,ExactName::ansi("OnEngineInit"));auto df=b_.method(*derived,std::nullopt,ExactName::ansi("OnEngineInit"));
  require(bf&&df&&data(*bf)==std::vector<uint8_t>{4,0x0b,0x53},"actual base NameList event");
  require(original_spawn_class_gate(b_,*base).serializedFlags==0x08000092&&original_spawn_class_gate(b_,*derived).serializedFlags==0x08000096,"actual concrete NameList class flags");
  auto a=defaults(*base),b=defaults(*derived);require(a.defaults.empty()&&b.defaults.empty(),"actual NameList CDO no tagged default data");
  auto configField=member(*derived,"NameListConfig","ArrayProperty"),listField=member(*base,"NameList","ArrayProperty");
  auto bytes=data(*df);Cursor c{bytes};
  auto ex=[&](uint8_t v){require(shell_byte(c)==v,"actual NameList script opcode");};
  auto ref=[&](){auto q=b_.resolve(df->source,c.i32());require(q.has_value(),"actual NameList source field");return *q;};
  ex(0x0f);ex(0);auto idx=ref();require(b_.object(idx).outer==df->object&&b_.is_kind(idx,"IntProperty"),"actual NameList Index");ex(0x25);
  ex(7);require(shell_word(c)==81,"actual NameList empty branch target");ex(150);ex(0);require(ref()==idx,"actual loop index");ex(0x36);ex(1);require(ref()==configField,"actual config length");ex(0x16);
  // Exact skipped body: add item from NameListConfig[Index], increment,
  // jump back to loop. No fabricated config entries or names.
  ex(0x55);ex(1);require(ref()==listField,"actual NameList destination");
  require(shell_word(c)==20,"actual NameList loop element extent");ex(0x10);ex(0);require(ref()==idx,"actual config index");ex(1);require(ref()==configField,"actual config source");ex(0x16);ex(163);ex(0);require(ref()==idx,"actual NameList increment");ex(0x16);ex(6);require(shell_word(c)==11,"actual loop back");ex(4);ex(0x0b);ex(0x53);require(c.p==c.b.size(),"actual NameList complete source event");
  // Scope-only iterator: actual source NameList and direct subclass are
  // allocated with transient outer; both callbacks return on empty config.
  names_.push_back(insert(std::move(a),transient_));names_.push_back(insert(std::move(b),transient_));return names_;
 }
 std::vector<RuntimeHandle> buildLocalization(){
  require(names_.size()==2&&localTags_.empty()&&engineFields_.empty()&&records_.size()+7<=16,"actual source localization lifecycle");
  const auto engineClass=object(engine_).cls;auto fn=b_.method(engineClass,std::nullopt,ExactName::ansi("BuildLocalization"));
  require(fn&&b_.qualified(*fn)=="XComGame.XComEngine.BuildLocalization","actual engine localization event");
  auto bytes=b_.payload(*fn);auto m=b_.package(fn->source).meta;auto f=read_frontend_field(m,fn->object,bytes);require(f.scriptData==277,"actual localization script extent");
  Cursor c{std::span<const uint8_t>(bytes).subspan(f.scriptOffset,f.scriptData)};
  auto ex=[&](uint8_t v){require(shell_byte(c)==v,"actual localization script opcode");};
  auto ref=[&](){auto q=b_.resolve(fn->source,c.i32());require(q.has_value(),"actual localization operand");return *q;};
  auto target=[&](ScriptRef field,ScriptRef cls){require(b_.is_kind(field,"ObjectProperty"),"actual localization pointer field");auto raw=b_.payload(field);Cursor r{raw,raw.size()-4};require(b_.resolve(field.source,r.i32())==cls,"actual localization declared type");};
  const char*classes[]={"XGLocalizeContext","XGParamTag","XGBulletTag","X2ObjectTag","X2AbilityTag","X2MetricTag","X2PhotoboothTag"};
  const char*fields[]={"LocalizeContext","ParamTag","BulletTag","ObjectTag","AbilityTag","MetricTag","PhotoboothTag"};
  std::vector<BootObject> objects;auto contextClass=b_.root_class(2,classes[0]);require(contextClass.has_value(),"actual localize context");
  auto array=member(*contextClass,"LocalizeTags","ArrayProperty");auto ar=b_.payload(array);Cursor ac{ar,ar.size()-4};auto inner=b_.resolve(array.source,ac.i32());require(inner&&b_.is_kind(*inner,"ObjectProperty"),"actual localization tag array element");auto ib=b_.payload(*inner);Cursor ic{ib,ib.size()-4};auto type=b_.resolve(inner->source,ic.i32());require(type&&b_.qualified(*type)=="XComGame.XGLocalizeTag","actual localization array element type");
  auto contextField=member(engineClass,fields[0],"ObjectProperty");
  for(size_t i=0;i<7;++i){
   ex(0x0f);ex(1);auto dest=ref();require(dest==member(engineClass,fields[i],"ObjectProperty"),"actual engine localization field");
   ex(0x11);ex(0x17);ex(0x0b);ex(0x0b);ex(0x20);auto cls=ref();require(b_.qualified(cls)==std::string("XComGame.")+classes[i],"actual new localization class");ex(0x0b);target(dest,cls);
   auto gate=original_spawn_class_gate(b_,cls);require(!(gate.serializedFlags&0x02000001u),"actual concrete localization object class");
   require(!object(engine_).defaults.contains(fields[i]),"actual initially null localization pointer");auto o=defaults(cls);
   if(i==0)require(o.defaults.empty(),"actual empty context default");else{
    auto chain=world_ancestry(b_,cls);require(std::find(chain.begin(),chain.end(),*type)!=chain.end(),"actual localization tag ancestry");
    require(o.defaults.size()==1&&o.defaults.contains("Tag"),"actual localization tag CDO");(void)stringValue(o.defaults.at("Tag"));
    ex(0x55);ex(0x19);ex(1);require(ref()==contextField&&shell_word(c)==9,"actual context object scope");require(ref()==array,"actual tag list property");ex(0);ex(1);require(ref()==array&&shell_word(c)==10,"actual append expression span");ex(1);require(ref()==dest,"actual appended localization pointer");ex(0x16);
   }objects.push_back(std::move(o));
  }ex(4);ex(0x0b);ex(0x53);require(c.p==c.b.size(),"actual complete BuildLocalization");
  // Declared clean source-only context: native new remap provider is
  // absent, so original explicit class, self outer, empty name, zero
  // flags/template take direct StaticConstructObject branch. Native
  // DynArrayAddItem appends each pointer in source order.
  for(size_t i=0;i<7;++i){auto h=insert(std::move(objects[i]),engine_);engineFields_.emplace(fields[i],h);if(i)localTags_.push_back(h);}
  return localTags_;
 }
 std::pair<RuntimeHandle,RuntimeHandle> enterManagerInit(){
  require(localTags_.size()==6&&engineFields_.size()==7&&!eventManager_&&!analytics_&&records_.size()+2<=16,"actual post-localization manager allocation sequence");
  auto cl=object(engine_).cls;
  auto event=b_.root_class(2,"X2EventManager"),analytics=b_.root_class(2,"AnalyticsManager");require(event&&analytics,"actual native manager class declarations");
  auto ownerField=[&](const char*n,ScriptRef cls){auto field=member(cl,n,"ObjectProperty");auto raw=b_.payload(field);Cursor c{raw,raw.size()-4};require(b_.resolve(field.source,c.i32())==cls&&!object(engine_).defaults.contains(n),"actual manager source pointer type and initially null");};
  ownerField("EventManager",*event);ownerField("m_AnalyticsManager",*analytics);
  auto ev=defaults(*event),an=defaults(*analytics);require(!(original_spawn_class_gate(b_,*event).serializedFlags&1)&&!(original_spawn_class_gate(b_,*analytics).serializedFlags&1),"actual concrete manager class");
  eventManager_=insert(std::move(ev),engine_);engineFields_.emplace("EventManager",eventManager_);
  analytics_=insert(std::move(an),engine_);engineFields_.emplace("m_AnalyticsManager",analytics_);
  // Original next instruction calls AnalyticsManager::Init vtable +0x298.
  // No original telemetry/session/platform dependency is faked or called.
  return {eventManager_,analytics_};
 }
 std::pair<size_t,size_t> initializeAnalytics(const NativeAnalyticsMetadata&native){
  require(eventManager_&&analytics_&&!analyticsInitialized_&&metricFilter_.empty()&&registrations_.empty()&&native.metrics.size()==351&&native.rows.size()==40&&native.category=="XComGame.AnalyticsManager","actual declared new local analytics registry");
  auto fold=[](std::string x){for(auto& c:x)if(c>='A'&&c<='Z')c=char(c+32);return x;};
  std::set<std::string> metrics;for(auto& n:native.metrics)require(metrics.insert(fold(n)).second,"duplicate actual metric key");
  auto a=object(analytics_);auto e=object(eventManager_);require(a.outer==engine_&&e.outer==engine_,"actual engine manager ownership");
  auto init=nativeMethod(a.cls,"Init"),reg=nativeMethod(e.cls,"RegisterForEvent");(void)init;(void)reg;
  std::map<std::string,LocalRegistration> pending;
  for(auto& [callback,event,mode]:native.rows){
   auto fn=b_.method(a.cls,std::nullopt,ExactName::ansi(callback));require(fn.has_value()&&mode==1,"actual analytics delegate target/mode");
   require(pending.emplace(fold(event),LocalRegistration{event,callback,native.category,a.cdo,*fn,uint8_t(mode),50}).second,"nonempty or duplicate actual event registration");
  }
  // Original BuildFiraxisMetricsSet inserts only local static metric
  // names. Original Init obtains actual EventManager then its own class
  // CDO and registers 40 distinct event IDs, callbacks on that CDO,
  // mode 1/priority 50, null delegate object/source/filter, category
  // string. Empty registry and unique events take native create branch;
  // no event is fired, no analytics record or external request exists.
  metricFilter_=std::move(metrics);registrations_=std::move(pending);analyticsInitialized_=true;
  return {metricFilter_.size(),registrations_.size()};
 }
 bool analyticsInitialized()const{return analyticsInitialized_;}
 uint64_t analyticsFingerprint()const{
  require(analyticsInitialized_,"actual local analytics registration");
  uint64_t h=14695981039346656037ull;
  auto add=[&](std::string_view s){for(char c:s){h^=uint8_t(c);h*=1099511628211ull;}h^=0;h*=1099511628211ull;};
  for(auto& n:metricFilter_)add(n);
  for(auto& [key,row]:registrations_){add(key);add(row.callback);add(row.category);add(std::to_string(row.mode));add(std::to_string(row.priority));}
  return h;
 }
 struct AchievementPending{RuntimeHandle handle;size_t own=0,shared=0;ScriptRef callback;size_t stored=0;uint64_t fingerprint=0;};
 AchievementPending enterAchievementInit(const NativeAchievementMetadata&native){
  require(analyticsInitialized_&&registrations_.size()==40&&!achievement_&&achievementRegistrations_.empty()&&native.rows.size()==21&&native.category=="XComGame.X2AchievementTracker","actual achievement startup sequence");
  auto cls=b_.root_class(2,"X2AchievementTracker");require(cls.has_value(),"actual achievement class");auto field=member(object(engine_).cls,"m_AchievementTracker","ObjectProperty");auto raw=b_.payload(field);Cursor c{raw,raw.size()-4};require(b_.resolve(field.source,c.i32())==cls&&!object(engine_).defaults.contains("m_AchievementTracker"),"actual achievement owner pointer");
  auto tr=defaults(*cls);nativeMethod(*cls,"Init");auto on=b_.method(*cls,std::nullopt,ExactName::ansi("OnInit"));require(on&&b_.qualified(*on)=="XComGame.X2AchievementTracker.OnInit","actual final ProcessEvent target");
  auto script=b_.payload(*on);auto f=read_frontend_field(b_.package(on->source).meta,on->object,script);require(f.scriptData==478&&f.scriptMemory==682,"actual OnInit source extent");
  auto fold=[](std::string x){for(auto& ch:x)if(ch>='A'&&ch<='Z')ch=char(ch+32);return x;};
  std::set<std::string> seen;std::vector<LocalRegistration> pending;size_t shared=0;uint64_t digest=14695981039346656037ull;
  auto add=[&](std::string_view x){for(char ch:x){digest^=uint8_t(ch);digest*=1099511628211ull;}digest^=0;digest*=1099511628211ull;};
  for(auto& [cb,event,priority]:native.rows){auto fn=b_.method(*cls,std::nullopt,ExactName::ansi(cb));auto key=fold(event);require(fn&&seen.insert(key).second&&(priority==45||priority==50),"actual distinct tracker delegate");if(auto it=registrations_.find(key);it!=registrations_.end()){require(it->second.ownerCDO!=tr.cdo,"actual separate event listener");++shared;}
   pending.push_back({event,cb,native.category,tr.cdo,*fn,1,priority});for(auto k:{key,cb,native.category,std::to_string(priority)})add(k);
  }
  // The original native RegisterForEvent adds a listener distinct by
  // object/CDO and delegate even where Analytics already registered.
  // This pending registry records both; it does not dispatch the events
  // or claim native full ordering of listeners or completion of OnInit.
  achievement_=insert(std::move(tr),engine_);engineFields_.emplace("m_AchievementTracker",achievement_);achievementRegistrations_=std::move(pending);achievementOnInit_=*on;
  return {achievement_,achievementRegistrations_.size(),shared,*on,size_t(f.scriptData),digest};
 }
 RuntimeHandle engineField(std::string n)const{auto it=engineFields_.find(n);return it==engineFields_.end()?RuntimeHandle{}:it->second;}
 std::string tagValue(RuntimeHandle h)const{return stringValue(object(h).defaults.at("Tag"));}
 const BootObject& object(RuntimeHandle h)const{require(h&&h.generation==epoch_&&h.slot<=records_.size()&&records_[h.slot-1].handle==h,"stale engine boot handle");return records_[h.slot-1];}
 RuntimeHandle getEngine()const{return engine_;}
 RuntimeHandle getContentManager(RuntimeHandle h)const{require(h==engine_&&engine_,"actual engine handle required");return content_;} // native +0xcd8 is null before assignment
 RuntimeHandle red()const{return red_;}
 bool redActivated()const{return redActivated_;}
 uint64_t scriptWarningFlags()const{return scriptWarningFlags_;}
 bool complete()const{return complete_;}
 void rollback(){require(epoch_!=UINT32_MAX,"boot generation cap");++epoch_;records_.clear();transient_={};engine_={};red_={};content_={};redActivated_=false;scriptWarningFlags_=0;seed_={};names_.clear();localTags_.clear();engineFields_.clear();eventManager_={};analytics_={};metricFilter_.clear();registrations_.clear();analyticsInitialized_=false;achievement_={};achievementRegistrations_.clear();achievementOnInit_={};complete_=false;}
};
}
