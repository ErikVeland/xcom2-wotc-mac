#include "../src/wotc_diffuse_resources.hpp"
#include "../src/wotc_authored_camera.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
#include "wotc_diffuse_metal.hpp"
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=7)return 1;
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
 auto diffuse=load_actual_diffuse(m,bindings,scene,arena,meshes,payload,argv[5],[](const std::string& cache,uint64_t offset,std::span<const uint8_t> packed,size_t raw){
  std::cout<<"T "<<cache<<' '<<offset<<' '<<packed.size()<<' '<<raw<<'\n';
  std::cout.write(reinterpret_cast<const char*>(packed.data()),packed.size()).flush();
  std::string status;std::getline(std::cin,status);require(status=="OK","texture decoder refusal");
  std::vector<uint8_t> data(raw);std::cin.read(reinterpret_cast<char*>(data.data()),data.size());require(size_t(std::cin.gcount())==raw,"texture decoder exact output");return data;
 });
 auto camera=authored_intro_camera(m,roots,bindings,payload);
 if(camera){auto&a=*camera;std::cout<<"A "<<a.timeline<<' '<<a.action<<' '<<a.director<<' '<<a.group<<' '<<a.moveTrack<<' '<<a.fovTrack<<' '<<a.actor<<' '<<a.time<<' '<<a.cutTime<<' '<<a.fov<<' '<<a.aspect;for(auto f:a.position)std::cout<<' '<<f;for(auto f:a.euler)std::cout<<' '<<f;for(auto v:a.rotation)std::cout<<' '<<v;std::cout<<'\n';}
 for(auto kv:diffuse.bindings)std::cout<<"L "<<kv.component<<' '<<kv.section<<' '<<kv.material<<' '<<kv.declaringMaterial<<' '<<kv.texture<<' '<<kv.parent<<'\n';
 for(auto&[r,t]:diffuse.textures)std::cout<<"Q "<<r<<' '<<t.format<<' '<<t.cache<<' '<<t.index<<' '<<t.flags<<' '<<t.width<<' '<<t.height<<' '<<t.raw<<' '<<t.packed<<' '<<t.offset<<' '<<t.srgb<<' '<<fingerprint(t.data)<<'\n';
 render_diffuse_diagnostic(scene,meshes,diffuse,argv[6]);
 if(camera){std::string path=argv[6];auto at=path.rfind("-diffuse-diagnostic.png");require(at!=std::string::npos,"authored key output path");path.replace(at,path.size()-at,"-authored-key-diagnostic.png");render_diffuse_diagnostic(scene,meshes,diffuse,path.c_str(),&*camera);}
 bool rejected=false;auto r=diffuse.textures.begin()->first;
 try{auto bytes=payload(r);Cursor c{bytes,4};(void)resource_tags(m,c);c.skip(20);bytes.at(c.p)=0x7f;(void)selected_diffuse_mip(m,r,bytes);}
 catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"unqualified texture bulk accepted");std::cout<<"N unqualified texture bulk refused\n";
 rejected=false;try{(void)texture_cache_file("../bad");}catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"unqualified cache identity accepted");std::cout<<"N unqualified cache identity refused\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
