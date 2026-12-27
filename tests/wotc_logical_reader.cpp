#include "../src/wotc_logical_reader.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <thread>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;i++)b.at(at+i)=uint8_t(n>>(8*i));}
std::vector<uint8_t> fixture(uint32_t flags){
 std::vector<uint8_t> b(248);
 put(b,0,0x9e2a83c1);put(b,4,120u<<16|845u);put(b,8,200);put(b,12,1);
 put(b,93,flags);put(b,97,2);
 put(b,101,128);put(b,105,131080);put(b,109,160);put(b,113,44);
 put(b,117,131208);put(b,121,131080);put(b,125,204);put(b,129,44);
 for(const auto at:{160u,204u}){
  put(b,at,0x9e2a83c1);put(b,at+4,131072);put(b,at+8,12);put(b,at+12,131080);
  put(b,at+16,8);put(b,at+20,131072);put(b,at+24,4);put(b,at+28,8);
  b[at+32]=uint8_t(at);b[at+40]=uint8_t(at+1);
 }
 return b;
}
struct FixtureFile{
 std::string name;explicit FixtureFile(std::vector<uint8_t> b){
  char path[]="/Volumes/Games/BuildScratch/XCOM2/LogicalReader-20261227/synthetic-XXXXXX";
  int fd=mkstemp(path);assert(fd>=0);name=path;
  assert(write(fd,b.data(),b.size())==ssize_t(b.size()));assert(close(fd)==0);
 }
 ~FixtureFile(){unlink(name.c_str());}
 void append(){std::ofstream f(name,std::ios::app);f<<"x";}
};
template<typename F>void fail(F f){bool hit=false;try{f();}catch(const std::exception&){hit=true;}assert(hit);}
BlockDecodeResult synthetic(uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> packed,std::span<uint8_t> out){
 assert(flags==2||flags==8);assert(packed.size()==b.packed&&out.size()==b.raw);
 std::fill(out.begin(),out.end(),packed[0]);return {packed.size(),out.size()};
}
int main(){
 for(auto flags:{2u,8u}){
  FixtureFile f(fixture(flags));
  LogicalReader r(f.name,synthetic,131080);
  assert(r.map().flags==flags&&r.revision().size==248);
  const std::vector<uint8_t> expected{160,160,161,161,161,161,161,161,161,161,204,204};
  assert(r.read(131198,12)==expected);
  auto s=r.stats();assert(s.decodes==3&&s.evictions==1&&s.peakResidentBytes==131080);
  assert(r.read(131208,4)==std::vector<uint8_t>(4,204));assert(r.stats().hits==1);
  fail([&]{r.read(127,2);});fail([&]{r.read(UINT64_MAX,1);});fail([&]{r.read(128,16u*1024*1024+1);});
  assert(r.read(128,0).empty());
  f.append();fail([&]{r.read(131208,4);});assert(r.stats().residentBytes==0);
  fail([&]{r.read(131208,4);}); // stale reader cannot reopen or reuse.
 }
 FixtureFile f(fixture(8));
 LogicalReader r(f.name,synthetic,0);assert(r.read(128,5)==std::vector<uint8_t>(5,160));
 assert(r.read(128,5)==std::vector<uint8_t>(5,160));assert(r.stats().decodes==2&&r.stats().residentBytes==0);
 LogicalReader absent(f.name,{},16);fail([&]{absent.read(128,1);});
 LogicalReader shortDecode(f.name,[](uint32_t,const auto&,auto p,auto o){return BlockDecodeResult{p.size(),o.size()-1};});
 fail([&]{shortDecode.read(128,1);});assert(shortDecode.stats().residentBytes==0);
 LogicalReader shortInput(f.name,[](uint32_t,const auto&,auto p,auto o){return BlockDecodeResult{p.size()-1,o.size()};});
 fail([&]{shortInput.read(128,1);});
 bool second=false;
 LogicalReader partial(f.name,[&](uint32_t,const auto& b,auto p,auto o){if(second)throw std::runtime_error("decode");second=true;return synthetic(8,b,p,o);});
 fail([&]{partial.read(131198,4);});assert(partial.stats().residentBytes==0);
 LogicalReader concurrent(f.name,synthetic,131072);std::vector<std::thread> threads;
 for(int i=0;i<8;i++)threads.emplace_back([&]{assert(concurrent.read(128,16)==std::vector<uint8_t>(16,160));});
 for(auto& t:threads)t.join();assert(concurrent.stats().decodes==1&&concurrent.stats().hits==7);
 fail([&]{LogicalReader tooBig(f.name,synthetic,LogicalReader::maxCacheBytes+1);});
 // Equal physical extent is only a hint, must be explicitly decoded.
 auto b=fixture(8);put(b,180,131072); // malformed extent; actual test uses separate valid equal row below
 auto eq=fixture(8);eq.insert(eq.begin()+204,4,0); // increase first tail from 4 to 8 bytes
 put(eq,168,16);put(eq,184,8);put(eq,113,48);put(eq,125,208);
 FixtureFile equal(eq);
 LogicalReader equalAbsent(equal.name,{},16);assert(equalAbsent.map().blocks.at(1).equalExtent);
 fail([&]{equalAbsent.read(131200,8);});
 FixtureFile changed(fixture(2));
 LogicalReader changedWhileDecode(changed.name,[&](uint32_t fl,const auto& b,auto p,auto o){changed.append();return synthetic(fl,b,p,o);});
 fail([&]{changedWhileDecode.read(128,1);});assert(changedWhileDecode.stats().residentBytes==0);
 // Symlink final components rejected without resolving target.
 auto link=f.name+"-link";assert(symlink(f.name.c_str(),link.c_str())==0);
 fail([&]{LogicalReader x(link,synthetic);});unlink(link.c_str());
 // Outer wrapper rows and explicit codec identity, exact extent and cap.
 std::vector<uint8_t> outer(38);put(outer,0,0x9e2a83c1);put(outer,4,2097152);
 put(outer,8,6);put(outer,12,2097160);put(outer,16,3);put(outer,20,2097152);
 put(outer,24,3);put(outer,28,8);outer[32]=10;outer[35]=20;
 FixtureFile of(outer);
 LogicalReader ordr(of.name,[](uint32_t id,const ChunkBlock&,auto packed,auto out){
  assert(id==outerWrapperCodec);std::fill(out.begin(),out.end(),packed[0]);return BlockDecodeResult{packed.size(),out.size()};
 },2097160,PackageLayout::outerWrapper);
 assert(ordr.read(2097150,4)==std::vector<uint8_t>({10,10,20,20}));
 assert(ordr.stats().decodes==2&&ordr.stats().peakResidentBytes==2097160);
 fail([&]{ordr.read(2097160,1);});
 fail([&]{LogicalReader wrong(of.name,synthetic);});
 auto malformed=outer;put(malformed,12,257u*1024*1024);FixtureFile mf(malformed);
 fail([&]{LogicalReader x(mf.name,{},0,PackageLayout::outerWrapper);});
 malformed=outer;put(malformed,8,7);FixtureFile badExtent(malformed);
 fail([&]{LogicalReader x(badExtent.name,{},0,PackageLayout::outerWrapper);});
 // Metadata projection must refuse an unproven name table offset.
 fail([&]{r.metadata_header();});
 std::cout<<"PASS revision-checked bounded logical reads; exact decoder contract, LRU, atomic rejection, concurrent duplicate suppression, stale poisoning and equal-extent refusal\n";
}
