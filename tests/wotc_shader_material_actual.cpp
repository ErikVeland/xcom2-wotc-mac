#include "../src/wotc_shader_material_binding.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fp(std::span<const uint8_t>b){uint64_t h=14695981039346656037ull;shader_fingerprint(h,b);return h;}
int main(int argc,char**argv){if(argc!=4)return 1;try{
 auto decoder=[](size_t i){return [i](uint32_t flag,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<i<<" "<<flag<<" "<<b.logical<<" "<<b.physical<<" "<<b.raw<<" "<<b.packed<<"\n";std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();std::string s;std::getline(std::cin,s);require(s=="OK","material block decoder refused");std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 };};
 LogicalReader cache(argv[1],decoder(0),4u*1024*1024);auto cm=read_wotc_header(cache.metadata_header(),cache.map().logicalEnd);
 auto read=[&](uint64_t a,size_t n){return cache.read(a,n);};auto index=index_actual_shader_directory(cm,1,read);ShaderKeyMatcher match(cm,index);
 for(size_t i=1;i<=2;++i){
  LogicalReader source(argv[i+1],decoder(i),4u*1024*1024);auto m=read_wotc_header(source.metadata_header(),source.map().logicalEnd);size_t selected=0;
  for(size_t j=0;j<m.exports.size();++j){auto&obj=m.exports[j];if(obj.cls>=0)continue;auto kind=ascii_name(m,m.object(obj.cls).name);if(kind!="Material"&&kind!="MaterialInstanceConstant")continue;
   auto ref=int32_t(j+1);auto bytes=source.read(obj.offset,obj.size);auto v=bind_actual_material_variant(m,ref,bytes,match);
   std::cout<<"M "<<i<<" "<<ref<<" "<<v.isMaster<<" "<<v.hasStaticResource<<" "<<v.parent<<" "<<v.candidates<<" "<<(v.compiled?v.compiled->offset:0)<<"\n";
   auto name=ascii_name(m,obj.name);
   if(name!="AdventFloorDetailsA"&&name!="AdvAssaultRifle_MATINST")continue;
   require(v.compiled,"selected exact compiled material variant absent");auto factory=name=="AdventFloorDetailsA"?"FLocalVertexFactory":"FGPUSkinVertexFactory";bool found=false;
   for(auto&f:v.compiled->factories)if(ascii_name(cm,f.factory)==factory){
    require(!found&&f.shaders.size()>0,"material factory duplicate/empty");found=true;
    for(auto&r:f.shaders){auto&h=index.headers.at(r.shader);auto b=read(h.bytecode,h.size);auto p=original_shader_program(h,read);
     std::cout<<"S "<<i<<" "<<ref<<" "<<factory<<" "<<ascii_name(cm,r.type)<<" "<<fp(r.shader)<<" "<<h.bytecode<<" "<<h.size<<" "<<fp(b)<<" "<<p.version<<" "<<p.instructions<<" "<<p.bindings.size()<<" "<<p.signatures.size()<<"\n";}
   }
   require(found,"material exact factory absent");++selected;
  }
  require(selected==2,"material selected sentinel count");
 }
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 2;}
}
