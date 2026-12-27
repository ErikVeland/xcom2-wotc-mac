#pragma once
// Original private WotC logical block reader/cache. Codecs are explicit
// injectable contracts, never inferred from equal compressed/raw lengths.
#include "wotc_chunk_map.hpp"
#include <cerrno>
#include <fcntl.h>
#include <list>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>
namespace xcom_native {
struct SourceRevision {
 uint64_t device=0,inode=0,size=0;
 int64_t msec=0,mnsec=0,csec=0,cnsec=0;
 bool operator==(const SourceRevision&) const = default;
};
class OpenedPackage {
 int fd_=-1;
 SourceRevision initial_;
 static SourceRevision stat_fd(int f){
  struct stat s{};
  if(fstat(f,&s)||!S_ISREG(s.st_mode)||s.st_size<0)throw std::runtime_error("source fstat");
  return {uint64_t(s.st_dev),uint64_t(s.st_ino),uint64_t(s.st_size),
     s.st_mtimespec.tv_sec,s.st_mtimespec.tv_nsec,s.st_ctimespec.tv_sec,s.st_ctimespec.tv_nsec};
 }
public:
 explicit OpenedPackage(const std::string& path){
  fd_=open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
  if(fd_<0)throw std::runtime_error("open source");
  try{initial_=stat_fd(fd_);}catch(...){close(fd_);throw;}
 }
 OpenedPackage(const OpenedPackage&)=delete;
 OpenedPackage& operator=(const OpenedPackage&)=delete;
 ~OpenedPackage(){if(fd_>=0)close(fd_);}
 const SourceRevision& revision() const{return initial_;}
 bool unchanged() const{return initial_==stat_fd(fd_);}
 void verify() const{if(!unchanged())throw std::runtime_error("source revision changed");}
 bool read(uint64_t at,std::span<uint8_t> out) const{
  verify();
  if(at>initial_.size||out.size()>initial_.size-at||at>uint64_t(INT64_MAX))return false;
  size_t done=0;
  while(done<out.size()){
   if(at+done>uint64_t(INT64_MAX))return false;
   auto n=pread(fd_,out.data()+done,out.size()-done,off_t(at+done));
   if(n<0&&errno==EINTR)continue;
   if(n<=0)return false;
   done+=size_t(n);
  }
  verify();return true;
 }
};
// Returned counts establish exact consumption and production. Callback must
// not write outside the supplied span, must reject unsupported codecs and
// framing, and must not retain span addresses. Output is unpublished on error.
struct BlockDecodeResult{size_t consumed=0,produced=0;};
using DecodeBlock=std::function<BlockDecodeResult(uint32_t,const ChunkBlock&,std::span<const uint8_t>,std::span<uint8_t>)>;
struct LogicalReaderStats{
 uint64_t hits=0,misses=0,decodes=0,evictions=0;
 size_t residentBytes=0,peakResidentBytes=0;
};
// Outer wrapper codec identity is distinct from the internal compression flags.
// Caller must explicitly qualify the codec for each pinned source profile.
inline constexpr uint32_t outerWrapperCodec = 0x10000;
enum class PackageLayout { internalChunks, outerWrapper };
inline ChunkMap read_outer_wrapper(const ReadAt& source,uint64_t fileSize) {
 using namespace chunk_detail;
 constexpr uint32_t bs=2u*1024*1024;
 constexpr uint64_t cap=256u*1024*1024;
 auto fixed=read(source,fileSize,0,16);
 auto totalPacked=u32(fixed,8),totalRaw=u32(fixed,12);
 check(u32(fixed,0)==0x9e2a83c1&&u32(fixed,4)==bs&&
       totalRaw>0&&totalRaw<=cap,"unsupported outer wrapper profile");
 uint64_t rows=(uint64_t(totalRaw)+bs-1)/bs;
 auto table=read(source,fileSize,16,size_t(rows)*8);
 check(16+rows*8+uint64_t(totalPacked)==fileSize,"outer wrapper extent");
 ChunkMap map;map.flags=outerWrapperCodec;map.chunkCount=1;
 map.firstPhysical=16+8*rows;map.logicalEnd=totalRaw;
 uint64_t lp=0,pp=map.firstPhysical;
 for(uint64_t i=0;i<rows;++i){
  auto packed=u32(table,size_t(i)*8),raw=u32(table,size_t(i)*8+4);
  check(packed>0&&packed<=bs+4096&&raw==std::min<uint64_t>(bs,uint64_t(totalRaw)-lp),
        "outer wrapper row");
  check(pp<=fileSize&&packed<=fileSize-pp,"outer wrapper block extent");
  map.blocks.push_back({lp,pp,raw,packed,packed==raw});lp=plus(lp,raw);pp=plus(pp,packed);
 }
 check(lp==totalRaw&&pp==fileSize,"outer wrapper totals");return map;
}
class LogicalReader {
 OpenedPackage source_;
 ChunkMap map_;
 DecodeBlock decoder_;
 size_t cacheCap_;
 PackageLayout layout_;
 std::list<size_t> lru_; // MRU first
 struct Entry{std::vector<uint8_t> bytes;std::list<size_t>::iterator lru;};
 std::unordered_map<size_t,Entry> cache_;
 mutable std::mutex mutex_;
 LogicalReaderStats stats_;
 bool poisoned_=false;
 void clear(){cache_.clear();lru_.clear();stats_.residentBytes=0;}
 void verify(){
  if(poisoned_)throw std::runtime_error("source generation invalidated");
  try{source_.verify();}catch(...){poisoned_=true;clear();throw;}
 }
 void evict_for(size_t n){
  while(!lru_.empty()&&(stats_.residentBytes>cacheCap_-n||cache_.size()>=8192)){
   auto id=lru_.back();stats_.residentBytes-=cache_.at(id).bytes.size();
   cache_.erase(id);lru_.pop_back();++stats_.evictions;
  }
 }
 void consume(const ChunkSlice& slice,std::span<uint8_t> output){
  auto id=slice.block;
  auto found=cache_.find(id);
  if(found!=cache_.end()){
   ++stats_.hits;
   lru_.splice(lru_.begin(),lru_,found->second.lru);
   std::copy_n(found->second.bytes.data()+slice.offset,slice.length,output.data());
   return;
  }
  ++stats_.misses;const auto& block=map_.blocks.at(id);
  // map parser has cap and exact extent checks. Never read or allocate from
  // untrusted callback counts, and do not infer stored/equal extent semantics.
  if(!decoder_)throw std::invalid_argument("no qualified block decoder");
  auto packed=chunk_detail::read([this](uint64_t at,std::span<uint8_t> b){return source_.read(at,b);},
                                  source_.revision().size,block.physical,block.packed);
  std::vector<uint8_t> decoded(block.raw);
  auto result=decoder_(map_.flags,block,packed,decoded);
  if(result.consumed!=packed.size()||result.produced!=decoded.size())
    throw std::runtime_error("block decoder extent mismatch");
  ++stats_.decodes;
  verify();
  std::copy_n(decoded.data()+slice.offset,slice.length,output.data());
  if(decoded.size()<=cacheCap_&&cacheCap_){
   evict_for(decoded.size());
   lru_.push_front(id);
   try{
    auto [i,inserted]=cache_.emplace(id,Entry{std::move(decoded),lru_.begin()});
    if(!inserted)throw std::logic_error("duplicate cache entry");
    stats_.residentBytes+=i->second.bytes.size();
   }catch(...){lru_.pop_front();throw;}
   stats_.peakResidentBytes=std::max(stats_.peakResidentBytes,stats_.residentBytes);
  }
 }
public:
 static constexpr size_t maxCacheBytes=64u*1024*1024;
 explicit LogicalReader(const std::string& path,DecodeBlock decoder,size_t cap=8u*1024*1024,PackageLayout layout=PackageLayout::internalChunks)
  :source_(path),decoder_(std::move(decoder)),cacheCap_(cap),layout_(layout){
  if(cap>maxCacheBytes)throw std::invalid_argument("cache cap");
  auto reader=[this](uint64_t at,std::span<uint8_t> b){return source_.read(at,b);};
  map_=layout==PackageLayout::outerWrapper?read_outer_wrapper(reader,source_.revision().size):read_chunk_map(reader,source_.revision().size);
  source_.verify();
 }
 const SourceRevision& revision() const{return source_.revision();}
 const ChunkMap& map() const{return map_;}
 LogicalReaderStats stats() const{std::lock_guard lock(mutex_);return stats_;}
 // Metadata-only header projection. For internal packages, the apparent
 // summary prefix includes inserted 16-byte descriptors. Strip them only
 // for parsing observed table offsets, not as a claimed canonical stream.
 std::vector<uint8_t> metadata_header(){
  if(layout_==PackageLayout::outerWrapper){
   auto first=read(0,12);
   auto h=chunk_detail::u32(first,8);
   chunk_detail::check(h>=32&&h<=16u*1024*1024&&h<=map_.logicalEnd,"outer header extent");
   return read(0,h);
  }
  using namespace chunk_detail;
  std::vector<uint8_t> prefix;
  {
   std::lock_guard lock(mutex_);verify();
   check(map_.firstPhysical>=map_.firstLogical&&map_.firstPhysical-map_.firstLogical==16ULL*map_.chunkCount&&
         map_.firstPhysical<=65536&&map_.headerExtent<=16u*1024*1024&&map_.headerExtent>=map_.firstLogical,
         "unqualified metadata prefix projection");
   auto reader=[this](uint64_t at,std::span<uint8_t> b){return source_.read(at,b);};
   prefix=chunk_detail::read(reader,source_.revision().size,0,size_t(map_.firstPhysical));
   int64_t units=int32_t(u32(prefix,12));auto count=units<0?-units:units;
   check(count>0&&count<=1024,"folder count");
   size_t q=16+size_t(count)*(units<0?2:1);
   // The metadata table must begin exactly at the first logical compressed byte.
   check(u32(prefix,q+8)==map_.firstLogical,"unqualified name table start");
   uint32_t gen=u32(prefix,q+64);check(gen<=100,"generation cap");
   size_t p=q+68+size_t(gen)*12+8;size_t remove=16ULL*map_.chunkCount;
   check(p+8<=prefix.size()&&remove<=prefix.size()-(p+8),"descriptor extent");
   prefix.erase(prefix.begin()+p+8,prefix.begin()+p+8+remove);
   check(prefix.size()==map_.firstLogical,"projection length");verify();
  }
  auto remainder=read(map_.firstLogical,map_.headerExtent-map_.firstLogical);
  prefix.insert(prefix.end(),remainder.begin(),remainder.end());return prefix;
 }
 // Serialized by design for bounded memory and exact generation/duplicate
 // decode behavior. Later scheduler can group independent readers asynchronously.
 std::vector<uint8_t> read(uint64_t at,uint64_t count){
  std::lock_guard lock(mutex_);verify();
  auto slices=map_.plan(at,count); // rejects unsupported prefix/gaps/tail
  std::vector<uint8_t> out(size_t(count),0);size_t written=0;
  try{
   for(const auto& s:slices){consume(s,std::span<uint8_t>(out).subspan(written,s.length));written+=s.length;}
   verify();
  }catch(...){
   // Any failure invalidates this operation's partial cache; a subsequent
   // retry is allowed only if the opened source still matches its witness.
   clear();
   try{verify();}catch(...){}
   throw;
  }
  return out;
 }
};
}
