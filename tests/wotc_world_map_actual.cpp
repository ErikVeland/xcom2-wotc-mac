#include "../src/wotc_world_map.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
#include <CommonCrypto/CommonDigest.h>
using namespace xcom_native;
static std::string sha(std::span<const uint8_t>b){unsigned char h[32];CC_SHA256(b.data(),CC_LONG(b.size()),h);std::string s;for(auto x:h){static const char* d="0123456789abcdef";s+=d[x>>4];s+=d[x&15];}return s;}
int main(int argc,char** argv){
 if(argc!=2)return 1;
 try{
 LogicalReader reader(argv[1],[](uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<flags<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();
  std::string status;std::getline(std::cin,status);if(status!="OK")throw std::runtime_error("decoder refused");
  std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 },8u*1024*1024,PackageLayout::internalChunks);
 auto h=reader.metadata_header();auto m=read_wotc_header(h,reader.map().logicalEnd);
 auto result=world_map_roots(m,[&](int32_t r){auto& o=m.object(r);return reader.read(o.offset,o.size);});
 std::cout<<"H "<<sha(h)<<'\n';
 for(auto r:{result.world,result.level,result.worldInfo}){auto& o=m.object(r);auto b=reader.read(o.offset,o.size);std::cout<<"E "<<r<<' '<<o.outer<<' '<<o.offset<<' '<<o.size<<' '<<sha(b)<<'\n';}
 std::cout<<"R "<<result.world<<' '<<result.level<<' '<<result.worldInfo<<' '<<result.actorRefs.size()<<' '<<result.nulls<<'\n';
 std::cout<<"W "<<result.visGroup<<' '<<result.postProcess<<' '<<result.physicsBytes<<'\n';
 for(auto r:result.actorRefs)std::cout<<"A "<<r<<'\n';
 // Failure probes modify transient copies only, never the original package.
 for(auto [object,offset]:std::vector<std::pair<int32_t,size_t>>{{result.world,12},{result.level,20},{result.worldInfo,26}}){
  bool rejected=false;
  try{(void)world_map_roots(m,[&](int32_t r){auto& o=m.object(r);auto b=reader.read(o.offset,o.size);if(r==object){require(offset<b.size(),"fixture offset");for(size_t j=0;j<4;++j)b.at(offset+j)=0xff;}return b;});}
  catch(const std::invalid_argument&){rejected=true;}
  require(rejected,"invalid world graph admitted");
 }
 std::cout<<"N 3 rejected transient invalid world graphs\n";

 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
