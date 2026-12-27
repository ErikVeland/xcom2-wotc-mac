#include "../src/wotc_static_mesh.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=5)return 1;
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
 auto meshes=load_actual_static_meshes(m,arena,payload);
 for(auto& [r,mesh]:meshes.meshes){
  std::cout<<"M "<<r<<' '<<mesh.bodySetup<<' '<<mesh.positionOffset<<' '<<mesh.positions.size()<<' '<<mesh.indices.size()<<' '<<mesh.sections.size()<<' '<<mesh.uvCount<<' '<<mesh.uvStride<<' '<<mesh.fullPrecision<<' '<<mesh.indexWidth<<' '<<mesh.colorBytes.size()<<' '<<mesh.opaqueTail.size()<<' '<<fingerprint(mesh.positionBytes)<<' '<<fingerprint(mesh.tangentUvBytes)<<' '<<fingerprint(mesh.colorBytes)<<' '<<fingerprint(mesh.indexBytes)<<' '<<fingerprint(mesh.opaqueTail)<<'\n';
  for(auto s:mesh.sections)std::cout<<"S "<<s.material<<' '<<s.first<<' '<<s.triangles<<' '<<s.minVertex<<' '<<s.maxVertex<<'\n';
 }
 for(auto [r,mesh]:meshes.componentResources)std::cout<<"L "<<r<<' '<<mesh<<'\n';
 for(auto [r,mesh]:meshes.externalResources)std::cout<<"X "<<r<<' '<<mesh<<'\n';
 require(!meshes.meshes.empty(),"actual StaticMesh roster");
 auto&mesh=meshes.meshes.begin()->second;bool rejected=false;
 try{auto b=payload(mesh.ref);b.at(mesh.positionOffset)=0;(void)decode_actual_static_mesh(m,mesh.ref,b);}
 catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"invalid static mesh position width accepted");std::cout<<"N invalid position width refused\n";
 rejected=false;
 try{
  auto b=payload(mesh.ref);auto p=b.size()-mesh.opaqueTail.size()-mesh.indexBytes.size();b.at(p)=b.at(p+1)=0xff;
  (void)decode_actual_static_mesh(m,mesh.ref,b);
 }catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"invalid static mesh vertex accepted");std::cout<<"N invalid triangle index refused\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
