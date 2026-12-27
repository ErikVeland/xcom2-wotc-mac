#include "../src/wotc_chunk_map.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
void put(std::vector<uint8_t>& b,size_t at,uint32_t n){assert(at+4<=b.size());for(unsigned i=0;i<4;i++)b[at+i]=uint8_t(n>>(8*i));}
void fixture_chunk(std::vector<uint8_t>& b,size_t at,uint32_t packedA,uint32_t packedB){
  put(b,at,0x9e2a83c1);put(b,at+4,131072);put(b,at+8,packedA+packedB);put(b,at+12,131080);
  put(b,at+16,packedA);put(b,at+20,131072);put(b,at+24,packedB);put(b,at+28,8);
  b[at+32]=0x8c;b[at+33]=6; b[at+32+packedA]=0x11;
}
std::vector<uint8_t> fixture(){
  // Summary uses 1 narrow folder unit; q=17, generation count=0;
  // flags/count offset 93, descriptor table at 101.
  std::vector<uint8_t> b(260);
  put(b,0,0x9e2a83c1);put(b,4,120u<<16|845u);put(b,8,200);put(b,12,1);
  put(b,93,8);put(b,97,2);
  put(b,101,128);put(b,105,131080);put(b,109,160);put(b,113,44);
  put(b,117,131208);put(b,121,131080);put(b,125,204);put(b,129,44);
  fixture_chunk(b,160,8,4);fixture_chunk(b,204,8,4);
  b.resize(248);return b;
}
ReadAt from(const std::vector<uint8_t>& b){
 return [&b](uint64_t p,std::span<uint8_t> out){if(p>b.size()||out.size()>b.size()-p)return false;std::copy_n(b.data()+p,out.size(),out.data());return true;};
}
template<typename F>void rejected(F f){bool hit=false;try{f();}catch(const std::invalid_argument&){hit=true;}assert(hit);}
int main(){
 auto b=fixture();auto map=read_chunk_map(from(b),b.size());
 assert(map.flags==8&&map.chunkCount==2&&map.blocks.size()==4);
 assert(map.blocks[0].logical==128&&map.blocks[0].physical==192&&map.blocks[0].raw==131072&&map.blocks[0].packed==8);
 assert(map.blocks[1].logical==131200&&map.blocks[1].physical==200&&map.blocks[1].raw==8);
 assert(map.blocks[2].logical==131208&&map.blocks[2].physical==236);
 auto slices=map.plan(131198,12);assert(slices.size()==3);
 assert(slices[0].block==0&&slices[0].offset==131070&&slices[0].length==2);
 assert(slices[1].block==1&&slices[1].offset==0&&slices[1].length==8);
 assert(slices[2].block==2&&slices[2].offset==0&&slices[2].length==2);
 assert(map.plan(131208,0).empty());
 rejected([&]{map.plan(127,2);}); // prefix is not a proven decoded range.
 rejected([&]{map.plan(262287,2);});
 rejected([&]{map.plan(UINT64_MAX,2);});
 auto overlap=b;put(overlap,117,131207);rejected([&]{read_chunk_map(from(overlap),overlap.size());});
 auto gap=b;put(gap,117,131210);auto m=read_chunk_map(from(gap),gap.size());
 rejected([&]{m.plan(131207,4);});
 auto bad=b;put(bad,172,131081);rejected([&]{read_chunk_map(from(bad),bad.size());});
 auto badTotal=b;put(badTotal,180,131071);rejected([&]{read_chunk_map(from(badTotal),badTotal.size());});
 auto badPhysical=b;put(badPhysical,125,203);rejected([&]{read_chunk_map(from(badPhysical),badPhysical.size());});
 auto truncated=b;truncated.pop_back();rejected([&]{read_chunk_map(from(truncated),truncated.size());});
 std::cout<<"PASS compressed block extents, cross-block/cross-chunk slices, prefix/gap/out-of-range rejection and malformed physical/size layouts\n";
}
