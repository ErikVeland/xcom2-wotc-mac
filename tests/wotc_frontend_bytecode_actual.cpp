#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_frontend_bytecode.hpp"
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
 size_t count=0;
 for(size_t j=0;j<m.exports.size();++j){
  int32_t r=int32_t(j+1);const auto& o=m.exports[j];if(o.outer<=0)continue;
  auto parent=object_name(m,o.outer);if(parent!="XComStartupGameInfo"&&parent!="XComMainMenuGame")continue;
  auto n=object_name(m,r);if(n!="InitGame"&&n!="PendingMatch")continue;
  auto bytes=reader.read(o.offset,o.size);auto field=read_frontend_field(m,r,bytes);auto s=read_startup_script(m,r,bytes);
  std::cout<<"B "<<r<<' '<<parent<<' '<<n<<' '<<s.storedBytes<<' '<<s.memoryBytes<<' '<<s.tokens<<' '<<s.objectRefs<<' '<<s.nameRefs<<' '<<s.labels<<' '<<s.nativeCalls<<' '<<digest(std::span<const uint8_t>(bytes).subspan(field.scriptOffset,field.scriptData))<<'\n';
  ++count;
 }
 require(count==4,"missing startup methods");std::cout<<"P "<<count<<'\n'<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
