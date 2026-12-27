#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_startup_vm.hpp"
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
 for(auto name:{"XComStartupGameInfo","XComMainMenuGame"}){
  auto cls=bindings.root_class(2,name);require(cls.has_value(),"actual class qualification");
  auto entry=bindings.child(*cls,ExactName::ansi("InitGame"),"Function"),state=bindings.child(*cls,ExactName::ansi("PendingMatch"),"State");
  require(entry&&state,"actual class member qualification");
  auto ancestor=bindings.super(*cls);require(ancestor.has_value(),"actual superclass");
  std::cout<<"H "<<bindings.qualified(*cls)<<" -> "<<bindings.qualified(*ancestor)<<'\n';
  auto supfn=bindings.super(*entry);require(supfn.has_value(),"actual InitGame super");
  auto supsup=bindings.super(*supfn);require(supsup.has_value(),"actual Engine InitGame super");
  auto supstate=bindings.super(*state);require(supstate.has_value(),"actual Engine PendingMatch super");
  std::cout<<"S "<<bindings.qualified(*entry)<<" -> "<<bindings.qualified(*supfn)<<" -> "<<bindings.qualified(*supsup)<<'\n';
  std::cout<<"S "<<bindings.qualified(*state)<<" -> "<<bindings.qualified(*supstate)<<'\n';
  try{
   auto match=bindings.method(*cls,state,ExactName::ansi("StartMatch"));
   std::cout<<"V "<<(match?bindings.qualified(*match):"unresolved")<<'\n';
  }catch(const std::exception&e){std::cout<<"V unresolved: "<<e.what()<<'\n';}
  auto options=std::make_shared<std::string>("qualification-fixture"),error=std::make_shared<std::string>("unchanged-out-sentinel");
  StartupArg args[]={{options,false},{error,true}};
  StartupVm vm(bindings);auto init=vm.run(*cls,std::nullopt,*entry,args);
  for(const auto& line:init.trace)std::cout<<"T "<<line<<'\n';
  std::cout<<"R InitGame "<<init.complete<<' '<<(*error=="unchanged-out-sentinel")<<' '<<init.blocker<<'\n';
  require(!init.complete&&*error=="unchanged-out-sentinel","unexpected completion or out mutation");
  auto pending=vm.run(*cls,state,*state,{});
  for(const auto& line:pending.trace)std::cout<<"T "<<line<<'\n';
  std::cout<<"R PendingMatch "<<pending.complete<<' '<<pending.stateStopped<<' '<<pending.blocker<<'\n';
  require(!pending.complete&&!pending.stateStopped,"unexpected state completion");
 }
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
