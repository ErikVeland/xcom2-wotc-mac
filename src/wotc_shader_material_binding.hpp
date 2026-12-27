#pragma once
// Exact original per-material static-key binding. A suffix must match a
// unique complete normalized cache key; no partial or nearest match.
#include "wotc_shader_cache.hpp"
namespace xcom_native {
inline std::string normalize_shader_key(const PackageMetadata&m,std::span<const uint8_t>bytes){
 Cursor c{bytes};(void)shader_guid(c);std::string key(reinterpret_cast<const char*>(bytes.data()),16);
 auto raw=[&](size_t p,size_t n){key.append(reinterpret_cast<const char*>(bytes.data()+p),n);};
 const std::array<uint32_t,4>width{32,44,29,32};
 for(size_t i=0;i<4;++i){auto start=c.p;auto n=c.u32();require(n<=1024,"material static key count");raw(start,4);
  for(uint32_t j=0;j<n;++j){auto name=resource_name(m,c);auto&atom=m.atoms.at(name.atom);
   auto append32=[&](uint32_t u){for(int k=0;k<4;++k)key+=char(u>>(8*k));};
   append32(uint32_t(atom.size()));key+=atom;append32(uint32_t(name.instance));c.need(width[i]-8);raw(c.p,width[i]-8);c.skip(width[i]-8);}
 }
 require(c.p==bytes.size(),"material static key endpoint");return key;
}
class ShaderKeyMatcher{
 std::map<std::string,std::vector<const ShaderMapCandidate*>> keys_;
 std::set<size_t>lengths_;
public:
 ShaderKeyMatcher(const PackageMetadata&cacheMeta,const MaterialShaderDirectory&d){
  for(auto&[guid,m]:d.maps){
   auto k=normalize_shader_key(cacheMeta,m.staticKey);keys_[std::move(k)].push_back(&m);lengths_.insert(m.staticKey.size());
  }
 }
 std::vector<const ShaderMapCandidate*> exact(const PackageMetadata&m,std::span<const uint8_t>bytes)const{
  try{auto key=normalize_shader_key(m,bytes);auto i=keys_.find(key);return i==keys_.end()?std::vector<const ShaderMapCandidate*>{}:i->second;}catch(const std::invalid_argument&){return {};}
 }
 std::vector<const ShaderMapCandidate*> staticSuffix(const PackageMetadata&m,std::span<const uint8_t>nativeTail)const{
  std::vector<const ShaderMapCandidate*>result;
  for(auto n:lengths_)if(n<=nativeTail.size()){
   auto matched=exact(m,nativeTail.last(n));result.insert(result.end(),matched.begin(),matched.end());
  }return result;
 }
};
struct ActualMaterialVariant{int32_t ref=0,parent=0;bool isMaster=false,hasStaticResource=false;size_t candidates=0;const ShaderMapCandidate* compiled=nullptr;};
inline ActualMaterialVariant bind_actual_material_variant(const PackageMetadata&m,int32_t ref,std::span<const uint8_t>bytes,const ShaderKeyMatcher&matcher){
 auto kind=resource_kind(m,ref);require(ref>0&&(kind=="Material"||kind=="MaterialInstanceConstant")&&bytes.size()==m.object(ref).size,"material permutation input identity");
 ActualMaterialVariant out;out.ref=ref;out.isMaster=kind=="Material";Cursor c{bytes,4};
 for(auto t:resource_tags(m,c)){
  if(t.field=="Parent")out.parent=object_tag(m,t);
  if(t.field=="bHasStaticPermutationResource"){require(t.kind=="BoolProperty"&&t.data.size()==1&&t.data[0]<=1,"material static resource flag");out.hasStaticResource=t.data[0]!=0;}
 }
 std::vector<const ShaderMapCandidate*>matches;
 auto tail=bytes.subspan(c.p);
 if(out.isMaster){
  // FMaterial::Serialize emits compile errors and dependency map, observed
  // empty for selected master materials; next scalar precedes the resource GUID.
  if(tail.size()>=28){Cursor t{tail};if(t.u32()==0&&t.u32()==0){(void)t.u32();std::array<uint8_t,32>key{};std::copy_n(tail.begin()+12,16,key.begin());matches=matcher.exact(m,key);}}
 }else if(out.hasStaticResource){
  // UMaterialInstance::Serialize emits the serialized FStaticParameterSet
  // after its FMaterial resource. Match only the complete key at the exact
  // end of the actual payload, across all authentic cache key lengths.
  matches=matcher.staticSuffix(m,tail);
 }
 out.candidates=matches.size();if(matches.size()==1)out.compiled=matches.front();return out;
}
inline DXProgram original_shader_program(const ShaderHeader&h,const std::function<std::vector<uint8_t>(uint64_t,size_t)>&read,bool decodeConstantVariables=false){
 auto b=read(h.bytecode,h.size);require(b.size()==h.size,"shader original code extent");auto p=decode_dxbc(b,decodeConstantVariables);
 require((h.frequency==3&&p.version>>16==0)||(h.frequency==0&&p.version>>16==1),"material shader bytecode stage");return p;
}
}
