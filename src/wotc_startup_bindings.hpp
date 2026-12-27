#pragma once
// Original exact, bounded class/function/state binding across qualified
// standalone script packages. No guessed import winners or native symbols.
#include "wotc_frontend_defaults.hpp"
#include "wotc_cross_package.hpp"
#include <functional>
#include <set>
namespace xcom_native {
struct ScriptRef {size_t source=0;int32_t object=0;bool operator==(const ScriptRef&)const=default;};
struct ScriptRefLess{bool operator()(const ScriptRef&a,const ScriptRef&b)const{return a.source==b.source?a.object<b.object:a.source<b.source;}};
struct ScriptPackage{
 std::string exactAlias;PackageMetadata meta;
 std::function<std::vector<uint8_t>(int32_t)> read;
};
class ScriptBindings {
 std::vector<ScriptPackage> packages_;
 static ExactName exact(const PackageMetadata& m,NameRef n){return {m.atoms.at(n.atom),n.instance};}
 static ClassSignature signature(const PackageMetadata&m,const Object&i){return {exact(m,i.classPackage),exact(m,i.className)};}
 static std::optional<std::vector<ExactName>> import_path(const PackageMetadata&m,int32_t r){
  std::vector<ExactName> path;
  while(r<0){require(path.size()<64,"script import cap");const auto& i=m.object(r);
   if(!i.outer&&signature(m,i)!=ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Package")})return std::nullopt;
   path.push_back(exact(m,i.name));r=i.outer;
  }
  if(r)return std::nullopt;std::reverse(path.begin(),path.end());return path;
 }
 static std::optional<NameRef> local(const PackageMetadata&m,const ExactName& n){
  for(size_t j=0;j<m.atoms.size();++j)if(m.atoms[j]==n.encoded)return NameRef{uint32_t(j),n.instance};
  return std::nullopt;
 }
 std::optional<ClassSignature> exported_kind(ScriptRef r)const{
  const auto&m=package(r.source).meta;auto& e=m.object(r.object);
  if(!e.cls){
   // A null class index is only accepted as Core.Class when the actual
   // serialized class header and default reference independently validate.
   if(e.outer)return std::nullopt;
   try{(void)class_default_ref(m,r.object,payload(r));}catch(const std::exception&){return std::nullopt;}
   return ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Class")};
  }
  if(e.cls<0){
   auto p=import_path(m,e.cls);
   if(p&&p->size()==2&&signature(m,m.object(e.cls))==ClassSignature{ExactName::ansi("Core"),ExactName::ansi("Class")})
    return ClassSignature{(*p)[0],(*p)[1]};
  }
  return std::nullopt;
 }
public:
 explicit ScriptBindings(std::vector<ScriptPackage> p):packages_(std::move(p)){
  require(packages_.size()<=8&&!packages_.empty(),"script package cap");
  std::set<std::string> names;
  for(auto& s:packages_)require(!s.exactAlias.empty()&&s.read&&names.insert(s.exactAlias).second,"script package identity");
 }
 const ScriptPackage& package(size_t i)const{return packages_.at(i);}
 const Object& object(ScriptRef r)const{return package(r.source).meta.object(r.object);}
 std::vector<uint8_t> payload(ScriptRef r)const{
  require(r.object>0&&object(r).size<=65536,"script payload scope");
  auto b=package(r.source).read(r.object);require(b.size()==object(r).size,"script payload witness");return b;
 }
 std::string name(ScriptRef r)const{return object_name(package(r.source).meta,r.object);}
 std::string qualified(ScriptRef r)const{
  std::vector<std::string> parts;auto original=r.source;
  for(size_t depth=0;r.object;++depth){require(depth<64,"qualified path cap");parts.push_back(name(r));r.object=object(r).outer;}
  std::string out=package(original).exactAlias;for(auto i=parts.rbegin();i!=parts.rend();++i)out+="."+*i;return out;
 }
 bool is_kind(ScriptRef r,const char* kind)const{
  auto k=exported_kind(r);
  return k&&*k==ClassSignature{ExactName::ansi("Core"),ExactName::ansi(kind)};
 }
 std::optional<ScriptRef> resolve(size_t source,int32_t objectRef)const{
  if(!objectRef)return std::nullopt;
  const auto&m=package(source).meta;
  if(objectRef>0){m.object(objectRef);return ScriptRef{source,objectRef};}
  auto p=import_path(m,objectRef);if(!p||p->size()<2)return std::nullopt;
  auto want=signature(m,m.object(objectRef));std::vector<ScriptRef> matches;
  for(size_t i=0;i<packages_.size();++i){
   const auto&s=package(i);if(ExactName::ansi(s.exactAlias)!=p->front())continue;
   std::vector<int32_t> current{0};
   for(size_t k=1;k<p->size();++k){
    auto n=local(s.meta,(*p)[k]);if(!n){current.clear();break;}
    std::vector<int32_t> next;
    for(auto parent:current)for(auto r:s.meta.candidates(parent,*n))if(r>0){require(next.size()<256,"script path fanout");next.push_back(r);}
    current=std::move(next);if(current.empty())break;
   }
   for(auto r:current){ScriptRef target{i,r};auto k=exported_kind(target);if(k&&*k==want)matches.push_back(target);}
  }
  if(matches.size()!=1)return std::nullopt;return matches.front();
 }
 std::optional<ScriptRef> root_class(size_t source,const std::string& name)const{
  auto& m=package(source).meta;auto n=local(m,ExactName::ansi(name));if(!n)return std::nullopt;
  std::vector<ScriptRef> result;for(auto r:m.candidates(0,*n))if(r>0&&is_kind({source,r},"Class"))result.push_back({source,r});
  if(result.size()!=1)return std::nullopt;return result.front();
 }
 std::optional<ScriptRef> child(ScriptRef parent,const ExactName& name,const char* kind)const{
  auto& m=package(parent.source).meta;auto n=local(m,name);if(!n)return std::nullopt;
  auto ids=m.candidates(parent.object,*n);std::vector<ScriptRef> candidates;
  for(auto r:ids)if(r>0)candidates.push_back({parent.source,r});
  // Existing same-name objects with wrong/ambiguous type are blockers,
  // not a reason to silently search a superclass.
  if(candidates.empty())return std::nullopt;
  require(candidates.size()==1&&is_kind(candidates[0],kind),"ambiguous or unqualified member");
  return candidates[0];
 }
 std::optional<ScriptRef> super(ScriptRef r)const{
  auto s=object(r).super;if(!s)return std::nullopt;
  auto target=resolve(r.source,s);require(target.has_value(),"unresolved exact superclass/state/method import");
  return target;
 }
 std::optional<ScriptRef> method(ScriptRef cls,std::optional<ScriptRef> state,const ExactName& methodName)const{
  std::set<ScriptRef,ScriptRefLess> visited;
  auto search=[&](ScriptRef current,const char* kind)->std::optional<ScriptRef>{
   for(size_t depth=0;;++depth){
    require(depth<64&&visited.insert(current).second&&is_kind(current,kind),"qualified inheritance chain");
    if(auto x=child(current,methodName,"Function"))return x;
    auto s=super(current);if(!s)return std::nullopt;current=*s;
   }
  };
  if(state)if(auto x=search(*state,"State"))return x;
  return search(cls,"Class");
 }
};
}
