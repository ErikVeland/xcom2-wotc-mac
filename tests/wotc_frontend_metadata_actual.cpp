#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_metadata.hpp"
#include <iostream>
#include <set>
#include <CommonCrypto/CommonDigest.h>
using namespace xcom_native;
std::string hex(const std::vector<uint8_t>& v){
 unsigned char digest[CC_SHA256_DIGEST_LENGTH];CC_SHA256(v.data(),CC_LONG(v.size()),digest);
 std::string result;for(auto b:digest){result+="0123456789abcdef"[b>>4];result+="0123456789abcdef"[b&15];}return result;
}
int main(int argc,char** argv){
 if(argc!=3)return 1;
 try{
 const bool outer=std::string(argv[2])=="outer";
 LogicalReader reader(argv[1],[](uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<flags<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();
  std::string result;std::getline(std::cin,result);if(result!="OK")throw std::runtime_error("unqualified codec");
  std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 },8u*1024*1024,outer?PackageLayout::outerWrapper:PackageLayout::internalChunks);
 auto head=reader.metadata_header();
 auto m=read_wotc_header(head,reader.map().logicalEnd);
 auto symbol=[&](NameRef r){auto v=m.atoms.at(r.atom);return v.size()&&v[0]==1?v.substr(1):std::string("?utf16");};
 std::cout<<"H "<<hex(head)<<' '<<m.nameTable.size()<<' '<<m.imports.size()<<' '<<m.exports.size()<<'\n';
 std::set<std::string> roots;
 for(const auto& i:m.imports)if(i.outer==0)roots.insert(symbol(i.name));
 for(const auto& n:roots)std::cout<<"I "<<n<<'\n';
 for(const auto& i:m.exports){
  auto n=symbol(i.name);
  if(n=="XComStartupGameInfo"||n=="XComMainMenuGame"||n=="UIShell"||n=="XComShell"||n=="UILibrary_Common"||
     n=="UILibrary_XPACK_Common"||n=="UILibrary_PerkIcons"||n=="XComEngineMaterials"||n=="X2_UnitPalettes"||
     n=="X2NarrativeMoments"||n=="XPACK_NarrativeMoments"||n=="UEFonts")
    std::cout<<"E "<<n<<' '<<i.outer<<' '<<i.cls<<' '<<i.super<<' '<<i.size<<'\n';
 }
 std::set<std::string> exportedPackages;
 for(const auto& i:m.exports)if(i.outer==0&&i.cls&&symbol(m.object(i.cls).name)=="Package"&&i.name.instance==0)
  exportedPackages.insert(symbol(i.name));
 for(const auto& n:exportedPackages)std::cout<<"R "<<n<<'\n';
 for(size_t j=0;j<m.exports.size();++j){
  const auto& i=m.exports[j];auto n=symbol(i.name);
  if(i.cls!=0||i.outer!=0||(n!="XComStartupGameInfo"&&n!="XComMainMenuGame"&&n!="UIShell"))continue;
  size_t children=0;for(const auto& child:m.exports)if(child.outer==int32_t(j+1))++children;
  std::cout<<"S "<<n<<' '<<(i.super?symbol(m.object(i.super).name):"None")<<' '<<children<<'\n';
 }
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
