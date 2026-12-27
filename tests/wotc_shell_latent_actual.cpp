#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_shell_latent.hpp"
#include <iostream>
using namespace xcom_native;
int main(int argc,char** argv){
 if(argc!=4)return 1;
 try{
 std::vector<std::unique_ptr<LogicalReader>> readers;std::vector<ScriptPackage> sources;
 const char* aliases[]={"Core","Engine","XComGame"};
 for(size_t i=0;i<3;++i){
  auto reader=std::make_unique<LogicalReader>(argv[i+1],[i](uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
   std::cout<<"D "<<i<<' '<<flags<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
   std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();
   std::string status;std::getline(std::cin,status);if(status!="OK")throw std::runtime_error("reference refusal");
   std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
  },4u*1024*1024,PackageLayout::outerWrapper);
  auto h=reader->metadata_header();auto m=read_wotc_header(h,reader->map().logicalEnd);auto ptr=reader.get();
  // Capture the qualified export offsets/sizes; lifetime is tied to readers.
  std::vector<std::pair<uint32_t,uint32_t>> extents;for(auto&o:m.exports)extents.push_back({o.offset,o.size});
  sources.push_back({aliases[i],std::move(m),[ptr,extents=std::move(extents)](int32_t r){auto [offset,size]=extents.at(size_t(r-1));return ptr->read(offset,size);}});
  readers.push_back(std::move(reader));
 }
 ScriptBindings bindings(std::move(sources));
 auto begin=shell_begin(bindings);std::cout.precision(10);
 std::cout<<"B "<<bindings.qualified(begin.state)<<' '<<bindings.qualified(begin.sleep)<<' '<<begin.seconds<<' '<<begin.resume<<' '<<bindings.qualified(begin.worldInfo)<<' '<<bindings.qualified(begin.manager)<<'\n';
 for(float delta:{0.00025f,0.001f,1.f/60.f}){
  ShellLatentFrame frame;frame.sleep(begin.seconds,begin.resume);unsigned ticks=0;
  while(frame.pending){require(++ticks<=16,"latent tick bound");auto done=frame.poll(delta);std::cout<<"L "<<delta<<' '<<ticks<<' '<<frame.remaining<<' '<<frame.pending<<' '<<frame.pc<<' '<<done<<'\n';}
 }
 std::cout<<"R actual state continuation requires live WorldInfo and MyLocalEnvMapManager; no live instance or event dispatched\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
