#pragma once
// Independent, bounded metadata reader for observed WotC 845/120 headers.
// No payload deserialization, case folding or guessed cross-package winner.
#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
namespace xcom_native {
inline void require(bool ok,const char* why){if(!ok)throw std::invalid_argument(why);}
struct Cursor {
    std::span<const uint8_t> b; size_t p=0;
    void need(size_t n) const {require(p<=b.size()&&n<=b.size()-p,"truncated metadata");}
    uint32_t u32(){need(4);uint32_t n=0;for(int i=0;i<4;++i)n|=uint32_t(b[p++])<<(8*i);return n;}
    int32_t i32(){return std::bit_cast<int32_t>(u32());}
    void skip(size_t n){need(n);p+=n;}
    std::string name(size_t cap){
        const auto units=i32(); require(units!=0&&units!=INT32_MIN,"bad string count");
        const size_t count=size_t(units<0?-int64_t(units):units), width=units<0?2u:1u;
        require(count<=cap,"name too long");need(count*width);
        for(size_t j=0;j<width;++j)require(b[p+count*width-width+j]==0,"missing terminator");
        // Keep encoding and exact bytes, excluding terminator. No ANSI/Unicode
        // equivalence is asserted until the engine name contract is known.
        std::string raw(1,char(width));raw.append(reinterpret_cast<const char*>(b.data()+p),(count-1)*width);
        p+=count*width;return raw;
    }
};
struct NameRef{uint32_t atom;int32_t instance;bool operator==(const NameRef&)const=default;};
struct Object{int32_t outer; NameRef name; int32_t cls=0,super=0,archetype=0;uint32_t size=0,offset=0; NameRef classPackage{},className{};};
struct ChildKey {int32_t outer;NameRef name;bool operator==(const ChildKey&) const=default;};
struct ChildHash {size_t operator()(const ChildKey& k)const noexcept {
    size_t h=std::hash<int32_t>{}(k.outer);h^=size_t(k.name.atom)+0x9e3779b9+(h<<6)+(h>>2);
    h^=size_t(k.name.instance)+0x9e3779b9+(h<<6)+(h>>2);return h;
}};
struct PackageMetadata {
    uint32_t headerSize=0,flags=0,generationValues=0;size_t ranges=0;
    std::vector<std::string> atoms;
    std::vector<uint32_t> nameTable;
    std::vector<Object> imports,exports;
    std::unordered_map<ChildKey,std::vector<int32_t>,ChildHash> children;
    size_t maxOuterDepth=0,ambiguousKeys=0;
    const Object& object(int32_t ref)const{
        require(ref!=0&&int64_t(ref)>=-int64_t(imports.size())&&int64_t(ref)<=int64_t(exports.size()),"reference out of range");
        return ref<0?imports[size_t(-int64_t(ref)-1)]:exports[size_t(ref-1)];
    }
    const std::vector<int32_t>& candidates(int32_t outer,NameRef name)const {
        static const std::vector<int32_t> none;
        auto i=children.find({outer,name});return i==children.end()?none:i->second;
    }
    // Exact local name paths only. Preserve every candidate rather than
    // choosing the first or last. Bounded fanout fails closed.
    std::vector<int32_t> path(std::span<const NameRef> parts)const{
        std::vector<int32_t> current{0};
        for(auto name:parts){
            std::vector<int32_t> next;
            for(auto outer:current){const auto& c=candidates(outer,name);
                require(c.size()<=imports.size()+exports.size()-next.size(),"path fanout");
                next.insert(next.end(),c.begin(),c.end());
            }
            current=std::move(next);if(current.empty())break;
        }return current;
    }
};
inline PackageMetadata read_wotc_header(std::span<const uint8_t> b,uint64_t rawExtent){
    constexpr size_t cap=16*1024*1024;
    require(b.size()>=32&&b.size()<=cap&&b.size()<=rawExtent,"header cap");
    Cursor c{b};require(c.u32()==0x9e2a83c1&&c.u32()==(120u<<16|845u),"unsupported package");
    PackageMetadata m;m.headerSize=c.u32();require(m.headerSize==b.size(),"header size");
    (void)c.name(1024);m.flags=c.u32();
    int32_t nn=c.i32(),no=c.i32(),ne=c.i32(),eo=c.i32(),ni=c.i32(),io=c.i32(),dep=c.i32();
    int32_t guid=c.i32(),ig=c.i32(),eg=c.i32(),thumb=c.i32();
    require(nn>0&&nn<=100000&&ni>0&&ni<=10000&&ne>0&&ne<=200000,"count cap");
    require(no>=0&&size_t(no)>=c.p&&no<io&&io<eo&&eo<dep&&size_t(dep)<=b.size()&&guid==int32_t(b.size())&&ig==0&&eg==0&&thumb==0,"unsupported table layout");
    require(int64_t(io)+28LL*ni==eo&&int64_t(eo)+68LL*ne<=dep&&int64_t(dep)+4LL*ne==int64_t(b.size()),"table extent");
    Cursor names{b.subspan(no,io-no)};
    std::unordered_map<std::string,uint32_t> intern;intern.reserve(nn);m.nameTable.reserve(nn);
    for(int i=0;i<nn;++i){
        auto raw=names.name(1025);names.skip(8);
        auto [it,added]=intern.try_emplace(raw,uint32_t(m.atoms.size()));
        if(added)m.atoms.push_back(std::move(raw));
        m.nameTable.push_back(it->second);
    }
    require(names.p==names.b.size(),"name extent");
    auto nr=[&m](Cursor& q){int32_t n=q.i32(),i=q.i32();require(n>=0&&size_t(n)<m.nameTable.size()&&i>=0,"bad FName reference");return NameRef{m.nameTable[n],i};};
    auto ref=[&](Cursor& q){auto r=q.i32();require(r>=-ni&&r<=ne,"bad object reference");return r;};
    Cursor imports{b.subspan(io,eo-io)};m.imports.reserve(ni);
    for(int i=0;i<ni;++i){auto cp=nr(imports),cn=nr(imports);auto outer=ref(imports);auto name=nr(imports);Object entry{outer,name};entry.classPackage=cp;entry.className=cn;m.imports.push_back(entry);}
    require(imports.p==imports.b.size(),"import extent");
    Cursor exports{b.subspan(eo,dep-eo)};m.exports.reserve(ne);
    std::vector<std::pair<uint64_t,uint64_t>> ranges;ranges.reserve(ne);
    for(int i=0;i<ne;++i){
        auto cls=ref(exports),super=ref(exports),outer=ref(exports);auto name=nr(exports);auto arch=ref(exports);
        exports.skip(8);int32_t size=exports.i32(),offset=exports.i32();exports.skip(4);int32_t net=exports.i32();
        require(size>=0&&offset>=0&&net>=0&&net<=1024,"bad export extent/count");
        exports.skip(20+size_t(net)*4);m.generationValues+=net;
        if(size){require(uint64_t(offset)>=b.size()&&uint64_t(offset)+size<=rawExtent,"payload range");ranges.emplace_back(offset,uint64_t(offset)+size);}
        m.exports.push_back({outer,name,cls,super,arch,uint32_t(size),uint32_t(offset)});
    }
    require(exports.p==exports.b.size(),"export extent");
    Cursor dependencies{b.subspan(dep)};for(int i=0;i<ne;++i)require(dependencies.u32()==0,"unsupported nonempty dependency");
    require(dependencies.p==dependencies.b.size(),"dependency extent");
    std::sort(ranges.begin(),ranges.end());
    for(size_t i=1;i<ranges.size();++i)require(ranges[i-1].second<=ranges[i].first,"overlapping payload");
    m.ranges=ranges.size();
    // Linear-time iterative outer graph validation; never recurse on a package.
    const size_t n=size_t(ni)+ne;
    auto index=[ni](int32_t ref){return ref<0?size_t(-int64_t(ref)-1):size_t(ni+ref-1);};
    auto reference=[ni](size_t i){return i<size_t(ni)?-int32_t(i+1):int32_t(i-ni+1);};
    std::vector<uint8_t> state(n);std::vector<size_t> depth(n),stack;
    m.children.reserve(n);
    for(size_t i=0;i<n;++i){
        auto r=reference(i);const auto& o=m.object(r);m.children[{o.outer,o.name}].push_back(r);
        if(state[i]==2)continue;
        int32_t q=r;stack.clear();
        while(q&&state[index(q)]==0){size_t ix=index(q);state[ix]=1;stack.push_back(ix);q=m.object(q).outer;}
        require(!q||state[index(q)]==2,"outer cycle");
        size_t d=q?depth[index(q)]:0;
        while(!stack.empty()){auto ix=stack.back();stack.pop_back();depth[ix]=++d;state[ix]=2;m.maxOuterDepth=std::max(m.maxOuterDepth,d);}
    }
    for(const auto& [key,values]:m.children)if(values.size()>1)++m.ambiguousKeys;
    return m;
}
}
