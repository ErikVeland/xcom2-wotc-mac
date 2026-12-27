#pragma once
// Exact package-root anchors across standalone and merged physical packages.
// No FName case normalization, guessed winner, or mod precedence.
#include "wotc_cross_package.hpp"
namespace xcom_native {
struct OwnerAnchor{size_t source;int32_t root;};
struct OwnerCandidate{size_t source;int32_t root,reference;ClassMatch match;};
struct OwnerResult{ImportKind kind;std::vector<OwnerCandidate> candidates;};
class FrontendOwners{
 std::vector<PackageSource> sources_;
 std::vector<std::unordered_map<std::string,uint32_t>> atoms_;
 std::unordered_map<ExactName,std::vector<OwnerAnchor>,ExactNameHash> roots_;
 static ExactName exact(const PackageMetadata& m,NameRef r){return {m.atoms.at(r.atom),r.instance};}
 static ClassSignature signature(const PackageMetadata& m,const Object& i){return {exact(m,i.classPackage),exact(m,i.className)};}
 static std::optional<std::vector<ExactName>> import_path(const PackageMetadata& m,int32_t r){
  std::vector<ExactName> result;
  while(r){
   if(r>0)return std::nullopt;
   require(result.size()<m.imports.size(),"import cycle");const auto& i=m.object(r);
   if(!i.outer&&signature(m,i)!=ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Package")})return std::nullopt;
   result.push_back(exact(m,i.name));r=i.outer;
  }
  std::reverse(result.begin(),result.end());return result;
 }
 static bool package_export(const PackageMetadata& m,const Object& e){
  if(e.outer||e.cls>=0)return false;
  auto p=import_path(m,e.cls);
  return p&&p->size()==2&&(*p)[0]==ExactName::ansi("Core")&&(*p)[1]==ExactName::ansi("Package")&&
    signature(m,m.object(e.cls))==ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Class")};
 }
 // A mixed path is admissible only if the positive outer chain reaches
 // an exact serialized top-level Core.Package export. This witnesses the
 // logical namespace, not proprietary linker ownership or load order.
 static std::optional<std::vector<ExactName>> mixed_import_path(const PackageMetadata& m,int32_t r){
  std::vector<ExactName> reverse;
  while(r<0){
   require(reverse.size()<m.imports.size(),"import outer cycle");
   const auto& i=m.object(r);reverse.push_back(exact(m,i.name));r=i.outer;
  }
  if(!r)return std::nullopt;
  for(size_t depth=0;r>0;++depth){
   require(depth<m.exports.size()&&depth<=128,"positive outer chain cap");
   const auto& e=m.object(r);reverse.push_back(exact(m,e.name));
   if(!e.outer){
    if(!package_export(m,e))return std::nullopt;
    std::reverse(reverse.begin(),reverse.end());return reverse;
   }
   r=e.outer; // negative continuation is unqualified
  }
  return std::nullopt;
 }
 std::optional<ClassSignature> export_class(const PackageSource& s,int32_t r)const{
  auto& m=s.metadata;auto cls=m.object(r).cls;
  if(!cls)return std::nullopt;
  auto& c=m.object(cls);
  if(cls<0){
   auto p=import_path(m,cls);
   if(p&&p->size()==2&&signature(m,c)==ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Class")})return ClassSignature{(*p)[0],(*p)[1]};
   return std::nullopt;
  }
  if(c.cls)return std::nullopt;
  if(!c.outer&&!s.alias.encoded.empty())return ClassSignature{s.alias,exact(m,c.name)};
  if(c.outer>0&&package_export(m,m.object(c.outer)))return ClassSignature{exact(m,m.object(c.outer).name),exact(m,c.name)};
  return std::nullopt;
 }
public:
 explicit FrontendOwners(std::vector<PackageSource> sources):sources_(std::move(sources)){
  require(sources_.size()<=64,"frontend owner package cap");
  atoms_.resize(sources_.size());
  std::unordered_set<AssetKey,AssetHash> seen;
  for(size_t i=0;i<sources_.size();++i){
   auto& s=sources_[i];auto& m=s.metadata;
   require(!s.identity.owner.empty()&&!s.identity.path.empty()&&!s.identity.revision.empty()&&seen.insert(s.identity).second,"physical owner witness");
   if(!s.alias.encoded.empty())roots_[s.alias].push_back({i,0});
   for(size_t j=0;j<m.exports.size();++j)if(package_export(m,m.exports[j]))
     roots_[exact(m,m.exports[j].name)].push_back({i,int32_t(j+1)});
   for(size_t j=0;j<m.atoms.size();++j)require(atoms_[i].emplace(m.atoms[j],uint32_t(j)).second,"atom conflict");
  }
 }
 const PackageSource& source(size_t i)const{return sources_.at(i);}
 OwnerResult query(size_t i,int32_t r,bool permitMixed=false)const{
  const auto& m=source(i).metadata;require(r<0,"not import");
  auto path=import_path(m,r);if(!path&&permitMixed)path=mixed_import_path(m,r);
  if(!path)return {ImportKind::unsupportedOuter,{}};
  require(!path->empty(),"empty path");
  if(path->size()==1)return {ImportKind::packageRoot,{}};
  auto it=roots_.find(path->front());if(it==roots_.end())return {ImportKind::noPackage,{}};
  OwnerResult out{ImportKind::noPath,{}};auto expected=signature(m,m.object(r));
  for(const auto& anchor:it->second){
   const auto& s=source(anchor.source);std::vector<int32_t> current{anchor.root};
   for(size_t j=1;j<path->size();++j){
    auto atom=atoms_[anchor.source].find((*path)[j].encoded);if(atom==atoms_[anchor.source].end()){current.clear();break;}
    std::vector<int32_t> next;
    for(auto p:current)for(auto q:s.metadata.candidates(p,{atom->second,(*path)[j].instance}))if(q>0){
     require(next.size()<s.metadata.exports.size(),"owner fanout");next.push_back(q);
    }
    current=std::move(next);if(current.empty())break;
   }
   for(auto p:current){
    auto actual=export_class(s,p);out.kind=ImportKind::candidates;
    out.candidates.push_back({anchor.source,anchor.root,p,!actual?ClassMatch::unverified:*actual==expected?ClassMatch::exact:ClassMatch::different});
    require(out.candidates.size()<=16384,"owner candidate cap");
   }
  }
  return out;
 }
};
}
