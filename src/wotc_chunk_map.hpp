#pragma once
// Original bounded UE3 WotC internal-compression extent reader. Does not
// reconstruct compressed summary bytes, choose a codec or extract game data.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>
namespace xcom_native {
using ReadAt=std::function<bool(uint64_t,std::span<uint8_t>)>;
namespace chunk_detail {
inline void check(bool x,const char* s){if(!x)throw std::invalid_argument(s);}
inline uint32_t u32(std::span<const uint8_t>b,size_t p){
 check(p<=b.size()&&4<=b.size()-p,"truncated word");
 return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);
}
inline std::vector<uint8_t> read(const ReadAt& r,uint64_t extent,uint64_t off,size_t n){
 check(off<=extent&&n<=extent-off,"physical read range");
 std::vector<uint8_t> b(n);check(r(off,b),"short physical read");return b;
}
inline uint64_t plus(uint64_t a,uint64_t b){check(b<=UINT64_MAX-a,"integer overflow");return a+b;}
}
struct ChunkBlock {
 uint64_t logical=0,physical=0;
 uint32_t raw=0,packed=0;
 bool equalExtent=false; // candidate only; codec policy must verify before direct copy
};
struct ChunkSlice {size_t block=0;uint32_t offset=0,length=0;};
struct ChunkMap {
 uint32_t flags=0,chunkCount=0,headerExtent=0;
 uint64_t firstLogical=0,firstPhysical=0,logicalEnd=0;
 std::vector<ChunkBlock> blocks;
 // A planned request returns complete block identities and subranges.
 // No inferred raw prefix, gap or trailing mapping; no partial result.
 std::vector<ChunkSlice> plan(uint64_t offset,uint64_t length) const {
  using namespace chunk_detail;
  check(length<=16u*1024*1024,"request exceeds cap");
  if(!length)return {};
  check(offset<=logicalEnd&&length<=logicalEnd-offset,"logical read range");
  auto i=std::upper_bound(blocks.begin(),blocks.end(),offset,
    [](uint64_t v,const ChunkBlock& b){return v<b.logical;});
  check(i!=blocks.begin(),"unqualified logical prefix");
  --i;std::vector<ChunkSlice> out;
  while(length){
   check(i!=blocks.end()&&offset>=i->logical&&offset-i->logical<i->raw,"unmapped logical range");
   auto delta=uint32_t(offset-i->logical);
   uint32_t n=uint32_t(std::min<uint64_t>(length,i->raw-delta));
   out.push_back({size_t(i-blocks.begin()),delta,n});
   offset=plus(offset,n);length-=n;++i;
  }
  return out;
 }
};
inline ChunkMap read_chunk_map(const ReadAt& source,uint64_t fileSize){
 using namespace chunk_detail;
 constexpr uint32_t magic=0x9e2a83c1;
 constexpr uint32_t maxRows=32768, maxChunks=8192;
 constexpr size_t maxBlocks=1'000'000;
 auto b=read(source,fileSize,0,size_t(std::min<uint64_t>(65536,fileSize)));
 check(b.size()>=16&&u32(b,0)==magic&&(u32(b,4)&65535)==845,"unsupported summary");
 auto h=u32(b,8);int64_t units=int32_t(u32(b,12));
 auto count=units<0?-units:units;check(count>0&&count<=1024,"folder count");
 size_t q=16+size_t(count)*(units<0?2:1);
 uint32_t gen=u32(b,q+64);check(gen<=100,"generation cap");
 size_t p=q+68+size_t(gen)*12+8;
 ChunkMap result;result.headerExtent=h;result.flags=u32(b,p);result.chunkCount=u32(b,p+4);
 check((result.flags==2||result.flags==8)&&result.chunkCount>0&&result.chunkCount<=maxChunks,"unsupported compression");
 check(p+8<=b.size()&&size_t(result.chunkCount)*16<=b.size()-(p+8),"descriptor extent");
 uint64_t priorLogical=0,priorPhysical=0;auto descEnd=p+8+size_t(result.chunkCount)*16;
 for(uint32_t c=0;c<result.chunkCount;++c){
  size_t k=p+8+size_t(c)*16;
  uint32_t lo=u32(b,k),lu=u32(b,k+4),po=u32(b,k+8),pc=u32(b,k+12);
  check(lo<=INT32_MAX&&lu>0&&lu<=INT32_MAX&&po>=descEnd&&po<=INT32_MAX&&pc>0&&pc<=INT32_MAX,"chunk descriptor bounds");
  uint64_t lend=plus(lo,lu),pend=plus(po,pc);
  check(pend<=fileSize&&lo>=priorLogical&&po>=priorPhysical,"chunk overlap/order");
  if(!c){result.firstLogical=lo;result.firstPhysical=po;}
  auto head=read(source,fileSize,po,16);
  uint32_t bs=u32(head,4),bc=u32(head,8),bu=u32(head,12);
  check(u32(head,0)==magic&&(bs==131072||bs==2097152)&&bu==lu,"chunk header shape");
  uint64_t rows=(uint64_t(bu)+bs-1)/bs;
  check(rows&&rows<=maxRows&&rows<=maxBlocks-result.blocks.size(),"block row limit");
  check(16+8*rows+uint64_t(bc)==pc,"chunk physical extent");
  auto table=read(source,fileSize,uint64_t(po)+16,size_t(rows)*8);
  uint64_t lp=lo,pp=uint64_t(po)+16+8*rows;
  for(uint64_t i=0;i<rows;++i){
   uint32_t packed=u32(table,size_t(i)*8),raw=u32(table,size_t(i)*8+4);
   uint64_t want=std::min<uint64_t>(bs,uint64_t(bu)-i*bs);
   check(packed>0&&packed<=bs+4096&&raw==want,"block extent");
   check(pp<=pend&&packed<=pend-pp&&lp<=lend&&raw<=lend-lp,"block bounds");
   result.blocks.push_back({lp,pp,raw,packed,packed==raw});
   pp=plus(pp,packed);lp=plus(lp,raw);
  }
  check(lp==lend&&pp==pend,"chunk totals");
  priorLogical=lend;priorPhysical=pend;
 }
 result.logicalEnd=priorLogical;
 check(h>=32&&h<=std::max<uint64_t>(fileSize,priorLogical),"header extent");
 return result;
}
}
