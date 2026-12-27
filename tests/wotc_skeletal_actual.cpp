#include "../src/wotc_diffuse_resources.hpp"
#include "../src/wotc_skeletal_mesh.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=6)return 1;
 try{
 std::vector<std::unique_ptr<LogicalReader>> readers;std::vector<ScriptPackage> sources;
 auto decoder=[](size_t i){return [i](uint32_t flag,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<i<<' '<<flag<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();std::string status;std::getline(std::cin,status);
  if(status!="OK")throw std::runtime_error("decoder refusal");std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 };};
 const char*aliases[]={"Core","Engine","XComGame"};
 for(size_t i=0;i<3;++i){
  auto r=std::make_unique<LogicalReader>(argv[i+1],decoder(i),4u*1024*1024,PackageLayout::outerWrapper);
  auto h=r->metadata_header();auto m=read_wotc_header(h,r->map().logicalEnd);
  std::vector<std::pair<uint32_t,uint32_t>> extents;for(auto&o:m.exports)extents.push_back({o.offset,o.size});auto ptr=r.get();
  sources.push_back({aliases[i],std::move(m),[ptr,extents=std::move(extents)](int32_t r){auto [off,size]=extents.at(size_t(r-1));return ptr->read(off,size);}});readers.push_back(std::move(r));
 }
 ScriptBindings bindings(std::move(sources));
 LogicalReader map(argv[4],decoder(3),8u*1024*1024,PackageLayout::internalChunks);
 auto m=read_wotc_header(map.metadata_header(),map.map().logicalEnd);
 auto payload=[&](int32_t r){auto&o=m.object(r);return map.read(o.offset,o.size);};
 auto roots=world_map_roots(m,payload);
 auto arena=preload_world_components(m,roots,bindings,payload);
 std::set<int32_t> skeletal;
 for(auto&[r,v]:arena.records)for(auto&p:v.properties)if(ascii_name(m,p.name)=="SkeletalMesh"){
  require(p.refs.size()==1,"skeletal component ref count");auto id=p.refs[0];if(id<=0)continue;skeletal.insert(id);
 }
 for(auto r:skeletal){
  auto bytes=payload(r);auto g=decode_cooked_skin(m,r,bytes);
  std::cout<<"S "<<r<<" "<<g.bones.size()<<" "<<g.depth<<" "<<g.sections.size()<<" "<<g.chunks.size()<<" "<<g.vertices.size()<<" "<<g.indices.size()<<" "<<g.indexWidth<<" "<<g.uvCount<<" "<<g.fullPrecision<<" "<<g.stride<<" "<<g.boneOffset<<" "<<g.indexOffset<<" "<<g.vertexOffset<<" "<<fingerprint(g.vertexBytes)<<" "<<fingerprint(g.opaqueTail)<<"\n";
  for(auto&b:g.bones)std::cout<<"B "<<ascii_name(m,b.name)<<" "<<b.name.instance<<" "<<b.parent<<" "<<b.children<<"\n";
  for(auto&s:g.sections)std::cout<<"L "<<s.material<<" "<<s.chunk<<" "<<s.first<<" "<<s.triangles<<"\n";
  for(auto&k:g.chunks){std::cout<<"C "<<k.base<<" "<<k.rigid<<" "<<k.soft<<" "<<k.maxInfluences;for(auto b:k.boneMap)std::cout<<" "<<b;std::cout<<"\n";}
  uint64_t f=14695981039346656037ull;auto hash=[&](uint32_t n){for(int i=0;i<4;++i){f^=uint8_t(n>>(8*i));f*=1099511628211ull;}};
  for(auto&v:g.vertices)for(size_t i=0;i<4;++i){hash(v.boneIndices[i]);hash(v.weights[i]);}
  std::cout<<"W "<<f<<"\n";
  auto corrupt=bytes;corrupt.at(g.vertexOffset+12)=254;bool rejected=false;
  try{(void)decode_cooked_skin(m,r,corrupt);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"skin invalid weights accepted");
 }
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
