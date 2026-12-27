#pragma once
#include "wotc_shell_latent.hpp"
#include "wotc_world_graph.hpp"
namespace xcom_native {
inline uint8_t shell_byte(Cursor&c){c.need(1);return c.b[c.p++];}
inline uint16_t shell_word(Cursor&c){auto lo=shell_byte(c),hi=shell_byte(c);return uint16_t(lo)|(uint16_t(hi)<<8);}
struct ShellEnvironmentPlan{
 ScriptRef ownerClass{},creator{},dest{},managerClass{},cdo{},setter{},enable{},done{},parameter{},equal{};
 int32_t world=0,level=0,owner=0;bool initialEnable=false,initialDone=false;size_t spawnOffset=0;
};
inline ShellEnvironmentPlan shell_environment_plan(const PackageMetadata&m,const WorldMapRoots& roots,const ScriptBindings&b){
 ShellEnvironmentPlan p;p.world=roots.world;p.level=roots.level;p.owner=roots.worldInfo;
 require(m.object(p.owner).outer==p.level&&m.object(p.level).outer==p.world,"actual map actor ownership");
 p.ownerClass=world_class_link(m,m.object(p.owner).cls,b);
 require(b.qualified(p.ownerClass)=="Engine.WorldInfo","actual WorldInfo");
 auto member=[&](ScriptRef c,const char*n,const char*k){auto x=b.child(c,ExactName::ansi(n),k);require(x.has_value(),"unqualified environment member");return *x;};
 p.creator=member(p.ownerClass,"PreBeginPlay","Function");p.dest=member(p.ownerClass,"MyLocalEnvMapManager","ObjectProperty");
 auto bytes=b.payload(p.creator);auto& e=b.package(p.creator.source).meta;auto f=read_frontend_field(e,p.creator.object,bytes);
 require(f.scriptData==826,"actual PreBeginPlay extent");
 Cursor c{std::span<const uint8_t>(bytes).subspan(f.scriptOffset,f.scriptData),713};p.spawnOffset=c.p;
 auto ref=[&](Cursor&c){auto r=b.resolve(p.creator.source,c.i32());require(r.has_value(),"environment creation reference");return *r;};
 require(shell_byte(c)==0x0f&&shell_byte(c)==1&&ref(c)==p.dest&&shell_byte(c)==0x1c,"actual world manager assignment");
 auto spawn=ref(c);require(b.qualified(spawn)=="Engine.Actor.Spawn"&&shell_byte(c)==0x20,"actual spawn class expression");
 p.managerClass=ref(c);require(b.qualified(p.managerClass)=="Engine.X2LocalEnvMapManager"&&shell_byte(c)==0x17,"actual manager class and Self owner");
 for(int i=0;i<6;++i)require(shell_byte(c)==0x4a,"actual omitted Spawn argument");
 require(shell_byte(c)==0x16,"actual spawn endpoint");
 auto lineage=world_ancestry(b,p.managerClass);require(std::any_of(lineage.begin(),lineage.end(),[&](auto r){return b.qualified(r)=="Engine.Actor";}),"manager Actor ancestry");
 auto target=b.payload(p.dest);Cursor d{target,48};require(b.resolve(p.dest.source,d.i32())==p.managerClass,"manager destination type");
 p.cdo={p.managerClass.source,class_default_ref(e,p.managerClass.object,b.payload(p.managerClass))};
 p.setter=member(p.managerClass,"SetEnableCaptures","Function");p.enable=member(p.managerClass,"bEnableCaptures","BoolProperty");p.done=member(p.managerClass,"bDoneWithInitialCaptures","BoolProperty");p.parameter=member(p.setter,"bInEnable","BoolProperty");
 auto core=b.root_class(0,"Object");require(core.has_value(),"Core Object");
 p.equal=member(*core,"EqualEqual_BoolBool","Function");auto ed=read_frontend_field(b.package(p.equal.source).meta,p.equal.object,b.payload(p.equal));require(ed.nativeToken==242,"original bool equality index");
 // Source class declaration owns both BoolProperties; the normal native
 // zero-fill/default-copy constructor path is pinned independently.
 for(auto layer:lineage){
  auto&lm=b.package(layer.source).meta;auto cd=class_default_ref(lm,layer.object,b.payload(layer));auto raw=b.payload({layer.source,cd});
  for(auto t:read_cdo_envelopes(lm,cd,raw)){
   auto n=ascii_name(lm,t.name);if(n!="bEnableCaptures"&&n!="bDoneWithInitialCaptures")continue;
   require(!t.arrayIndex&&!t.name.instance&&ascii_name(lm,t.type)=="BoolProperty","manager CDO bool");
   (n=="bEnableCaptures"?p.initialEnable:p.initialDone)=t.boolean;
  }
 }
 return p;
}
// Only two exact reflected properties in this source-bound candidate.
// Not admitted into a globally executing world: SpawnActor's collision,
// ownership, callbacks and prior lifecycle remain separate required gates.
struct ShellEnvironmentCandidate {ShellEnvironmentPlan source;bool enable=false,done=false;};
inline ShellEnvironmentCandidate construct_shell_environment_candidate(const ShellEnvironmentPlan&p){return {p,p.initialEnable,p.initialDone};}
inline size_t execute_shell_environment_setter(const ScriptBindings&b,ShellEnvironmentCandidate&actor,bool argument){
 auto&p=actor.source;auto raw=b.payload(p.setter);auto& m=b.package(p.setter.source).meta;auto f=read_frontend_field(m,p.setter.object,raw);
 require(f.scriptData==36&&f.scriptMemory==52,"actual environment setter extent");
 Cursor c{std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData)};size_t mem=0;
 auto byte=[&](){++mem;return shell_byte(c);};auto ref=[&](){mem+=8;auto r=b.resolve(p.setter.source,c.i32());require(r.has_value(),"setter operand");return *r;};
 auto field=[&](bool inst){require(byte()==0x2d&&byte()==(inst?1:0),"actual bool operand");return ref();};
 require(byte()==0x14&&field(true)==p.enable&&field(false)==p.parameter,"actual bool assignment");
 bool nextEnable=argument,nextDone=actor.done;
 require(byte()==7,"actual conditional");mem+=2;auto jump=shell_word(c);
 require(byte()==242&&field(false)==p.parameter&&byte()==0x27&&byte()==0x16,"actual equality condition");
 bool take=(argument==true);
 require(byte()==0x14&&field(true)==p.done&&byte()==0x28,"actual completion reset assignment");
 require(mem==jump,"qualified actual branch target boundary");
 if(take)nextDone=false;
 require(byte()==4&&byte()==0x0b&&byte()==0x53&&c.p==c.b.size()&&mem==f.scriptMemory,"actual setter return/end");
 actor.enable=nextEnable;actor.done=nextDone;return take?2:1;
}
struct ShellLocalClasses {ScriptRef shell{},controller{},gri{},hud{};};
inline ShellLocalClasses actual_shell_local_classes(const ScriptBindings&b){
 auto s=b.root_class(2,"XComShell");require(s.has_value(),"actual shell class");ShellLocalClasses r;r.shell=*s;
 auto& m=b.package(s->source).meta;auto cd=class_default_ref(m,s->object,b.payload(*s));auto raw=b.payload({s->source,cd});
 for(auto t:read_cdo_envelopes(m,cd,raw)){
  auto n=ascii_name(m,t.name);ScriptRef* dest=n=="PlayerControllerClass"?&r.controller:n=="GameReplicationInfoClass"?&r.gri:n=="HUDType"?&r.hud:nullptr;
  if(!dest)continue;require(ascii_name(m,t.type)=="ObjectProperty"&&t.valueSize==4&&!t.arrayIndex,"actual shell class tag");Cursor c{raw,t.valueOffset};auto found=b.resolve(s->source,c.i32());require(found&&b.is_kind(*found,"Class"),"actual shell class target");*dest=*found;
 }
 require(b.qualified(r.controller)=="XComGame.XComShellController"&&b.qualified(r.gri)=="XComGame.XComShellGRI"&&b.qualified(r.hud)=="XComGame.XComShellHUD","actual selected shell classes");return r;
}
}
