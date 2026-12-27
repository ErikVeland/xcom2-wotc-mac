#include "../src/wotc_shell_spawn.hpp"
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
 auto p=shell_gri_plan(bindings,roots);
 for(auto [src,n]:{std::pair{1,"BroadcastHandler"},std::pair{1,"X2LocalEnvMapManager"},std::pair{2,"XComShellController"},std::pair{2,"XComShellGRI"},std::pair{1,"Mutator"},std::pair{1,"Info"}}){
 auto cl=bindings.root_class(src,n);require(cl.has_value(),"actual spawn candidate");auto g=original_spawn_class_gate(bindings,*cl);std::cout<<"F "<<bindings.qualified(g.cls)<<' '<<g.serializedFlags<<' '<<g.actor<<' '<<g.passes<<'\n';
 }
 for(std::string options:{"","?Difficulty=2","?Mutator=Engine.Mutator","?Mutator=Foo.Bar,Baz.Qux"}){
 auto g=execute_mutator_option_gate(bindings,p.classes.shell,options);std::cout<<"M "<<g.empty<<' '<<g.skipMemory<<' '<<g.requested<<'\n';}
 auto candidate=execute_gri_game_class_candidate(p);std::cout<<"G "<<p.world<<' '<<p.level<<' '<<p.worldInfo<<' '<<bindings.qualified(p.pre)<<' '<<bindings.qualified(p.superPre)<<' '<<bindings.qualified(p.gri.cls)<<' '<<bindings.qualified(p.worldField)<<' '<<bindings.qualified(p.gameClassField)<<' '<<bindings.qualified(candidate.gameClass)<<' '<<bindings.qualified(p.received)<<' '<<bindings.qualified(p.controllerSpawn)<<'\n';
 std::cout<<"R source-bound GRI candidate only: native SpawnActor remaining checks/lifecycle, original ReceivedGameClass not dispatched\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
