#include "../src/wotc_cross_package.hpp"
#include <chrono>
#include <iostream>
using namespace xcom_native;
int main(){
    try{
        const char* aliases[]={"Core","Engine","XComGame"};
        const char* digests[]={
            "f28218979f3989290128d2cf5d682aa96115229085575c195378f6a19e4af3a5",
            "1ac68eef3488ad457d0734acefd9ffab30721f80df0483c6a2598b6b4ca301bb",
            "88d799c0b22ade05a07c841ac45955cd4425d1346c857ccf1b82a98e42eec1ee"};
        auto read32=[](){uint8_t b[4];require(bool(std::cin.read(reinterpret_cast<char*>(b),4)),"short length");Cursor c{b};return c.u32();};
        std::vector<PackageSource> sources;
        double parseMS=0.;
        for(size_t i=0;i<3;++i){
            uint32_t raw=read32(),size=read32();require(size<=16*1024*1024&&raw>=size,"frame extent");
            std::vector<uint8_t> b(size);require(bool(std::cin.read(reinterpret_cast<char*>(b.data()),size)),"truncated frame");
            auto start=std::chrono::steady_clock::now();
            auto metadata=read_wotc_header(b,raw);
            parseMS+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            sources.push_back({{"installed-wotc",std::string(aliases[i])+".upk",digests[i]},ExactName::ansi(aliases[i]),std::move(metadata)});
        }
        require(std::cin.peek()==std::char_traits<char>::eof(),"excess input");
        auto start=std::chrono::steady_clock::now();
        CrossPackageIndex index(std::move(sources));
        std::vector<ImportCandidates> results;
        for(size_t i=0;i<3;++i)for(size_t n=0;n<index.source(i).metadata.imports.size();++n)
            results.push_back(index.query(i,-int32_t(n+1)));
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        // Local pipe only. Emit integer witness vectors so a structurally
        // independent oracle can compare every import and candidate.
        std::cout<<"{\"parseMS\":"<<parseMS<<",\"indexQueryMS\":"<<ms<<",\"rows\":[";
        for(size_t i=0;i<results.size();++i){
            if(i)std::cout<<',';
            const auto& r=results[i];std::cout<<'['<<int(r.kind)<<",[";
            for(size_t j=0;j<r.matches.size();++j){
                if(j)std::cout<<',';
                const auto& c=r.matches[j];
                std::cout<<'['<<c.source<<','<<c.reference<<','<<int(c.classMatch)<<']';
            }
            std::cout<<"]]";
        }
        std::cout<<"]}\n";return 0;
    }catch(const std::exception& e){std::cerr<<"rejected: "<<e.what()<<'\n';return 1;}
}
