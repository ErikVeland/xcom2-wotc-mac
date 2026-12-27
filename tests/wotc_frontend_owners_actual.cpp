#include "../src/wotc_frontend_owners.hpp"
#include <iostream>
using namespace xcom_native;
int main(int argc,char**){
 try{
 auto read32=[](){uint8_t b[4];require(bool(std::cin.read(reinterpret_cast<char*>(b),4)),"short length");Cursor c{b};return c.u32();};
 auto readstr=[&](){auto n=read32();require(n<=256,"string cap");std::string s(n,'\0');require(bool(std::cin.read(s.data(),n)),"short string");return s;};
 auto n=read32();require(n&&n<=64,"source count");
 std::vector<PackageSource> sources;
 for(uint32_t i=0;i<n;++i){
  auto physical=readstr(),alias=readstr(),sha=readstr();auto raw=read32(),size=read32();
  require(size<=16*1024*1024&&raw>=size&&sha.size()==64,"header witness");
  std::vector<uint8_t> b(size);require(bool(std::cin.read(reinterpret_cast<char*>(b.data()),size)),"truncated frame");
  sources.push_back({{"installed-wotc",physical,sha},alias.empty()?ExactName{}:ExactName::ansi(alias),read_wotc_header(b,raw)});
 }
 require(std::cin.peek()==std::char_traits<char>::eof(),"extra input");
 FrontendOwners owners(std::move(sources));
 for(size_t i=0;i<n;++i)for(size_t j=0;j<owners.source(i).metadata.imports.size();++j){
  auto result=owners.query(i,-int32_t(j+1),argc==2);
  std::cout<<i<<' '<<j+1<<' '<<int(result.kind);
  for(auto c:result.candidates)std::cout<<' '<<c.source<<':'<<c.root<<':'<<c.reference<<':'<<int(c.match);
  std::cout<<'\n';
 }
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
