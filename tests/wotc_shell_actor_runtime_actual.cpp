#include "../src/wotc_shell_engine.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=5)return 1;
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
 auto p=shell_environment_plan(m,roots,bindings);auto cs=actual_shell_local_classes(bindings);auto options=execute_mutator_option_gate(bindings,cs.shell,"");
 auto path=std::filesystem::path(argv[4]).parent_path().parent_path();
 EngineBootRuntime boot(bindings);auto engine=boot.begin(read_engine_class_layer(path.parent_path()/"engine/config/baseengine.ini"),read_engine_class_layer(path/"config/defaultengine.ini"));
 auto eh=boot.getEngine(),rh=boot.red();auto& eo=boot.object(eh);auto& ro=boot.object(rh);
 require(eh&&rh&&ro.outer==eh&&boot.redActivated()&&boot.scriptWarningFlags()==0x100000000000ull&&!boot.getContentManager(eh)&&!boot.complete()&&!engine.contentCandidate.handle&&engine.contentCandidate.outer==eh,"actual pending engine boot");
 std::cout<<"E "<<eo.cls.object<<' '<<eo.cdo.object<<' '<<eo.defaults.size()<<' '<<eh.slot<<' '<<eo.outer.slot<<' '<<ro.cls.object<<' '<<ro.cdo.object<<' '<<rh.slot<<' '<<ro.outer.slot<<' '<<boot.redActivated()<<' '<<engine.content.object<<' '<<engine.contentCandidate.cdo.object<<' '<<engine.contentCandidate.defaults.size()<<' '<<engine.loadingEvents<<' '<<boot.getContentManager(eh).slot<<'\n';
 std::cout<<"N 769 ScriptWarning "<<boot.scriptWarningFlags()<<'\n';
 auto counter=mach_absolute_time();auto seed=boot.initializeSeed(counter);require(seed.initialized&&seed.requests==1&&seed.seed==uint32_t(counter)&&seed.globalSRand==seed.seed&&seed.macdoze==seed.seed&&seed.engineSync==seed.seed&&seed.cdoLastInit==seed.seed,"actual native seed initialization");
 std::cout<<"Q "<<seed.counter<<' '<<seed.requests<<' '<<seed.seed<<' '<<first_macdoze_next(seed.seed)<<'\n';
 auto bootOuter=eo.outer;auto config=inspect_name_list_config(path);auto names=boot.initializeNameLists(config);require(names.size()==2&&boot.object(names[0]).outer==bootOuter&&boot.object(names[1]).outer==bootOuter,"actual NameList ownership");
 std::cout<<"L "<<config.files<<' '<<config.bytes<<' '<<boot.object(names[0]).cls.object<<' '<<boot.object(names[1]).cls.object<<' '<<names[0].slot<<' '<<names[1].slot<<'\n';
 auto tags=boot.buildLocalization();require(tags.size()==6&&boot.engineField("LocalizeContext"),"actual complete localization callback");
 std::cout<<"T "<<boot.engineField("LocalizeContext").slot;for(auto h:tags)std::cout<<' '<<h.slot<<':'<<boot.tagValue(h);std::cout<<'\n';
 auto managers=boot.enterManagerInit();require(boot.object(managers.first).outer==eh&&boot.object(managers.second).outer==eh&&!boot.getContentManager(eh),"actual pending analytics lifecycle");
 std::cout<<"M "<<managers.first.slot<<' '<<boot.object(managers.first).cls.object<<' '<<boot.object(managers.first).defaults.size()<<' '<<managers.second.slot<<' '<<boot.object(managers.second).cls.object<<' '<<boot.object(managers.second).defaults.size()<<'\n';
 auto exe=path.parent_path().parent_path().parent_path()/"XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC";auto analytics=boot.initializeAnalytics(read_analytics_literals(exe));require(analytics.first==351&&analytics.second==40&&boot.analyticsInitialized()&&!boot.getContentManager(eh),"actual completed local analytics init");
 std::cout<<"Y "<<analytics.first<<' '<<analytics.second<<' '<<boot.analyticsInitialized()<<' '<<boot.analyticsFingerprint()<<'\n';
 auto tracker=boot.enterAchievementInit(read_achievement_literals(exe));require(tracker.own==21&&boot.object(tracker.handle).outer==eh&&!boot.getContentManager(eh)&&!boot.complete(),"actual pending achievement script gate");
 std::cout<<"J "<<tracker.handle.slot<<' '<<boot.object(tracker.handle).cls.object<<' '<<boot.object(tracker.handle).defaults.size()<<' '<<tracker.own<<' '<<tracker.shared<<' '<<tracker.callback.object<<' '<<tracker.stored<<' '<<tracker.fingerprint<<'\n';
 boot.rollback();require(!boot.getEngine()&&!boot.red()&&!boot.scriptWarningFlags(),"actual engine rollback");bool invalid=false;try{boot.object(eh);}catch(const std::exception&){invalid=true;}require(invalid&&!boot.analyticsInitialized(),"engine handle and local registrations invalidated");
 ShellActorRuntime runtime(bindings,m,roots);
 std::cout<<"W "<<roots.world<<' '<<roots.level<<' '<<roots.worldInfo<<' '<<runtime.actors()<<'\n';
 for(int i=0;i<1;++i){
 auto h=runtime.allocateEnvironment(p,cs,options);auto&a=runtime.actor(h);require(a.environment.has_value(),"actual actor environment state");
 auto writes=runtime.setEnableCaptures(h,false);std::cout<<"A "<<h.slot<<' '<<a.name.encoded.substr(1)<<' '<<a.name.instance<<' '<<a.outer.slot<<' '<<a.owner.slot<<' '<<a.worldInfo.slot<<' '<<a.fields.size()<<' '<<a.stateFrame<<' '<<a.initialized<<' '<<a.prePlayed<<' '<<a.postPlayed<<' '<<a.environment->enable<<' '<<a.environment->done<<' '<<writes<<' '<<runtime.actors()<<' '<<runtime.bucket(p.managerClass)<<'\n';
 }
 auto owner=runtime.actor(runtime.worldInfo());std::cout<<"O "<<owner.children.size()<<' '<<owner.children[0].slot<<'\n';
 bool duplicate=false;try{runtime.allocateEnvironment(p,cs,options);}catch(const std::exception&){duplicate=true;}require(duplicate,"duplicate source WorldInfo manager");
 auto plan=shell_gri_plan(bindings,roots);auto gri=runtime.beginGRI(plan,options);auto&ga=runtime.actor(gri.handle);
 require(gri.assignedWorld&&gri.baseComplete&&!gri.completed&&ga.stateFrame&&ga.prePlayed&&!ga.postPlayed&&!ga.initialized&&!ga.owner&&runtime.pendingWorldGRI()==gri.handle,"pending actual GRI lifecycle");
 std::cout<<"G "<<gri.handle.slot<<' '<<ga.name.encoded.substr(1)<<' '<<ga.name.instance<<' '<<ga.outer.slot<<' '<<ga.owner.slot<<' '<<ga.worldInfo.slot<<' '<<ga.fields.size()<<' '<<gri.storedPC<<' '<<gri.matchingPRI<<' '<<gri.matchingTeams<<' '<<runtime.actors()<<' '<<runtime.bucket(plan.gri.cls)<<'\n';
 auto&sa=runtime.actor(gri.sound);require(sa.owner==gri.handle&&sa.stateFrame&&sa.inheritedPrePlayed&&!sa.prePlayed&&!sa.postPlayed,"pending actual sound lifecycle");
 std::cout<<"S "<<gri.sound.slot<<' '<<sa.name.encoded.substr(1)<<' '<<sa.outer.slot<<' '<<sa.owner.slot<<' '<<sa.fields.size()<<' '<<gri.soundBanks<<'\n';
 runtime.rollbackGRIPrefix(gri.handle);require(!runtime.pendingWorldGRI()&&runtime.bucket(plan.gri.cls)==0,"pending GRI rolled back");
 bool stale=false;try{runtime.actor(gri.handle);}catch(const std::exception&){stale=true;}require(stale,"rolled back GRI handle invalid");
 bool soundStale=false;try{runtime.actor(gri.sound);}catch(const std::exception&){soundStale=true;}require(soundStale,"rolled back sound handle invalid");
 std::cout<<"X "<<runtime.actors()<<' '<<runtime.bucket(plan.gri.cls)<<' '<<stale<<'\n';
 std::cout<<"R portable source-backed no-component actor lifecycle only; not a globally initialized original shell or menu\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
