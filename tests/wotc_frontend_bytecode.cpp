#include "../src/wotc_frontend_bytecode.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;++i)b.at(at+i)=uint8_t(n>>(8*i));}
template<typename F>void reject(F f){bool hit=false;try{f();}catch(const std::exception&){hit=true;}assert(hit);}
int main(){
 PackageMetadata m;for(const auto*n:{"None","Function","State","F","S","Begin"}){m.atoms.push_back(std::string(1,1)+n);m.nameTable.push_back(uint32_t(m.nameTable.size()));}
 Object fclass{};fclass.name={1,0};m.imports.push_back(fclass);
 Object sclass{};sclass.name={2,0};m.imports.push_back(sclass);
 Object f{};f.name={3,0};f.cls=-1;f.size=66;m.exports.push_back(f);
 Object s{};s.name={4,0};s.cls=-2;s.size=89;m.exports.push_back(s);
 std::vector<uint8_t> func(66);put(func,40,3);put(func,44,3);func[48]=0x04;func[49]=0x0b;func[50]=0x53;put(func,58,3);
 auto fe=read_startup_script(m,1,func);assert(fe.tokens==3&&fe.storedBytes==3&&fe.memoryBytes==3);
 std::vector<uint8_t> state(89);put(state,40,27);put(state,44,27);state[48]=0x08;state[49]=0x0c;
 put(state,50,5);put(state,58,0);put(state,70,65535);state[74]=0x53;state[79]=2;
 auto se=read_startup_script(m,2,state);assert(se.labels==1&&se.tokens==3&&se.storedBytes==27);
 auto bad=func;bad[49]=0x70;reject([&]{read_startup_script(m,1,bad);});
 bad=func;bad[50]=0x0b;reject([&]{read_startup_script(m,1,bad);});
 bad=func;put(bad,40,4);reject([&]{read_startup_script(m,1,bad);});
 bad=state;put(bad,58,1);reject([&]{read_startup_script(m,2,bad);});
 bad=state;put(bad,70,0);reject([&]{read_startup_script(m,2,bad);});
 bad=state;state[79]=3;reject([&]{read_startup_script(m,2,state);});
 std::cout<<"PASS exact stored/memory instruction bounds, state label target and 6 refusal fixtures\n";
}
