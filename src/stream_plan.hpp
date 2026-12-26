#pragma once
// Original, engine-independent resource scheduling fixture.
// An authoritative engine contract must supply identities/dependencies and admit coalescing.
#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace xcom_native {
struct AssetKey {
    std::string owner, path, revision;
    bool operator==(const AssetKey&) const = default;
};
struct AssetHash {
    size_t operator()(const AssetKey& k) const noexcept {
        size_t seed=0;
        for (const auto* v : {&k.owner,&k.path,&k.revision})
            seed ^= std::hash<std::string>{}(*v)+0x9e3779b9u+(seed<<6)+(seed>>2);
        return seed;
    }
};
struct Asset {
    AssetKey key;
    uint64_t bytes;
    std::vector<AssetKey> deps; // Exact order supplied by contract; no case folding.
};
struct Batch {
    std::vector<AssetKey> keys;
    uint64_t bytes{};
};
struct Plan { std::vector<Batch> batches; size_t unique_assets{}; };
class Catalogue {
    std::vector<Asset> assets_;
    std::unordered_map<AssetKey,size_t,AssetHash> index_;
    size_t resolve(const AssetKey& k) const {
        auto i=index_.find(k);
        if(i==index_.end()) throw std::invalid_argument("missing exact asset identity");
        return i->second;
    }
public:
    explicit Catalogue(std::vector<Asset> assets):assets_(std::move(assets)){
        index_.reserve(assets_.size());
        for(size_t i=0;i<assets_.size();++i)
            if(!index_.emplace(assets_[i].key,i).second)
                throw std::invalid_argument("duplicate exact asset identity");
    }
    // DFS is iterative so a long import chain cannot consume the call stack.
    // Evaluate the entire reachable graph before returning any work.
    Plan plan(const std::vector<AssetKey>& roots, uint64_t byte_limit,size_t op_limit) const {
        if(!byte_limit || !op_limit)throw std::invalid_argument("zero budget");
        enum Mark : uint8_t { unseen, visiting, done };
        std::vector<Mark> marks(assets_.size(),unseen);
        std::vector<size_t> topo;
        std::vector<std::pair<size_t,size_t>> stack; // index, next dependency
        for(const auto& root:roots) {
            size_t n=resolve(root);
            if(marks[n]==done) continue;
            marks[n]=visiting;stack.emplace_back(n,0);
            while(!stack.empty()){
                auto& [id,next]=stack.back();
                const auto& a=assets_[id];
                if(a.bytes>byte_limit)throw std::invalid_argument("asset exceeds in-flight byte budget");
                if(next<a.deps.size()){
                    size_t dep=resolve(a.deps[next++]);
                    if(marks[dep]==visiting)throw std::invalid_argument("dependency cycle");
                    if(marks[dep]==unseen){marks[dep]=visiting;stack.emplace_back(dep,0);}
                }else{marks[id]=done;topo.push_back(id);stack.pop_back();}
            }
        }
        Plan out;out.unique_assets=topo.size();
        // Complete every earlier batch before submitting the next. Conservative,
        // deterministic and dependency-safe; a measured asynchronous executor
        // can later pipeline it without changing graph semantics.
        std::vector<size_t> batch_id(assets_.size(),std::numeric_limits<size_t>::max());
        for(const size_t id:topo){
            const auto& a=assets_[id];
            bool new_batch=out.batches.empty();
            if(!new_batch){
                auto& b=out.batches.back();
                new_batch=b.keys.size()>=op_limit || a.bytes>byte_limit-b.bytes;
                if(!new_batch)for(const auto& dep:a.deps)
                    if(batch_id[resolve(dep)]==out.batches.size()-1){new_batch=true;break;}
            }
            if(new_batch)out.batches.emplace_back();
            auto& b=out.batches.back();
            b.keys.push_back(a.key); b.bytes+=a.bytes;batch_id[id]=out.batches.size()-1;
        }
        return out;
    }
};
// Work completions are generation-scoped: a stale request or one cancelled
// after submission cannot be published into a newer catalogue/snapshot.
// This gate is not a thread-safe executor; call it on the owning serial queue.
class GenerationGate {
    uint64_t generation_=1;
public:
    uint64_t token() const noexcept {return generation_;}
    void invalidate(){if(generation_==std::numeric_limits<uint64_t>::max())throw std::overflow_error("generation exhausted");++generation_;}
    bool accepts(uint64_t token) const noexcept{return token==generation_;}
};
}
