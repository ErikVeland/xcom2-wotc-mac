#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
struct Claim {std::string key;size_t mod;size_t item;bool operator==(const Claim&)const=default;};
static std::string fold(std::string s){for(char &c:s)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return s;}
using Claims=std::vector<Claim>;
struct Index {
    // Retain every candidate in supplied exact discovery order; a caller's
    // engine-verified resolution policy chooses winners, not this index.
    std::unordered_map<std::string,Claims> data;
    explicit Index(const Claims& in){data.reserve(in.size());for(auto&c:in)data[fold(c.key)].push_back(c);}
    Claims find(std::string key)const{auto i=data.find(fold(std::move(key)));return i==data.end()?Claims{}:i->second;}
};
static Claims scan(const Claims& in,std::string key) {
    Claims out; key=fold(std::move(key));
    for(auto&c:in)if(fold(c.key)==key)out.push_back(c);
    return out;
}
int main(){
    constexpr size_t mods=221,files=7897;
    Claims baseline;
    // Counts reflect the installed baseline; names and claims entirely original fixtures.
    for(size_t i=0;i<files;i++)baseline.push_back({"Pkg_"+std::to_string(i%7600),i%mods,i});
    baseline.push_back({"OverRide",2,files});baseline.push_back({"override",9,files+1});
    const auto t0=std::chrono::steady_clock::now();std::vector<Claims> expected;
    for(size_t i=0;i<12000;i++)expected.push_back(scan(baseline,"PKG_"+std::to_string(i%8500)));
    auto t1=std::chrono::steady_clock::now();
    Index idx(baseline);auto t2=std::chrono::steady_clock::now();
    for(size_t i=0;i<expected.size();i++)assert(idx.find("PKG_"+std::to_string(i%8500))==expected[i]);
    auto t3=std::chrono::steady_clock::now();
    assert(idx.find("override")==scan(baseline,"OVERRIDE"));assert(idx.find("override").size()==2);assert(idx.find("override")[0].mod==2);
    auto reordered=baseline;std::swap(reordered[reordered.size()-1],reordered[reordered.size()-2]);Index next(reordered);
    assert(next.find("override")[0].mod==9);assert(idx.find("override")[0].mod==2);
    reordered.pop_back();Index removed(reordered);assert(removed.find("override").size()==1);
    auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
    std::cout<<"PASS "<<mods<<" mods, "<<files<<" generated files, 12000 ordered candidate lookups, case aliases, precedence rebuild, removal\n";
    std::cout<<"scan-ms="<<ms(t0,t1)<<", index-build-ms="<<ms(t1,t2)<<", index-lookup-ms="<<ms(t2,t3)<<"\n";
}
