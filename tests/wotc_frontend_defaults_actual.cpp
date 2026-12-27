#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_frontend_defaults.hpp"
#include <iostream>
#include <set>
#include <CommonCrypto/CommonDigest.h>
using namespace xcom_native;
std::string digest(std::span<const uint8_t> v){
 unsigned char d[CC_SHA256_DIGEST_LENGTH];CC_SHA256(v.data(),CC_LONG(v.size()),d);std::string s;
 for(auto b:d){s+="0123456789abcdef"[b>>4];s+="0123456789abcdef"[b&15];}return s;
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
 const std::set<std::string> selected={"XComStartupGameInfo","XComMainMenuGame","XComMainMenuGameInfoNativeBase","XComGameInfo","XComShell","UIShell","UIScreen","UIPanel"};
 size_t count=0,ntags=0;
 for(size_t j=0;j<m.exports.size();++j){
  int32_t r=int32_t(j+1);const auto& o=m.exports[j];if(o.cls||o.outer||!selected.contains(object_name(m,r)))continue;
  auto cls=reader.read(o.offset,o.size);auto def=class_default_ref(m,r,cls);
  auto& d=m.object(def);auto bytes=reader.read(d.offset,d.size);auto tags=read_frontend_defaults(m,def,bytes);
  std::cout<<"O "<<r<<' '<<def<<' '<<d.size<<' '<<tags.size()<<' '<<digest(bytes)<<'\n';
  for(const auto& t:tags)std::cout<<"T "<<ascii_name(m,t.name)<<' '<<t.name.instance<<' '<<ascii_name(m,t.type)<<' '<<t.arrayIndex<<' '<<t.valueOffset<<' '<<t.valueBytes<<'\n';
  ++count;ntags+=tags.size();
 }
 require(count==selected.size(),"missing default object");
 std::cout<<"P "<<count<<' '<<ntags<<'\n'<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
