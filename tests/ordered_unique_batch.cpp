// Source-level model only: owned immutable batch; not an executable hook or runtime cache.
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>
extern "C" int __tolower(int);
using Units=std::vector<uint16_t>;
struct Item { uint32_t count; Units units; bool operator==(const Item&)const=default; };
static uint32_t normal(uint32_t count){return count?count-1:0;}
// Reconstructed equality: raw NUL terminates; every nonzero pair uses actual Darwin fold low16.
// This implementation is used only with explicit bounded owned inputs.
static bool equals(const Item&a,const Item&b){
 if(normal(a.count)!=normal(b.count))return false;
 size_t i=0;for(;;i++){
  uint16_t x=a.count?a.units[i]:0,y=b.count?b.units[i]:0;if(!x||!y)return x==y;
  if(uint16_t(__tolower(x))!=uint16_t(__tolower(y)))return x==y;
 }
}
struct Key { uint32_t logical; Units folded; bool operator==(const Key&)const=default; };
struct Hash {size_t operator()(const Key&k)const{
 size_t h=k.logical;for(auto x:k.folded)h=(h^x)*size_t(1099511628211ULL);return h;
}};
struct ConstantHash{size_t operator()(const Key&)const{return 0;}};
struct Result{std::vector<Item> output;std::vector<size_t> indexes;bool operator==(const Result&)const=default;};
static constexpr size_t MaxItems=20000, MaxUnits=4096, MaxTotalUnits=4*1024*1024;
static bool qualified(const Item&a,size_t&units){
 if(a.count>uint32_t(INT32_MAX)||a.units.size()>MaxUnits||a.count>a.units.size())return false;
 if(a.count&&std::find(a.units.begin(),a.units.begin()+a.count,uint16_t(0))==a.units.begin()+a.count)return false;
 if(a.units.size()>MaxTotalUnits-units)return false;units+=a.units.size();return true;
}
static Key key(const Item&a){
 Key k{normal(a.count),{}};if(!a.count)return k;for(auto x:a.units){if(!x)break;k.folded.push_back(uint16_t(__tolower(x)));}return k;
}
static Result linear(const std::vector<Item>&initial,const std::vector<Item>&batch){
 Result r{initial,{}};for(const auto&item:batch){size_t i=0;for(;i<r.output.size();i++)if(equals(r.output[i],item))break;
  if(i==r.output.size())r.output.push_back(item);r.indexes.push_back(i);}
 return r;
}
// Precompute only within this immutable, owned construction; no identities retained across calls.
// Negative counts, malformed strings, excessive lengths/count or total memory fall back to caller.
template<class H=Hash> static std::optional<Result> indexed(const std::vector<Item>&initial,const std::vector<Item>&batch){
 if(initial.size()>MaxItems||batch.size()>MaxItems-initial.size())return std::nullopt;
 size_t units=0;for(auto&a:initial)if(!qualified(a,units))return std::nullopt;for(auto&a:batch)if(!qualified(a,units))return std::nullopt;
 std::unordered_map<Key,size_t,H> table;table.reserve(initial.size()+batch.size());
 Result r{initial,{}};r.output.reserve(initial.size()+batch.size());r.indexes.reserve(batch.size());
 for(size_t i=0;i<initial.size();i++)table.try_emplace(key(initial[i]),i);
 for(const auto&item:batch){
  const size_t i=r.output.size();auto [iter,inserted]=table.try_emplace(key(item),i);
  if(inserted)r.output.push_back(item);r.indexes.push_back(iter->second);
 }
 return r;
}
static Item from(std::string s){Item a{uint32_t(s.size()+1),{}};for(auto c:s)a.units.push_back(uint8_t(c));a.units.push_back(0);return a;}
static Item random_item(std::mt19937&r){
 Item a{0,{}};unsigned n=r()%15;for(unsigned i=0;i<n;i++)a.units.push_back(uint16_t(1+r()%65535));
 a.units.push_back(0);if(r()%5==0)a.units.push_back(0xffff);a.count=r()%8==0?0:uint32_t(a.units.size());return a;
}
int main(){
 std::mt19937 rng(0x242648);unsigned cases=0;
 const std::vector<Item> initial={from("alpha"),from("ALPHA"),Item{0,{'q'}},Item{1,{0}},Item{4,{'z',0,'x',0}}};
 const std::vector<Item> batch={from("Alpha"),from("beta"),from("BETA"),Item{0,{'q'}},Item{1,{0}},Item{4,{'Z',0,'y',0}},Item{2,{'z',0}}};
 auto expected=linear(initial,batch);assert(indexed(initial,batch)==expected&&indexed<ConstantHash>(initial,batch)==expected);cases++;
 for(unsigned i=0;i<500;i++){
  std::vector<Item>a,b;for(unsigned j=0;j<30;j++)a.push_back(random_item(rng));for(unsigned j=0;j<50;j++)b.push_back(rng()%3==0?a[rng()%a.size()]:random_item(rng));
  auto want=linear(a,b);assert(indexed(a,b)==want&&indexed<ConstantHash>(a,b)==want);cases++;
 }
 assert(!indexed({},{{UINT32_MAX,{0}}}));assert(!indexed({},{{1,{44}}}));assert(!indexed({},{{1,Units(4097,0)}}));assert(!indexed({},std::vector<Item>(MaxItems+1,from("x"))));
 std::vector<Item> mods;mods.reserve(7897);
 for(size_t i=0;i<7897;i++){auto name="Resource"+std::to_string(i)+"Variant"+std::string(i%5,'A');mods.push_back(from(name));}
 for(size_t i=0;i<mods.size();i+=13){auto copy=mods[i];for(auto &c:copy.units)if(c>='A'&&c<='Z')c+=32;mods.push_back(std::move(copy));if(mods.size()>=8504)break;}
 auto start=std::chrono::steady_clock::now();auto a=linear({},mods);auto mid=std::chrono::steady_clock::now();auto b=indexed({},mods);auto end=std::chrono::steady_clock::now();assert(b&&*b==a);
 double t1=std::chrono::duration<double>(mid-start).count(),t2=std::chrono::duration<double>(end-mid).count();
 std::cout<<"PASS "<<cases<<" exact ordered batches including forced collisions, malformed and size rejection; input "<<mods.size()<<" output "<<a.output.size()<<" linear "<<t1<<" indexed "<<t2<<" ratio "<<t2/t1<<"\n";
}
