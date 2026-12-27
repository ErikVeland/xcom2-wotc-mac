#include "../src/wotc_frontend_field.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;++i)b.at(at+i)=uint8_t(n>>(8*i));}
template<class F>void reject(F action){bool bad=false;try{action();}catch(const std::exception&){bad=true;}assert(bad);}
int main(){
 PackageMetadata m;
 for(const auto* n:{"None","ClassA","FunctionA","Function","IntProperty","Argument"}){m.atoms.push_back(std::string(1,1)+n);m.nameTable.push_back(uint32_t(m.nameTable.size()));}
 Object fclass;fclass.name={3,0};m.imports.push_back(fclass);
 Object pclass;pclass.name={4,0};m.imports.push_back(pclass);
 Object a;a.name={1,0};a.size=54;m.exports.push_back(a);
 Object f;f.name={2,0};f.cls=-1;f.outer=1;f.size=66;m.exports.push_back(f);
 Object p;p.name={5,0};p.cls=-2;p.outer=2;p.size=48;m.exports.push_back(p);
 std::vector<uint8_t> cb(54);put(cb,16,2);
 auto c=read_frontend_field(m,1,cb);assert(c.children==2&&c.scriptOffset==40&&c.tailSize==14);
 std::vector<uint8_t> fb(66);put(fb,24,3);put(fb,40,3);put(fb,44,3);put(fb,58,2);
 auto parsed=read_frontend_field(m,2,fb);assert(parsed.children==3&&parsed.scriptData==3&&parsed.tailSize==15);
 std::vector<uint8_t> pb(48);auto prop=read_frontend_field(m,3,pb);assert(prop.tailOffset==16&&prop.tailSize==32);
 auto bad=cb;put(bad,8,2);reject([&]{read_frontend_field(m,1,bad);});
 bad=cb;put(bad,16,3);reject([&]{read_frontend_field(m,1,bad);});
 bad=cb;put(bad,50,999999);reject([&]{read_frontend_field(m,1,bad);});
 bad=fb;put(bad,44,4);reject([&]{read_frontend_field(m,2,bad);});
 bad=fb;put(bad,58,9999);reject([&]{read_frontend_field(m,2,bad);});
 bad=fb;bad.pop_back();reject([&]{read_frontend_field(m,2,bad);});
 bad=fb;put(bad,20,1);reject([&]{read_frontend_field(m,2,bad);});
 bad=pb;put(bad,4,2);reject([&]{read_frontend_field(m,3,bad);});
 bad=pb;put(bad,12,2);reject([&]{read_frontend_field(m,3,bad);});
 std::cout<<"PASS class/field/state/function bounds and reference validation; 9 failure fixtures\n";
}
