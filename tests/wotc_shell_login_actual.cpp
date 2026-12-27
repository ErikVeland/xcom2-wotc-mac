#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_shell_login.hpp"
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
 auto p=actual_shell_login_plan(bindings);std::cout<<"C "<<bindings.qualified(p.login)<<' '<<bindings.qualified(p.postLogin)<<' '<<bindings.qualified(p.localPlayer)<<' '<<bindings.qualified(p.uniqueID)<<' '<<bindings.qualified(p.messageClass)<<' '<<p.initialArb<<' '<<p.initialHandshake<<'\n';
 for(bool a:{false,true})for(bool h:{false,true}){
 auto r=execute_shell_login_first(bindings,p,a,h);std::cout<<"L "<<a<<' '<<h<<' '<<r.admin<<' '<<r.readHandshake<<' '<<r.rejected<<' '<<r.storedResume<<' '<<r.memoryResume<<' '<<r.error<<'\n';
 }
 for(int a=0;a<3;++a)for(int h=0;h<3;++h)std::cout<<"N "<<a<<' '<<h<<' '<<original_world_is_server(DriverState(a),DriverState(h))<<'\n';
 std::cout<<"R accepts only qualified first Login branch; BaseMutator/live player construction remain gates\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
