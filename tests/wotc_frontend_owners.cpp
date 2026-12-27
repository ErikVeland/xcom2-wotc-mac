#include "../src/wotc_frontend_owners.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
PackageMetadata fixture(bool importer){
 PackageMetadata m;for(const auto* n:{"Core","Package","Class","Art","Mesh","Engine","StaticMesh","Other"}){m.atoms.push_back(std::string(1,1)+n);m.nameTable.push_back(uint32_t(m.nameTable.size()));}
 auto imp=[&](uint32_t name,int32_t outer,uint32_t cp,uint32_t cn){Object o;o.name={name,0};o.outer=outer;o.classPackage={cp,0};o.className={cn,0};m.imports.push_back(o);};
 auto exp=[&](uint32_t name,int32_t outer,int32_t cls){Object o;o.name={name,0};o.outer=outer;o.cls=cls;m.exports.push_back(o);m.children[{outer,o.name}].push_back(int32_t(m.exports.size()));};
 if(importer){
  imp(3,0,0,1);imp(4,-1,5,6);imp(7,-1,5,6);imp(4,1,5,6);exp(7,0,0);
 }else{
  imp(0,0,0,1);imp(1,-1,0,2);imp(5,0,0,1);imp(6,-3,0,2);exp(3,0,-2);exp(4,1,-4);imp(4,1,5,6);
 }
 return m;
}
int main(){
 std::vector<PackageSource> sources;
 sources.push_back({{"test","request","a"},ExactName::ansi("Request"),fixture(true)});
 sources.push_back({{"test","physical1","b"},{},fixture(false)});
 sources.push_back({{"test","physical2","c"},{},fixture(false)});
 FrontendOwners o(std::move(sources));
 auto c=o.query(0,-2);assert(c.kind==ImportKind::candidates&&c.candidates.size()==2);
 for(auto x:c.candidates)assert(x.root==1&&x.reference==2&&x.match==ClassMatch::exact);
 assert(o.query(0,-1).kind==ImportKind::packageRoot);
 assert(o.query(0,-3).kind==ImportKind::noPath);
 assert(o.query(0,-4).kind==ImportKind::unsupportedOuter);
 assert(o.query(0,-4,true).kind==ImportKind::unsupportedOuter);
 assert(o.query(1,-5).kind==ImportKind::unsupportedOuter);
 auto mixed=o.query(1,-5,true);assert(mixed.kind==ImportKind::candidates&&mixed.candidates.size()==2);
 for(auto x:mixed.candidates)assert(x.root==1&&x.reference==2&&x.match==ClassMatch::exact);
 std::cout<<"PASS exact merged roots, competing physical owners, missing path and unsupported positive outer\n";
}
