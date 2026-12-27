#include "../src/wotc_world_graph.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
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
 auto roots=world_map_roots(m,payload);auto links=world_actor_links(m,roots,bindings,payload);
 auto defaults=builder_default_links(bindings);std::cout<<"B "<<defaults.brush<<' '<<defaults.brushCDO<<' '<<defaults.brushComponentClass<<' '<<defaults.brushComponentCDO<<' '<<defaults.component<<' '<<defaults.broadcast<<' '<<defaults.broadcastCDO<<'\n';
 for(auto& a:links){
  std::cout<<"A "<<a.actor<<' '<<bindings.qualified(a.cls)<<' '<<a.defaultObject.object<<' '<<a.depth<<' '<<a.archetype<<' '<<a.archetypeDepth<<' '<<a.tags<<' '<<a.components<<' '<<a.owned<<' '<<a.other<<' '<<a.negative<<' '<<a.zero<<' '<<a.location<<' '<<a.rotation<<'\n';
  for(auto [r,c]:a.objectLinks)std::cout<<"O "<<r<<' '<<c<<'\n';
 }
 auto earliest=*std::min_element(links.begin(),links.end(),[&](auto&a,auto&b){return m.object(a.actor).offset<m.object(b.actor).offset;});
 bool rejected=false;
 try{(void)world_actor_links(m,roots,bindings,[&](int32_t r){auto b=payload(r);if(r==earliest.actor)for(int i=0;i<4;++i)b.at(i)=0;return b;});}
 catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"invalid actor state-prefix class accepted");
 std::cout<<"N invalid transient actor class refused\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
