#pragma once
#include "wotc_floor_uniform.hpp"
#include "wotc_cross_package.hpp"

namespace xcom_native {
// Mixed local package anchor/import identity, retained FName instance numbers.
// Deliberately bounded to complete owner paths, never leaf-name matching.
inline std::vector<ExactName> floor_owner_path(const PackageMetadata&m,int32_t ref){
 std::vector<ExactName> out;std::set<int32_t>seen;
 for(int r=ref;r;r=m.object(r).outer){require(seen.size()<32&&seen.insert(r).second,"floor owner cycle");auto&o=m.object(r);out.push_back({m.atoms.at(o.name.atom),o.name.instance});}
 std::reverse(out.begin(),out.end());require(!out.empty(),"empty floor path");return out;
}
inline int32_t floor_resolve_import(const PackageMetadata&m,int32_t ref,const PackageMetadata&target,std::string_view kind){
 require(ref<0&&ascii_name(m,m.object(ref).classPackage)=="Engine"&&ascii_name(m,m.object(ref).className)==kind,"floor imported kind");
 auto path=floor_owner_path(m,ref);int32_t found=0;
 for(size_t j=0;j<target.exports.size();++j){auto&x=target.exports[j];if(target.atoms.at(x.name.atom)!=path.back().encoded||x.name.instance!=path.back().instance||x.cls>=0)continue;
  auto cls=world_class_identity(target,x.cls);if(cls!=std::pair(std::string("Engine"),std::string(kind)))continue;
  if(floor_owner_path(target,int(j+1))!=path)continue;
  require(!found,"ambiguous exact floor import");found=int32_t(j+1);
 }require(found,"exact floor import missing");return found;
}
inline std::vector<int32_t> floor_material_resource_refs(const PackageMetadata&m,int32_t ref,std::span<const uint8_t>b){
 require(resource_kind(m,ref)=="MaterialInstanceConstant"&&b.size()==m.object(ref).size,"floor resource identity");
 Cursor c{b,4};(void)resource_tags(m,c);
 // Native FMaterial::Serialize order: empty compile errors/dependency
 // map, scalar, resource GUID, scalar, TArray<UTexture*>.
 require(c.u32()==0&&c.u32()==0,"unqualified FMaterial resource prefix");(void)c.u32();c.skip(16);(void)c.u32();
 auto n=c.u32();require(n>0&&n<=1024,"FMaterial texture count");std::vector<int32_t>out;
 for(uint32_t i=0;i<n;++i){auto r=c.i32();if(r)require(resource_kind(m,r)=="Texture2D","FMaterial texture array kind");out.push_back(r);}return out;
}
}
