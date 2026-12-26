#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
using Names=std::vector<std::u16string>;
using Clock=std::chrono::steady_clock;
struct Result { Names names; std::uint64_t copyElements=0; };
static std::u16string name(std::size_t i) {
    auto n=std::to_string(i);
    std::u16string s=u"Fixture/Resource/Generated/Archetype_";
    for(char c:n)s.push_back(static_cast<char16_t>(c));
    return s;
}
static void callback(Names& out,std::size_t i){out.push_back(name(i));}
static Result run(bool ownership,std::size_t n) {
    Result r;
    for(std::size_t i=0;i<n;++i){
        Names args;
        if(ownership) args.swap(r.names);
        else {r.copyElements+=r.names.size(); args=r.names;}
        callback(args,i);
        if(ownership) r.names.swap(args);
        else {r.copyElements+=args.size(); r.names=args;}
    }
    return r;
}
int main(){
    for(auto n:{std::size_t(0),std::size_t(1),std::size_t(200),std::size_t(3000)}){
        auto start=Clock::now(); auto slow=run(false,n);
        auto mid=Clock::now(); auto fast=run(true,n); auto end=Clock::now();
        assert(slow.names==fast.names);assert(slow.names.size()==n);
        assert(slow.copyElements==n*n);assert(fast.copyElements==0);
        std::cout<<n<<" callbacks, "<<slow.copyElements<<" copied entries vs "<<fast.copyElements
                 <<", copy-ms="<<std::chrono::duration<double,std::milli>(mid-start).count()
                 <<", swap-ms="<<std::chrono::duration<double,std::milli>(end-mid).count()<<"\n";
    }
}
