#include "../src/wotc_metadata.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <iterator>
using namespace xcom_native;
void u32(std::vector<uint8_t>& b,uint32_t v){for(int i=0;i<4;++i)b.push_back(uint8_t(v>>(8*i)));}
void set(std::vector<uint8_t>& b,size_t p,uint32_t v){for(int i=0;i<4;++i)b[p+i]=uint8_t(v>>(8*i));}
void name(std::vector<uint8_t>& b,std::string s){u32(b,uint32_t(s.size()+1));b.insert(b.end(),s.begin(),s.end());b.push_back(0);}
std::vector<uint8_t> fixture(){
    std::vector<uint8_t>b;u32(b,0x9e2a83c1);u32(b,(120u<<16)|845);u32(b,0);name(b,"P");size_t summary=b.size();for(int i=0;i<12;++i)u32(b,0);
    auto no=b.size();
    for(auto s:{"Root","Leaf","Leaf"}){name(b,s);u32(b,0);u32(b,0);}
    auto io=b.size();for(int i=0;i<7;++i)u32(b,0);
    auto eo=b.size();
    // Same encoded leaf and instance through two distinct name-table entries.
    for(unsigned i=0;i<2;++i){
        u32(b,0);u32(b,0);u32(b,uint32_t(-1));u32(b,1+i);u32(b,0);u32(b,0);
        u32(b,0);u32(b,0);u32(b,4);u32(b,0);u32(b,0);u32(b,i);
        for(int j=0;j<5+int(i);++j)u32(b,0);
    }
    auto dep=b.size();u32(b,0);u32(b,0);auto h=b.size();
    set(b,8,h);uint32_t f[]={0,3,uint32_t(no),2,uint32_t(eo),1,uint32_t(io),uint32_t(dep),uint32_t(h),0,0,0};
    for(int i=0;i<12;++i)set(b,summary+4*i,f[i]);
    set(b,eo+36,h);set(b,eo+68+36,h+4);
    return b;
}
template<class F> void rejects(F f){try{f();assert(false);}catch(const std::invalid_argument&){}}
int main(int argc,char** argv){
    if(argc==2){
        uint64_t raw=std::stoull(argv[1]);std::vector<uint8_t>b;
        constexpr size_t cap=16*1024*1024;char chunk[8192];
        while(std::cin){std::cin.read(chunk,sizeof chunk);auto n=std::cin.gcount();require(b.size()+size_t(n)<=cap,"input cap");b.insert(b.end(),chunk,chunk+n);}
        auto start=std::chrono::steady_clock::now();auto m=read_wotc_header(b,raw);
        size_t checked=0;for(const auto& [key,refs]:m.children){auto& found=m.candidates(key.outer,key.name);require(found==refs,"index mismatch");for(auto r:refs){auto &o=m.object(r);require(o.outer==key.outer&&o.name==key.name,"candidate mismatch");++checked;}}
        require(checked==m.imports.size()+m.exports.size(),"candidate count");
        std::cout<<"{\"names\":"<<m.nameTable.size()<<",\"exactAtoms\":"<<m.atoms.size()<<",\"imports\":"<<m.imports.size()<<",\"exports\":"<<m.exports.size()<<",\"ranges\":"<<m.ranges<<",\"generationValues\":"<<m.generationValues<<",\"outerDepth\":"<<m.maxOuterDepth<<",\"ambiguousKeys\":"<<m.ambiguousKeys<<",\"indexedCandidates\":"<<checked<<",\"ms\":"<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<"}\n";return 0;
    }
    auto b=fixture();auto m=read_wotc_header(b,b.size()+8);
    assert(m.imports.size()==1&&m.exports.size()==2&&m.atoms.size()==2&&m.ranges==2&&m.generationValues==1);
    assert(m.maxOuterDepth==2&&m.ambiguousKeys==1);
    assert(m.imports[0].classPackage==m.imports[0].name&&m.imports[0].className==m.imports[0].name);
    NameRef p[]={m.imports[0].name,m.exports[0].name};assert(m.path(p)==std::vector<int32_t>({1,2}));
    for(size_t k=0;k<b.size();++k)rejects([&]{read_wotc_header(std::span(b).first(k),b.size()+8);});
    size_t summary=18; // magic, versions, header size, length, "P\\0"
    auto get=[&](size_t p){Cursor c{b,p};return c.u32();};
    size_t eo=get(summary+16),io=get(summary+24),dep=get(summary+28);
    auto bad=b;set(bad,io+16,uint32_t(-1));rejects([&]{read_wotc_header(bad,b.size()+8);});
    bad=b;set(bad,eo+12,99);rejects([&]{read_wotc_header(bad,b.size()+8);});
    bad=b;set(bad,eo+68+36,b.size()+1);rejects([&]{read_wotc_header(bad,b.size()+8);});
    bad=b;set(bad,dep,1);rejects([&]{read_wotc_header(bad,b.size()+8);});
    std::cout<<"PASS exact-name interning, local path, ambiguous candidates, invalid/truncated fields, outer cycle, payload overlap\n";
}
