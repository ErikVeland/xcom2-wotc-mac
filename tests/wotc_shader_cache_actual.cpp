#include "../src/wotc_shader_cache.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){if(argc!=2)return 1;try{
 LogicalReader source(argv[1],[](uint32_t flag,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<flag<<" "<<b.logical<<" "<<b.physical<<" "<<b.raw<<" "<<b.packed<<"\n";std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();std::string status;std::getline(std::cin,status);require(status=="OK","shader block decoder refused");std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 },4u*1024*1024,PackageLayout::internalChunks);
 auto m=read_wotc_header(source.metadata_header(),source.map().logicalEnd);require(m.exports.size()==1,"shader cache export count");
 auto cache=read_actual_shader_cache(m,1,[&](uint64_t at,size_t len){return source.read(at,len);},128);
 std::cout<<"H "<<cache.total<<"\n";
 for(auto&s:cache.records){auto&p=s.program;
  std::cout<<"S "<<s.offset<<" "<<s.end<<" "<<s.type<<" "<<fingerprint(s.guid)<<" "<<fingerprint(s.sourceHash)<<" "<<s.parameterWords<<" "<<s.platform<<" "<<s.frequency<<" "<<s.bytecode.size()<<" "<<fingerprint(s.bytecode)<<" "<<p.version<<" "<<p.instructions<<" "<<p.bindings.size()<<" "<<p.signatures.size()<<"\n";
  for(auto&b:p.bindings)std::cout<<"R "<<b.name<<" "<<b.type<<" "<<b.returnType<<" "<<b.dimension<<" "<<b.samples<<" "<<b.slot<<" "<<b.count<<" "<<b.flags<<"\n";
  for(auto&q:p.signatures)std::cout<<"I "<<q.kind<<" "<<q.semantic<<" "<<q.index<<" "<<q.system<<" "<<q.type<<" "<<q.reg<<" "<<q.mask<<"\n";
 }
 auto bad=cache.records.front().bytecode;bad[24]^=1;bool rejected=false;try{(void)decode_dxbc(bad);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"DXBC corrupt extent accepted");
 auto index=index_actual_shader_directory(m,1,[&](uint64_t at,size_t len){return source.read(at,len);});
 std::cout<<"X "<<index.headers.size()<<" "<<index.pixels<<" "<<index.vertices<<" "<<index.types.size()<<" "<<index.tableOffset<<" "<<index.maps.size()<<" "<<index.references<<" "<<index.factoryTypes.size()<<" "<<index.headerFingerprint<<" "<<index.mapFingerprint<<"\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 2;}
}
