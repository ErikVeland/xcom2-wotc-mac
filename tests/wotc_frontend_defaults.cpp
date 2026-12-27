#include "../src/wotc_frontend_defaults.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;++i)b.at(at+i)=uint8_t(n>>(8*i));}
template<class F>void reject(F action){bool bad=false;try{action();}catch(const std::exception&){bad=true;}assert(bad);}
int main(){
 PackageMetadata m;for(const auto*n:{"None","ClassA","Default__ClassA","Test","BoolProperty","IntProperty","ObjectProperty","StrProperty","ArrayProperty"}){m.atoms.push_back(std::string(1,1)+n);m.nameTable.push_back(uint32_t(m.nameTable.size()));}
 Object cls{};cls.name={1,0};cls.size=58;m.exports.push_back(cls);
 Object d{};d.name={2,0};d.cls=1;d.size=65;m.exports.push_back(d);
 std::vector<uint8_t> c(58);put(c,54,2);assert(class_default_ref(m,1,c)==2);
 std::vector<uint8_t> b(65);
 // net index=4, Test bool tag header=24, inline byte=1; next Int tag=28, terminal=8.
 put(b,4,3);put(b,12,4);b[28]=1;
 put(b,29,3);put(b,37,5);put(b,45,4);put(b,49,1);put(b,53,42);
 auto tags=read_frontend_defaults(m,2,b);assert(tags.size()==2&&tags[0].boolean&&tags[1].arrayIndex==1&&tags[1].valueBytes==4);
 auto bad=c;put(bad,54,1);reject([&]{class_default_ref(m,1,bad);});
 bad=b;bad[28]=2;reject([&]{read_frontend_defaults(m,2,bad);});
 bad=b;put(bad,20,1);reject([&]{read_frontend_defaults(m,2,bad);});
 bad=b;put(bad,37,8);reject([&]{read_frontend_defaults(m,2,bad);});
 bad=b;put(bad,37,6);put(bad,53,999);reject([&]{read_frontend_defaults(m,2,bad);});
 bad=b;put(bad,45,5);reject([&]{read_frontend_defaults(m,2,bad);});
 bad=b;put(bad,61,1);reject([&]{read_frontend_defaults(m,2,bad);});
 std::cout<<"PASS exact default identity, tagged scalar envelopes and 7 refusal fixtures\n";
}
