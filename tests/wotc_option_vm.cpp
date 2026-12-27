#include "../src/wotc_option_vm.hpp"
#include "../src/wotc_startup_baseline.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;++i)b.at(at+i)=uint8_t(n>>(8*i));}
template<class F>void reject(F f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}assert(failed);}
ScriptPackage fixture(bool badBranch=false){
 PackageMetadata m;for(const auto*n:{"Core","Package","Class","Function","BoolProperty","IntProperty","StrProperty","Example","Default__Example","Choose","Flag","ReturnValue","Mutate","Output","Fail","None"}){m.atoms.push_back(std::string(1,1)+n);m.nameTable.push_back(uint32_t(m.nameTable.size()));}
 auto imp=[&](uint32_t name,int32_t outer,uint32_t cp,uint32_t cn){Object o{};o.name={name,0};o.outer=outer;o.classPackage={cp,0};o.className={cn,0};m.imports.push_back(o);};
 auto payloads=std::make_shared<std::vector<std::vector<uint8_t>>>();
 auto exp=[&](uint32_t name,int32_t outer,int32_t cls,std::vector<uint8_t> bytes){
  Object o{};o.name={name,0};o.outer=outer;o.cls=cls;o.size=uint32_t(bytes.size());m.exports.push_back(o);m.children[{outer,o.name}].push_back(int32_t(m.exports.size()));payloads->push_back(std::move(bytes));
 };
 imp(0,0,0,1);imp(3,-1,0,2);imp(4,-1,0,2);imp(5,-1,0,2);imp(6,-1,0,2);
 std::vector<uint8_t> cls(58);put(cls,16,3);put(cls,54,2);exp(7,0,0,cls);
 std::vector<uint8_t> def(12);put(def,4,15);exp(8,0,1,def);
 // Synthetic function: if Flag then return 1 else return 0.
 std::vector<uint8_t> choose(76);put(choose,4,15);put(choose,12,6);put(choose,24,4);put(choose,40,17);put(choose,44,13);
 choose[48]=7;choose[49]=badBranch?13:14;choose[51]=0;put(choose,52,4);choose[56]=4;choose[57]=0x26;choose[58]=4;choose[59]=0x25;choose[60]=0x53;put(choose,68,9);
 exp(9,1,-2,choose);
 auto field=[](int32_t sibling,uint32_t flags){std::vector<uint8_t> b(48);put(b,4,15);put(b,12,sibling);put(b,16,1);put(b,20,flags);return b;};
 exp(10,3,-3,field(5,0x80));exp(11,3,-4,field(0,0x580));
 auto mutation=[&](bool fail,int32_t sibling,int32_t arg,int32_t friendly){
  // Synthetic transaction: out string receives "changed", then return or
  // a deliberately unimplemented native expression.
  uint32_t data=18+(fail?6:0),mem=data+4;
  std::vector<uint8_t> b(48+data+15);put(b,4,15);put(b,12,sibling);put(b,24,arg);put(b,40,mem);put(b,44,data);
  size_t p=48;b[p++]=0x0f;b[p++]=0x48;put(b,p,arg);p+=4;b[p++]=0x1f;
  for(char c:std::string("changed"))b[p++]=uint8_t(c);b[p++]=0;
  if(fail){b[p++]=122;b[p++]=0x1f;b[p++]=0;b[p++]=0x1f;b[p++]=0;b[p++]=0x16;}
  b[p++]=4;b[p++]=0x0b;b[p++]=0x53;assert(p==48+data);put(b,p+7,friendly);return b;
 };
 exp(12,1,-2,mutation(false,8,7,12));exp(13,6,-5,field(0,0x180));
 exp(14,1,-2,mutation(true,0,9,14));exp(13,8,-5,field(0,0x180));
 return {"Fixture",std::move(m),[payloads](int32_t r){return payloads->at(size_t(r-1));}};
}
int main(){
 ScriptBindings bindings({fixture()});OptionVm vm(bindings,{{0,3},{0,6},{0,8}},{});
 auto flag=std::make_shared<OptionCell>(OptionCell{OptionType::boolean,OptionValue(true)});
 OptionArgument arg[]={{flag,false}};
 auto one=vm.run({0,1},{0,3},arg);assert(one.complete&&std::get<int32_t>(*one.value)==1);
 flag->value=OptionValue(false);auto zero=vm.run({0,1},{0,3},arg);assert(zero.complete&&std::get<int32_t>(*zero.value)==0);
 auto out=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(std::string("before"))});
 OptionArgument output[]={{out,true}};auto changed=vm.run({0,1},{0,6},output);
 assert(changed.complete&&!changed.value&&std::get<std::string>(*out->value)=="changed");
 out->value=OptionValue(std::string("before"));auto rolled=vm.run({0,1},{0,8},output);
 assert(!rolled.complete&&rolled.blocker=="unqualified native index"&&std::get<std::string>(*out->value)=="before");
 ScriptBindings malformed({fixture(true)});OptionVm invalid(malformed,{{0,3}},{});
 auto bad=invalid.run({0,1},{0,3},arg);assert(!bad.complete&&bad.blocker=="option target not a statement boundary");
 auto& m=bindings.package(0).meta;auto bytes=bindings.payload({0,2});assert(read_cdo_envelopes(m,2,bytes).empty());
 put(bytes,8,1);reject([&]{read_cdo_envelopes(m,2,bytes);});
 auto a=startup_ini_evidence("base","[Engine.GameInfo]\nMaxPlayers=16\n");
 auto b=startup_ini_evidence("installed","[Configuration]\nBasedOn=..\\Engine\\Config\\BaseGame.ini\n[Engine.GameInfo]\nDefaultGame=XComGame.XComStartupGameInfo\n");
 auto c=startup_ini_evidence("generated","[Engine.GameInfo]\nDefaultGame=XComGame.XComStartupGameInfo\nMaxPlayers=16\n");
 DeclaredBaseline baseline;baseline.fields.push_back({{0,3},"MaxPlayers","IntProperty",0x44000,DeclaredScalar(int32_t(16)),std::nullopt,0});
 assert(confirm_baseline_config(baseline,a,b,c));
 auto mismatched=startup_ini_evidence("mismatch","[Engine.GameInfo]\nDefaultGame=XComGame.XComStartupGameInfo\nMaxPlayers=24\n");
 reject([&]{confirm_baseline_config(baseline,a,b,mismatched);});
 reject([&]{startup_ini_evidence("duplicate","[Engine.GameInfo]\nMaxPlayers=16\nMaxPlayers=17\n");});
 std::cout<<"PASS real typed branch/return, transactional out mutation/rollback, nested jump refusal, CDO terminal and config mismatch/duplicate refusals\n";
}
