#include "../src/wotc_cross_package.hpp"
#include <cassert>
#include <iostream>
using namespace xcom_native;
struct Builder {
    PackageMetadata m;
    NameRef n(std::string s,int instance=0,bool wide=false){
        std::string raw(1,wide?char(2):char(1));
        for(char ch:s){raw+=ch;if(wide)raw+='\0';}
        auto it=std::find(m.atoms.begin(),m.atoms.end(),raw);
        if(it==m.atoms.end()){m.atoms.push_back(raw);return {uint32_t(m.atoms.size()-1),instance};}
        return {uint32_t(it-m.atoms.begin()),instance};
    }
    int32_t imp(std::string name,int32_t outer,std::string cp,std::string cn,int instance=0,bool wide=false){
        Object o{};o.outer=outer;o.name=n(name,instance,wide);o.classPackage=n(cp);o.className=n(cn);m.imports.push_back(o);
        auto r=-int32_t(m.imports.size());m.children[{outer,o.name}].push_back(r);return r;
    }
    int32_t exp(std::string name,int32_t outer,int32_t cls,int instance=0,bool wide=false){
        Object o{};o.outer=outer;o.cls=cls;o.name=n(name,instance,wide);m.exports.push_back(o);
        auto r=int32_t(m.exports.size());m.children[{outer,o.name}].push_back(r);return r;
    }
};
PackageSource target(std::string owner,std::string revision,bool extra=false){
    Builder b;auto root=b.imp("Core",0,"Core","Package");auto cls=b.imp("ThingClass",root,"Core","Class");
    auto other=b.imp("OtherClass",root,"Core","Class");b.exp("Leaf",0,cls);
    if(extra){b.exp("Leaf",0,other);b.exp("Leaf",0,0);b.exp("leaf",0,cls);b.exp("Leaf",0,cls,1);b.exp("Leaf",0,cls,0,true);}
    return {{owner,"Core.upk",revision},ExactName::ansi("Core"),std::move(b.m)};
}
int main(){
    Builder s;auto root=s.imp("Core",0,"Core","Package");
    auto first=s.imp("Leaf",root,"Core","ThingClass");
    auto missing=s.imp("Missing",root,"Core","ThingClass");
    auto lower=s.imp("leaf",root,"Core","ThingClass");
    auto instance=s.imp("Leaf",root,"Core","ThingClass",1);
    auto wide=s.imp("Leaf",root,"Core","ThingClass",0,true);
    auto unknown=s.imp("Absent",0,"Core","Package");
    auto noPackage=s.imp("Leaf",unknown,"Core","ThingClass");
    auto unsupportedRoot=s.imp("Odd",0,"Core","Object");
    auto unsupported=s.imp("Leaf",unsupportedRoot,"Core","ThingClass");
    auto local=s.exp("Local",0,0);auto mixed=s.imp("Leaf",local,"Core","ThingClass");
    std::vector<PackageSource> sources;
    sources.push_back({{"requester","request.upk","r1"},ExactName::ansi("Requester"),std::move(s.m)});
    sources.push_back(target("mod-first","a",true));
    sources.push_back(target("base","b"));
    CrossPackageIndex index(std::move(sources));
    assert(index.query(0,root).kind==ImportKind::packageRoot);
    auto r=index.query(0,first);
    assert(r.kind==ImportKind::candidates&&r.matches.size()==4);
    assert(r.matches[0].source==1&&r.matches[0].reference==1&&r.matches[0].classMatch==ClassMatch::exact);
    assert(r.matches[1].classMatch==ClassMatch::different);
    assert(r.matches[2].classMatch==ClassMatch::unverified);
    assert(r.matches[3].source==2&&r.matches[3].classMatch==ClassMatch::exact);
    assert(index.query(0,missing).kind==ImportKind::noPath);
    assert(index.query(0,lower).matches.size()==1&&index.query(0,instance).matches.size()==1&&index.query(0,wide).matches.size()==1);
    assert(index.query(0,noPackage).kind==ImportKind::noPackage);
    assert(index.query(0,unsupported).kind==ImportKind::unsupportedOuter);
    assert(index.query(0,mixed).kind==ImportKind::unsupportedOuter);
    assert(index.source(1).identity.owner=="mod-first"&&index.source(2).identity.revision=="b");
    bool rejected=false;
    try{std::vector<PackageSource> duplicate;duplicate.push_back(target("same","same"));duplicate.push_back(target("same","same"));CrossPackageIndex x(std::move(duplicate));}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    std::cout<<"PASS ordered exact package candidates; class signature, instance, case, encoding, unsupported root, and duplicate identities\n";
}
