#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_frontend_field.hpp"
#include <iostream>
#include <set>
#include <map>
#include <CommonCrypto/CommonDigest.h>
using namespace xcom_native;
std::string digest(std::span<const uint8_t> v){
 unsigned char d[CC_SHA256_DIGEST_LENGTH];CC_SHA256(v.data(),CC_LONG(v.size()),d);
 std::string s;for(auto b:d){s+="0123456789abcdef"[b>>4];s+="0123456789abcdef"[b&15];}return s;
}
int main(int argc,char** argv){
 if(argc!=2)return 1;
 try{
 LogicalReader reader(argv[1],[](uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<flags<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();
  std::string status;std::getline(std::cin,status);if(status!="OK")throw std::runtime_error("reference refusal");
  std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 },8u*1024*1024,PackageLayout::outerWrapper);
 auto head=reader.metadata_header();auto m=read_wotc_header(head,reader.map().logicalEnd);
 auto named=[&](int32_t r){return object_name(m,r);};
 std::map<int32_t,std::vector<int32_t>> children;
 for(size_t k=0;k<m.exports.size();++k)children[m.exports[k].outer].push_back(int32_t(k+1));
 const std::set<std::string> selected={"XComStartupGameInfo","XComMainMenuGame","XComMainMenuGameInfoNativeBase","XComGameInfo","XComShell","UIShell","UIScreen","UIPanel"};
 std::map<int32_t,SerializedField> fields;
 auto read_one=[&](int32_t r){
  const auto& o=m.object(r);auto payload=reader.read(o.offset,o.size);auto f=read_frontend_field(m,r,payload);
  std::cout<<"F "<<r<<' '<<named(r)<<' '<<named(o.cls)<<' '<<o.size<<' '<<f.next<<' '<<f.super<<' '<<f.children<<' '<<f.scriptOffset<<' '<<f.scriptMemory<<' '<<f.scriptData<<' '<<f.tailOffset<<' '<<f.tailSize<<' '<<f.stateMapCount<<' '<<f.nativeToken<<' '<<f.funcFlags<<' '<<digest(payload)<<'\n';
  fields.emplace(r,f);return f;
 };
 uint32_t nc=0,nf=0;
 auto walk=[&](auto&& self,int32_t owner,int32_t first,size_t depth)->void{
  require(depth<=16,"field nesting cap");std::set<int32_t> visited;
  for(auto child=first;child;){
   require(visited.insert(child).second,"field chain loop");require(visited.size()<=children[owner].size(),"field chain bound");
   auto f=read_one(child);++nf;
   auto kind=named(m.object(child).cls);
   if(kind=="Function"||kind=="State")self(self,child,f.children,depth+1);
   child=f.next;
  }
  std::set<int32_t> expected(children[owner].begin(),children[owner].end());
  require(expected==visited,"unqualified class field chain");
  std::cout<<"C "<<owner<<' '<<visited.size()<<'\n';
 };
 for(int32_t r:children[0]){
  if(m.object(r).cls||!selected.contains(named(r)))continue;
  ++nc;auto c=read_one(r);walk(walk,r,c.children,0);
 }
 require(nc==selected.size(),"missing class");
 std::cout<<"P "<<nc<<' '<<nf<<'\n'<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
