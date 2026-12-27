#include "../src/wotc_chunk_map.hpp"
#include <fstream>
#include <iostream>
#include <string>
#include <filesystem>
using namespace xcom_native;
int main(){
 std::string path;
 try{
  while(std::getline(std::cin,path)){
   std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("open");
   const auto n=std::filesystem::file_size(path);
   auto reader=[&](uint64_t p,std::span<uint8_t> out){f.clear();f.seekg(std::streamoff(p));f.read(reinterpret_cast<char*>(out.data()),std::streamsize(out.size()));return size_t(f.gcount())==out.size();};
   auto m=read_chunk_map(reader,n);
   std::cout<<m.flags<<' '<<m.chunkCount<<' '<<m.headerExtent<<' '<<m.firstLogical<<' '<<m.firstPhysical<<' '<<m.logicalEnd<<' '<<m.blocks.size()<<'\n';
   for(const auto& b:m.blocks)std::cout<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
   // Boundary lookup for every block, plus a verified contiguous two-block read.
   for(size_t i=0;i<m.blocks.size();++i){
    const auto& b=m.blocks[i];auto s=m.plan(b.logical+b.raw-1,1);
    if(s.size()!=1||s[0].block!=i||s[0].offset!=b.raw-1)throw std::runtime_error("bad boundary");
    if(i+1<m.blocks.size()&&b.logical+b.raw==m.blocks[i+1].logical){
     auto cross=m.plan(b.logical+b.raw-1,2);
     if(cross.size()!=2||cross[0].block!=i||cross[1].block!=i+1||cross[1].offset!=0)throw std::runtime_error("bad cross boundary");
    }
   }
  }
 }catch(const std::exception& e){std::cerr<<"map qualification failed: "<<e.what()<<'\n';return 1;}
}
