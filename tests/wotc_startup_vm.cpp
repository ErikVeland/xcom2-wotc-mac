#include "../src/wotc_startup_vm.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;++i)b.at(at+i)=uint8_t(n>>(8*i));}
ScriptPackage fixture(bool unsupported){
 PackageMetadata m;for(const auto*n:{"Core","Package","Class","Function","State","StrProperty","Base","Derived","Default__Base","Default__Derived","Init","Options","Error","Wait","Finish","Begin","None"}){m.atoms.push_back(std::string(1,1)+n);m.nameTable.push_back(uint32_t(m.nameTable.size()));}
 auto imp=[&](uint32_t name,int32_t outer,uint32_t cp,uint32_t cn){Object o{};o.name={name,0};o.outer=outer;o.classPackage={cp,0};o.className={cn,0};m.imports.push_back(o);};
 auto payloads=std::make_shared<std::vector<std::vector<uint8_t>>>();
 auto exp=[&](uint32_t name,int32_t outer,int32_t cls,int32_t sup,std::vector<uint8_t> bytes){
  Object o{};o.name={name,0};o.outer=outer;o.cls=cls;o.super=sup;o.size=uint32_t(bytes.size());m.exports.push_back(o);m.children[{outer,o.name}].push_back(int32_t(m.exports.size()));payloads->push_back(std::move(bytes));
 };
 imp(0,0,0,1);imp(3,-1,0,2);imp(4,-1,0,2);imp(5,-1,0,2);
 std::vector<uint8_t> base(58);put(base,16,5);put(base,54,3);exp(6,0,0,0,base);
 auto derived=base;put(derived,8,1);put(derived,16,8);put(derived,54,4);exp(7,0,0,1,derived);
 std::vector<uint8_t> def(12);put(def,4,16);exp(8,0,1,0,def);exp(9,0,2,0,def);
 auto ret=[&](int32_t sibling,int32_t child,int32_t friendly){std::vector<uint8_t> b(66);put(b,4,16);put(b,12,sibling);put(b,24,child);put(b,40,3);put(b,44,3);b[48]=0x04;b[49]=0x0b;b[50]=0x53;put(b,58,friendly);return b;};
 std::vector<uint8_t> b(77);put(b,4,16);put(b,24,6);put(b,40,22);put(b,44,14);
 b[48]=0x0f;b[49]=0;put(b,50,7);b[54]=0;put(b,55,6);b[59]=unsupported?0x70:0x04;b[60]=0x0b;b[61]=0x53;put(b,69,10);exp(10,1,-2,0,b);
 auto param=[&](int32_t sibling,bool out){std::vector<uint8_t> p(48);put(p,4,16);put(p,12,sibling);put(p,16,1);put(p,20,out?0x180:0x80);return p;};
 exp(11,5,-4,0,param(7,false));exp(12,5,-4,0,param(0,true));
 std::vector<uint8_t> forward(82);put(forward,4,16);put(forward,12,11);put(forward,16,5);put(forward,24,9);put(forward,40,31);put(forward,44,19);
 forward[48]=0x1c;put(forward,49,5);forward[53]=0;put(forward,54,9);forward[58]=0x48;put(forward,59,10);forward[63]=0x16;forward[64]=4;forward[65]=0x0b;forward[66]=0x53;put(forward,74,10);
 exp(10,2,-2,5,forward);exp(11,8,-4,0,param(10,false));exp(12,8,-4,0,param(0,true));
 std::vector<uint8_t> state(99);put(state,4,16);put(state,24,12);put(state,40,37);put(state,44,37);state[48]=0x1b;put(state,49,14);state[57]=0x16;state[58]=0x08;state[59]=0x0c;put(state,60,15);put(state,68,0);put(state,72,16);put(state,80,65535);state[84]=0x53;state[89]=12;
 exp(13,2,-3,0,state);exp(14,11,-2,0,ret(0,0,14));
 return {"Fixture",std::move(m),[payloads](int32_t r){return payloads->at(size_t(r-1));}};
}
int main(){
 auto options=std::make_shared<std::string>("fixture"),err=std::make_shared<std::string>("sentinel");StartupArg args[]={{options,false},{err,true}};
 ScriptBindings b({fixture(false)});StartupVm vm(b);
 auto result=vm.run({0,2},std::nullopt,{0,8},args);assert(result.complete&&!result.stateStopped&&*err=="fixture");
 assert(result.trace.size()==6&&result.trace[1]=="final Fixture.Base.Init"&&result.trace[3]=="assign local Fixture.Base.Init.Error");
 auto wait=vm.run({0,2},ScriptRef{0,11},{0,11},{});assert(wait.complete&&wait.stateStopped);
 assert(wait.trace[1]=="virtual Fixture.Derived.Wait.Finish");
 *err="sentinel";ScriptBindings broken({fixture(true)});StartupVm trial(broken);auto block=trial.run({0,2},std::nullopt,{0,8},args);
 assert(!block.complete&&*err=="sentinel"&&block.blocker.find("unsupported opcode")!=std::string::npos);
 auto wrong=vm.run({0,1},std::nullopt,{0,8},args);assert(!wrong.complete);
 StartupArg bad[]={{options,false},{err,false}};auto direction=vm.run({0,2},std::nullopt,{0,8},bad);assert(!direction.complete);
 std::cout<<"PASS exact final/virtual dispatch, actual execution to void return and state stop on original fixture, rollback and owner/direction refusals\n";
}
