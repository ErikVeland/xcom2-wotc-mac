#include "../src/wotc_logical_reader.hpp"
#include <iostream>
#include <CommonCrypto/CommonDigest.h>
using namespace xcom_native;
std::string hex(const std::vector<uint8_t>& v){
 unsigned char digest[CC_SHA256_DIGEST_LENGTH];
 CC_SHA256(v.data(),CC_LONG(v.size()),digest);
 std::string s;for(auto b:digest){s+="0123456789abcdef"[b>>4];s+="0123456789abcdef"[b&15];}return s;
}
int main(int argc,char** argv){
 if(argc!=2)return 1;
 try{
 LogicalReader r(argv[1],[](uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<flags<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();
  std::string status;std::getline(std::cin,status);if(status!="OK")throw std::runtime_error("unqualified codec");
  std::cin.read(reinterpret_cast<char*>(out.data()),out.size());
  return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 });
 for(const auto& b:r.map().blocks){
  auto v=r.read(b.logical,b.raw); auto digest=hex(v);
  if(r.read(b.logical,b.raw)!=v)throw std::runtime_error("cache mismatch");
  std::cout<<"H "<<digest<<'\n'<<std::flush;
 }
 auto s=r.stats();std::cout<<"P "<<s.hits<<' '<<s.decodes<<' '<<s.peakResidentBytes<<'\n';
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
