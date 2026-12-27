#include "../src/wotc_static_scene.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
#include "wotc_static_scene_metal.hpp"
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
 auto meshes=load_actual_static_meshes(m,arena,payload);
 std::cout.precision(9);
 auto scene=build_static_scene(m,bindings,arena,meshes,payload);
 for(auto &v:scene.instances){
  std::cout<<"I "<<v.actor<<' '<<v.component<<' '<<v.mesh;
  for(auto f:v.actorTransform.location)std::cout<<' '<<f;for(auto r:v.actorTransform.rotation)std::cout<<' '<<r;std::cout<<' '<<v.actorTransform.scale;
  for(auto f:v.actorTransform.scale3D)std::cout<<' '<<f;
  for(auto f:v.world)std::cout<<' '<<f;std::cout<<'\n';
 }
 std::cout<<"R "<<scene.instances.size()<<' '<<scene.skipped;for(auto f:scene.lower)std::cout<<' '<<f;for(auto f:scene.upper)std::cout<<' '<<f;std::cout<<'\n';
 render_static_diagnostic(scene,meshes,argv[5]);
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
