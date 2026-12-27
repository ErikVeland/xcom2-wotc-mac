#pragma once
// Exact-byte cross-package candidate lookup, NOT UE3's authoritative linker.
// Package aliases and order are supplied by the caller; no guessed winner.
#include "wotc_metadata.hpp"
#include "stream_plan.hpp"
#include <optional>
#include <unordered_set>

namespace xcom_native {
struct ExactName {
    std::string encoded;
    int32_t instance=0;
    static ExactName ansi(std::string name,int32_t i=0){return {std::string(1,char(1))+name,i};}
    bool operator==(const ExactName&)const=default;
};
struct ExactNameHash {
    size_t operator()(const ExactName& n)const noexcept{
        size_t h=std::hash<std::string>{}(n.encoded);
        return h^(size_t(n.instance)+0x9e3779b9u+(h<<6)+(h>>2));
    }
};
struct ClassSignature {
    ExactName package,name;
    bool operator==(const ClassSignature&)const=default;
};
struct PackageSource {
    AssetKey identity;
    ExactName alias;
    PackageMetadata metadata;
};
enum class ClassMatch {exact,different,unverified};
enum class ImportKind {packageRoot,unsupportedOuter,noPackage,noPath,candidates};
struct CrossCandidate {size_t source;int32_t reference;ClassMatch classMatch;bool operator==(const CrossCandidate&)const=default;};
struct ImportCandidates {ImportKind kind;std::vector<CrossCandidate> matches;};

class CrossPackageIndex {
    std::vector<PackageSource> sources_;
    std::vector<std::unordered_map<std::string,uint32_t>> atoms_;
    std::unordered_map<ExactName,std::vector<size_t>,ExactNameHash> packages_;
    static ExactName exact(const PackageMetadata& m,NameRef n){
        require(n.atom<m.atoms.size()&&n.instance>=0,"bad exact name");
        return {m.atoms[n.atom],n.instance};
    }
    static ClassSignature importClass(const PackageMetadata& m,const Object& o){
        return {exact(m,o.classPackage),exact(m,o.className)};
    }
    static bool isPackageRoot(const PackageMetadata& m,int32_t r){
        if(r>=0)return false;
        const auto& o=m.object(r);
        return o.outer==0&&importClass(m,o)==ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Package")};
    }
    static std::optional<std::vector<ExactName>> pathOfImport(const PackageMetadata& m,int32_t r){
        require(r<0,"expected an import");
        std::vector<ExactName> reverse;
        for(size_t steps=0;r!=0;++steps){
            require(steps<m.imports.size(),"import outer cycle");
            if(r>0)return std::nullopt;
            const auto& o=m.object(r);
            reverse.push_back(exact(m,o.name));
            if(o.outer==0&&!isPackageRoot(m,r))return std::nullopt;
            r=o.outer;
        }
        std::reverse(reverse.begin(),reverse.end());
        return reverse;
    }
    std::optional<ClassSignature> exportClass(const PackageSource& source,int32_t r)const{
        const auto& m=source.metadata;
        auto cls=m.object(r).cls;
        // Null ClassIndex convention needs engine qualification: do not infer
        // the class package from a null reference alone.
        if(cls==0)return std::nullopt;
        const auto& o=m.object(cls);
        if(cls<0){
            auto p=pathOfImport(m,cls);
            // A direct import from a package is the bounded supported case.
            if(!p||p->size()!=2||importClass(m,o)!=ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Class")})return std::nullopt;
            return ClassSignature{(*p)[0],(*p)[1]};
        }
        // A top-level locally exported class has the owning package identity.
        // Nested/forced class exports and a non-null metaclass remain unknown.
        if(o.outer!=0||o.cls!=0)return std::nullopt;
        return ClassSignature{source.alias,exact(m,o.name)};
    }
public:
    explicit CrossPackageIndex(std::vector<PackageSource> sources):sources_(std::move(sources)){
        std::unordered_set<AssetKey,AssetHash> identities;
        atoms_.resize(sources_.size());
        for(size_t i=0;i<sources_.size();++i){
            auto& s=sources_[i];const auto& m=s.metadata;
            require(!s.identity.owner.empty()&&!s.identity.path.empty()&&!s.identity.revision.empty()
                    &&!s.alias.encoded.empty()&&s.alias.instance>=0,"missing source identity");
            require(identities.insert(s.identity).second,"duplicate package identity");
            packages_[s.alias].push_back(i);
            auto& index=atoms_[i];index.reserve(m.atoms.size());
            for(size_t j=0;j<m.atoms.size();++j)
                require(index.emplace(m.atoms[j],uint32_t(j)).second,"duplicate intern atom");
        }
    }
    const PackageSource& source(size_t i)const{return sources_.at(i);}
    ImportCandidates query(size_t sourceIndex,int32_t importRef)const{
        const auto& s=source(sourceIndex);const auto& m=s.metadata;
        require(importRef<0,"not an import");
        const auto& entry=m.object(importRef);
        auto path=pathOfImport(m,importRef);
        if(!path)return {ImportKind::unsupportedOuter,{}};
        if(path->size()==1)return {ImportKind::packageRoot,{}};
        auto found=packages_.find(path->front());
        if(found==packages_.end())return {ImportKind::noPackage,{}};
        std::vector<CrossCandidate> result;
        auto expected=importClass(m,entry);
        for(size_t i:found->second){
            const auto& target=sources_[i];
            const auto& atoms=atoms_[i];
            std::vector<NameRef> local;local.reserve(path->size()-1);
            for(size_t j=1;j<path->size();++j){
                const auto& n=(*path)[j];
                auto a=atoms.find(n.encoded);
                if(a==atoms.end())break;
                local.push_back({a->second,n.instance});
            }
            if(local.size()!=path->size()-1)continue;
            // Traverse only positive export children starting from the local
            // package root. Imported objects are references, not definitions.
            std::vector<int32_t> current{0};
            for(auto n:local){
                std::vector<int32_t> next;
                for(auto outer:current){
                    for(auto r:target.metadata.candidates(outer,n))if(r>0){
                        require(next.size()<target.metadata.exports.size(),"export path fanout");
                        next.push_back(r);
                    }
                }
                current=std::move(next);
                if(current.empty())break;
            }
            for(auto r:current){
                auto cls=exportClass(target,r);
                result.push_back({i,r,!cls?ClassMatch::unverified:(*cls==expected?ClassMatch::exact:ClassMatch::different)});
            }
        }
        return {result.empty()?ImportKind::noPath:ImportKind::candidates,std::move(result)};
    }
};
}
