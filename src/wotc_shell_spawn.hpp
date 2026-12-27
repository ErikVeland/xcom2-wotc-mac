#pragma once
#include "wotc_shell_login.hpp"
#include "wotc_option_vm.hpp"
namespace xcom_native {
struct SpawnClassGate{ScriptRef cls{},cdo{};uint32_t serializedFlags=0;bool actor=false,passes=false;};
inline SpawnClassGate original_spawn_class_gate(const ScriptBindings&b,ScriptRef cls){
 require(b.is_kind(cls,"Class"),"actual Spawn class");auto&m=b.package(cls.source).meta;auto bytes=b.payload(cls);auto f=read_frontend_field(m,cls.object,bytes);
 // Installed UClass::Serialize immediately after UState::Serialize reads
 // class flags to native +0x138. Actual UWorld SpawnActor masks 0x02000001.
 Cursor c{bytes,f.tailOffset+14+12*size_t(f.stateMapCount)};auto flags=c.u32();
 auto line=world_ancestry(b,cls);bool actor=std::any_of(line.begin(),line.end(),[&](auto x){return b.qualified(x)=="Engine.Actor";});
 return {cls,{cls.source,class_default_ref(m,cls.object,bytes)},flags,actor,actor&&!(flags&0x02000001u)};
}
struct MutatorOptionGate{bool empty=false;std::string requested;uint16_t skipMemory=0;};
inline MutatorOptionGate execute_mutator_option_gate(const ScriptBindings&b,ScriptRef cls,const std::string& options){
 auto engine=b.root_class(1,"GameInfo");require(engine.has_value(),"actual Engine.GameInfo");
 auto method=[&](ScriptRef owner,const char*n){auto x=b.method(owner,std::nullopt,ExactName::ansi(n));require(x.has_value(),"actual mutator method");return *x;};
 auto init=method(*engine,"InitGame");auto&m=b.package(init.source).meta;auto raw=b.payload(init);auto f=read_frontend_field(m,init.object,raw);require(f.scriptData==1633&&f.scriptMemory==2281,"actual Engine.GameInfo.InitGame extent");
 Cursor c{std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData),681};
 auto ref=[&](){auto r=b.resolve(init.source,c.i32());require(r.has_value(),"actual mutator ref");return *r;};
 require(shell_byte(c)==0x0f&&shell_byte(c)==0,"actual mutator option assignment");auto dst=ref();require(b.is_kind(dst,"StrProperty")&&b.object(dst).outer==init.object,"mutator local string");
 require(shell_byte(c)==0x1b,"actual ParseOption virtual call");auto ni=c.i32(),number=c.i32();require(ni>=0&&size_t(ni)<m.nameTable.size()&&!number,"mutator parse name");
 auto name=ascii_name(m,{m.nameTable[ni],number});require(name=="ParseOption"&&shell_byte(c)==0,"mutator input expression");
 auto optionInput=ref();require(b.qualified(optionInput)=="Engine.GameInfo.InitGame.Options","actual InitGame Options field");require(shell_byte(c)==0x1f,"actual Mutator constant");
 std::string key;for(auto q=shell_byte(c);q;q=shell_byte(c)){require(key.size()<16,"mutator option key");key+=char(q);}
 require(key=="Mutator"&&shell_byte(c)==0x16&&shell_byte(c)==7,"actual branch expression");
 auto target=shell_word(c);require(target==0x49e&&shell_byte(c)==123&&shell_byte(c)==0&&ref()==dst&&shell_byte(c)==0x1f&&shell_byte(c)==0&&shell_byte(c)==0x16,"actual nonempty string branch");
 std::set<ScriptRef,ScriptRefLess> accepted;for(auto s:{"GetIntOption","ParseOption","GrabOption","GetKeyValue"})accepted.insert(method(*engine,s));
 auto option=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(options)}),search=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(key)});
 OptionArgument args[]={{option,false},{search,false}};auto result=OptionVm(b,std::move(accepted),actual_option_native_declarations(b),true).run(cls,method(cls,"ParseOption"),args);
 require(result.complete&&result.value&&std::holds_alternative<std::string>(*result.value),"actual Mutator ParseOption failed");
 auto value=std::get<std::string>(*result.value);return {value.empty(),value,target};
}
struct ShellGRIPlan {ShellLocalClasses classes;ScriptRef pre{},superPre{},init{},dest{},classField{},worldField{},gameClassField{},received{},controllerSpawn{};SpawnClassGate gri{},controller{};int32_t world=0,level=0,worldInfo=0;};
inline ShellGRIPlan shell_gri_plan(const ScriptBindings&b,const WorldMapRoots&r){
 ShellGRIPlan p;p.classes=actual_shell_local_classes(b);p.world=r.world;p.level=r.level;p.worldInfo=r.worldInfo;
 auto method=[&](ScriptRef cls,const char*n){auto q=b.method(cls,std::nullopt,ExactName::ansi(n));require(q.has_value(),"GRI actual method");return *q;};
 auto game=b.root_class(1,"GameInfo");require(game.has_value(),"actual GameInfo");
 p.pre=method(p.classes.shell,"PreBeginPlay");p.superPre=method(*game,"PreBeginPlay");p.init=method(p.classes.shell,"InitGameReplicationInfo");p.controllerSpawn=method(p.classes.shell,"SpawnPlayerController");
 require(b.qualified(p.pre)=="XComGame.XComGameInfo.PreBeginPlay"&&b.qualified(p.superPre)=="Engine.GameInfo.PreBeginPlay"&&b.qualified(p.init)=="Engine.GameInfo.InitGameReplicationInfo","actual GRI creation call chain");
 p.gri=original_spawn_class_gate(b,p.classes.gri);p.controller=original_spawn_class_gate(b,p.classes.controller);require(p.gri.passes&&p.controller.passes,"actual GRI/controller class preflight");
 auto decode=[&](ScriptRef fn,auto block){auto raw=b.payload(fn);auto&m=b.package(fn.source).meta;auto f=read_frontend_field(m,fn.object,raw);Cursor c{std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData)};
  auto ref=[&](){auto q=b.resolve(fn.source,c.i32());require(q.has_value(),"actual GRI ref");return *q;};
  auto named=[&](){auto ni=c.i32(),nu=c.i32();require(ni>=0&&size_t(ni)<m.nameTable.size()&&!nu,"actual GRI name");return ascii_name(m,{m.nameTable[ni],nu});};
  block(c,ref,named);};
 auto expect=[&](Cursor&c,uint8_t v){require(shell_byte(c)==v,"actual GRI opcode");};
 decode(p.pre,[&](Cursor&c,auto ref,auto){expect(c,0x1c);require(ref()==p.superPre,"actual inherited PreBeginPlay");expect(c,0x16);});
 decode(p.superPre,[&](Cursor&c,auto ref,auto name){
  expect(c,0x0f);expect(c,1);require(b.qualified(ref())=="Engine.GameInfo.AdjustedNetSpeed","actual first PreBeginPlay assignment");expect(c,1);require(b.qualified(ref())=="Engine.GameInfo.MaxDynamicBandwidth","actual assigned source");
  expect(c,0x1b);require(name()=="SetGameSpeed","actual PreBeginPlay SetGameSpeed");expect(c,1);require(b.qualified(ref())=="Engine.GameInfo.GameSpeed","actual current GameSpeed");expect(c,0x16);
  expect(c,0x0f);expect(c,1);p.dest=ref();require(b.qualified(p.dest)=="Engine.GameInfo.GameReplicationInfo","actual GRI destination");
  expect(c,0x1c);require(b.qualified(ref())=="Engine.Actor.Spawn","actual GRI spawn");expect(c,1);p.classField=ref();require(b.qualified(p.classField)=="Engine.GameInfo.GameReplicationInfoClass","actual GRI class field");
  for(int i=0;i<7;++i)expect(c,0x4a);expect(c,0x16);
  expect(c,0x0f);expect(c,0x19);expect(c,1);require(b.qualified(ref())=="Engine.Actor.WorldInfo","actual world GRI context");require(shell_word(c)==9,"actual context span");
  p.worldField=ref();require(b.qualified(p.worldField)=="Engine.WorldInfo.GRI","actual world GRI destination");expect(c,0);expect(c,1);require(ref()==p.worldField,"actual world GRI assignment field");expect(c,1);require(ref()==p.dest,"actual assigned GRI");
  expect(c,0x1b);require(name()=="InitGameReplicationInfo","actual GRI callback");expect(c,0x16);expect(c,4);expect(c,0x0b);expect(c,0x53);require(c.p==c.b.size(),"actual PreBeginPlay end");
 });
 decode(p.init,[&](Cursor&c,auto ref,auto name){
  expect(c,0x0f);expect(c,0x19);expect(c,1);require(ref()==p.dest,"actual GRI assignment context");require(shell_word(c)==9,"actual class context");p.gameClassField=ref();require(b.qualified(p.gameClassField)=="Engine.GameReplicationInfo.GameClass","actual GRI GameClass");
  expect(c,0);expect(c,1);require(ref()==p.gameClassField,"actual GameClass destination");expect(c,1);require(b.qualified(ref())=="Core.Object.Class","actual self.Class source");
  expect(c,0x19);expect(c,1);require(ref()==p.dest&&shell_word(c)==10&&c.i32()==0,"actual callback context");expect(c,0);expect(c,0x1b);auto methodName=name();require(methodName=="ReceivedGameClass","actual GameClass callback");
  p.received=method(p.classes.gri,methodName.c_str());require(b.qualified(p.received)=="XComGame.XComTacticalGRI.ReceivedGameClass","actual virtual override");expect(c,0x16);expect(c,4);expect(c,0x0b);expect(c,0x53);require(c.p==c.b.size(),"actual GRI init callback end");
 });
 decode(p.controllerSpawn,[&](Cursor&c,auto ref,auto){
  expect(c,4);expect(c,0x1c);require(b.qualified(ref())=="Engine.Actor.Spawn","actual controller spawn");expect(c,1);require(b.qualified(ref())=="Engine.GameInfo.PlayerControllerClass","actual controller class field");
  expect(c,0x4a);expect(c,0x4a);expect(c,0);require(b.is_kind(ref(),"StructProperty"),"actual controller location");expect(c,0);require(b.is_kind(ref(),"StructProperty"),"actual controller rotation");for(int i=0;i<3;++i)expect(c,0x4a);expect(c,0x16);
 });
 return p;
}
// Actual source type/ownership record and qualified assignment, not
// a successfully spawned global actor. Never calls ReceivedGameClass
// until the original native spawn and prior initialization are satisfied.
struct ShellGRICandidate{ShellGRIPlan source;ScriptRef gameClass{};};
inline ShellGRICandidate execute_gri_game_class_candidate(const ShellGRIPlan&p){require(p.gri.passes&&p.world&&p.level&&p.worldInfo,"actual source GRI context");return {p,p.classes.shell};}
}
