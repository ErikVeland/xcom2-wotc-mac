#pragma once
#include "wotc_startup_bindings.hpp"
#include <bit>
#include <cmath>
namespace xcom_native {
// Exact portable latent arithmetic from the installed Actor::execSleep
// and PollSleep. State-frame ownership is deliberately outside this
// bounded gate. No world object, actor or manager is manufactured.
struct ShellLatentFrame {
 size_t pc=0; uint16_t pending=0; float remaining=0;
 void sleep(float seconds,size_t resume){
  require(!pending&&std::isfinite(seconds),"unsupported latent state");
  pending=0x180;remaining=seconds;pc=resume;
 }
 bool poll(float delta){
  require(pending==0x180&&std::isfinite(delta)&&delta>=0,"unqualified latent tick");
  remaining=remaining-delta;
  if(double(remaining)<double(delta)*0.5)pending=0;
  return pending==0;
 }
};
struct ShellBeginWitness {ScriptRef state{},sleep{},worldInfo{},manager{};float seconds=0;size_t resume=0;};
inline ShellBeginWitness shell_begin(const ScriptBindings& b){
 auto cls=b.root_class(2,"XComShell");require(cls.has_value(),"XComShell class");
 auto state=b.child(*cls,ExactName::ansi("Running"),"State");require(state.has_value(),"actual Running state");
 auto sleep=b.method(*cls,state,ExactName::ansi("Sleep"));require(sleep&&b.qualified(*sleep)=="Engine.Actor.Sleep","actual Actor.Sleep declaration");
 auto sb=b.payload(*sleep);auto sf=read_frontend_field(b.package(sleep->source).meta,sleep->object,sb);
 require(sf.nativeToken==256,"actual sleep native token");
 auto raw=b.payload(*state);auto&pm=b.package(state->source).meta;auto f=read_frontend_field(pm,state->object,raw);
 require(f.scriptMemory==393&&f.scriptData==301,"exact Running state extent");
 auto code=std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData);
 auto name=[&](Cursor&c){auto n=c.i32(),i=c.i32();require(n>=0&&size_t(n)<pm.nameTable.size()&&!i,"qualified state name");return ascii_name(pm,{pm.nameTable[n],i});};
 // Last 26 stored bytes are the exact actual label table plus EndOfScript.
 Cursor label{code,275};auto byte=[](Cursor& c){c.need(1);return c.b[c.p++];};
 require(byte(label)==0x0c&&name(label)=="Begin"&&label.u32()==0&&name(label)=="None"&&label.u32()==65535&&byte(label)==0x53&&label.p==code.size(),"actual Begin label");
 Cursor c{code};require(byte(c)==0x61&&byte(c)==0&&byte(c)==0x1e,"actual first native Sleep expression");
 auto sec=std::bit_cast<float>(c.u32());require(byte(c)==0x16,"actual Sleep parameter endpoint");auto resume=c.p;
 require(byte(c)==0x19&&byte(c)==0x19&&byte(c)==1,"actual nested instance context");
 auto world=b.resolve(state->source,c.i32());require(world&&b.qualified(*world)=="Engine.Actor.WorldInfo"&&b.is_kind(*world,"ObjectProperty"),"actual WorldInfo field");
 c.skip(2);auto manager=b.resolve(state->source,c.i32());require(manager&&b.qualified(*manager)=="Engine.WorldInfo.MyLocalEnvMapManager"&&b.is_kind(*manager,"ObjectProperty"),"actual environment manager field");
 return {*state,*sleep,*world,*manager,sec,resume};
}
}
