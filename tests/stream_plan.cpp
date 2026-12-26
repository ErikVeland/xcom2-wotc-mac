#include "../src/stream_plan.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <random>
using namespace xcom_native;
static AssetKey key(size_t i){return {"Mod"+std::to_string(i%221),"Package"+std::to_string(i%7600),"Revision"+std::to_string(i)};}
static void rejects(auto f){bool failed=false;try{f();}catch(const std::invalid_argument&){failed=true;}assert(failed);}
static void check(const Plan& p,const std::vector<Asset>& assets,uint64_t budget,size_t max_ops){
    std::unordered_map<AssetKey,const Asset*,AssetHash> lookup;
    for(auto& a:assets)lookup.emplace(a.key,&a);
    std::unordered_set<AssetKey,AssetHash> completed;
    for(auto& b:p.batches){
        assert(b.bytes<=budget && b.keys.size()<=max_ops);
        uint64_t bytes=0;
        for(auto& k:b.keys){
            assert(!completed.contains(k));auto a=lookup.at(k);bytes+=a->bytes;
            for(auto& d:a->deps)assert(completed.contains(d));
        }
        assert(bytes==b.bytes);
        completed.insert(b.keys.begin(),b.keys.end());
    }
    assert(completed.size()==p.unique_assets);
}
int main(){
    const uint64_t budget=64*1024*1024;
    constexpr size_t max_ops=32, files=7897;
    std::vector<Asset> assets;
    std::vector<AssetKey> roots;
    for(size_t i=0;i<files;++i){
        Asset a{key(i),1024*(1+i%2048),{}};
        if(i>=221 && i%5==0)a.deps.push_back(key(i-221));
        if(i>=223 && i%7==0)a.deps.push_back(key(i-223));
        assets.push_back(a);
        roots.push_back(a.key);
    }
    // Same package path in two different assets, distinct owner/revision.
    AssetKey x{"Alpha","OverRidePackage","r1"},y{"Beta","OverRidePackage","r1"};
    assets.push_back({x,4096,{}});assets.push_back({y,4096,{x}});roots.push_back(y);roots.push_back(x);roots.push_back(y);
    auto start=std::chrono::steady_clock::now();
    Catalogue c(assets);auto p=c.plan(roots,budget,max_ops);
    auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    assert(p.unique_assets==files+2);check(p,assets,budget,max_ops);
    auto p2=c.plan(roots,budget,max_ops);assert(p2.batches.size()==p.batches.size());
    for(size_t i=0;i<p.batches.size();++i){assert(p.batches[i].keys==p2.batches[i].keys);assert(p.batches[i].bytes==p2.batches[i].bytes);}
    assert(c.plan({},budget,max_ops).unique_assets==0);
    rejects([&]{c.plan({{"Missing","none","v"}},budget,max_ops);});
    rejects([&]{c.plan({x},1,max_ops);}); rejects([&]{c.plan({x},budget,0);});
    rejects([&]{Catalogue d({{x,1,{}},{x,2,{}}});});
    rejects([&]{Catalogue d({{x,1,{y}},{y,1,{x}}});d.plan({x},budget,max_ops);});
    rejects([&]{Catalogue d({{x,1,{y}}});d.plan({x},budget,max_ops);});
    Catalogue variants({{x,1,{}},{y,1,{}}});auto rev=variants.plan({y,x},budget,max_ops);
    assert(rev.batches[0].keys==std::vector<AssetKey>({y,x}));
    // Deep chain, not recursion: deliberately one operation per dependent batch.
    std::vector<Asset> chain;
    for(size_t i=0;i<files;++i)chain.push_back({key(i),1,i?std::vector<AssetKey>{key(i-1)}:std::vector<AssetKey>{}});
    Catalogue deep(chain);auto dp=deep.plan({key(files-1)},budget,max_ops);
    assert(dp.batches.size()==files);check(dp,chain,budget,max_ops);
    GenerationGate gate;auto token=gate.token();assert(gate.accepts(token));gate.invalidate();assert(!gate.accepts(token));assert(gate.accepts(gate.token()));
    std::cout<<"PASS "<<p.unique_assets<<" unique identities, "<<p.batches.size()<<" bounded batches; exact ordered dependency resolution, collisions, cycles, missing resources, cancellation generation, deep chain\n";
    std::cout<<"catalogue+plan-ms="<<elapsed<<"; in-flight budgets: "<<budget<<" bytes, "<<max_ops<<" ops; synthetic metadata only\n";
}
