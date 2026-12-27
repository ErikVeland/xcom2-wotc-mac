#pragma once
// Original bounded decoder for actual single-LOD, cooked skeletal resources.
// No pose/animation is asserted. Retains unknown post-GPU-buffer serializers.
#include "wotc_material_graph.hpp"
#include <numeric>
namespace xcom_native {
struct ReferenceBone {
 NameRef name{}; uint32_t flags=0,children=0,parent=0;std::array<float,4> quaternion{};ModelVector translation{};
};
struct SkinSection{uint16_t material=0,chunk=0;uint32_t first=0,triangles=0;};
struct SkinChunk{uint32_t base=0,rigid=0,soft=0,maxInfluences=0;std::vector<uint16_t> boneMap;};
struct SkinVertex{ModelVector position{};std::array<uint16_t,4> boneIndices{};std::array<uint8_t,4> weights{};};
struct CookedSkinGeometry{
 int32_t ref=0;ModelVector boundsOrigin{},boundsExtent{},meshOrigin{};std::array<int32_t,3> meshRotation{};
 float radius=0;uint32_t depth=0,indexWidth=0,uvCount=0,fullPrecision=0,stride=0;
 size_t boneOffset=0,indexOffset=0,vertexOffset=0;
 std::vector<int32_t> materials;std::vector<ReferenceBone>bones;std::vector<SkinSection>sections;std::vector<SkinChunk>chunks;
 std::vector<uint16_t> activeBones;std::vector<uint8_t> requiredBones,vertexBytes,opaqueTail;
 std::vector<uint32_t>indices;std::vector<SkinVertex>vertices;
};
inline CookedSkinGeometry decode_cooked_skin(const PackageMetadata&m,int32_t ref,std::span<const uint8_t> bytes){
 require(ref>0&&resource_kind(m,ref)=="SkeletalMesh"&&bytes.size()==m.object(ref).size&&bytes.size()>=128&&bytes.size()<=8u*1024*1024,"skin source identity/extent");
 CookedSkinGeometry out;out.ref=ref;Cursor c{bytes,4};(void)resource_tags(m,c);
 auto u8=[&](){c.need(1);return c.b[c.p++];};
 auto u16=[&](){c.need(2);auto v=uint16_t(c.b[c.p]|uint16_t(c.b[c.p+1])<<8);c.p+=2;return v;};
 auto f=[&](){auto v=std::bit_cast<float>(c.u32());require(std::isfinite(v),"skin finite float");return v;};
 auto v3=[&](){return ModelVector{f(),f(),f()};};
 out.boundsOrigin=v3();out.boundsExtent=v3();out.radius=f();require(out.radius>=0&&std::all_of(out.boundsExtent.begin(),out.boundsExtent.end(),[](float v){return v>=0;}),"skin bounds");
 auto nm=c.u32();require(nm>0&&nm<=64,"skin material count");
 for(uint32_t j=0;j<nm;++j){auto r=c.i32();if(r){auto k=resource_kind(m,r);require(k=="Material"||k=="MaterialInstanceConstant","skin material reference");}out.materials.push_back(r);}
 out.meshOrigin=v3();for(auto&i:out.meshRotation)i=c.i32();
 auto nb=c.u32();require(nb>0&&nb<=256,"skin bone count");out.boneOffset=c.p;
 std::vector<uint32_t> children(nb),depth(nb);std::vector<NameRef>names;
 for(uint32_t j=0;j<nb;++j){
  ReferenceBone b;b.name=resource_name(m,c);b.flags=c.u32();for(auto&i:b.quaternion)i=f();b.translation=v3();b.children=c.u32();b.parent=c.u32();require(c.i32()==-1,"skin unqualified bone trailer");
  require((j==0?b.parent==0:b.parent<j)&&b.children<nb&&std::find(names.begin(),names.end(),b.name)==names.end(),"skin reference hierarchy");
  names.push_back(b.name);if(j)++children[b.parent];depth[j]=j?depth[b.parent]+1:1;
  float q2=0;for(auto x:b.quaternion)q2+=x*x;require(std::fabs(q2-1.f)<.002f,"skin normalized bone quaternion");out.bones.push_back(b);
 }
 for(size_t j=0;j<nb;++j)require(out.bones[j].children==children[j],"skin child count witness");
 out.depth=c.u32();require(out.depth==*std::max_element(depth.begin(),depth.end())&&c.u32()==1,"skin depth/single LOD");
 auto ns=c.u32();require(ns>0&&ns<=64,"skin section count");uint64_t indices=0;
 for(uint32_t j=0;j<ns;++j){SkinSection s;s.material=u16();s.chunk=u16();s.first=c.u32();s.triangles=c.u32();require(s.material<nm&&s.chunk<64&&s.first==indices&&s.triangles>0&&u8()==0,"skin section identity/range/sort");indices+=uint64_t(s.triangles)*3;require(indices<=3000000,"skin index cap");out.sections.push_back(s);}
 require(c.u32()==1,"skin index flags");out.indexWidth=u8();require((out.indexWidth==2||out.indexWidth==4)&&c.u32()==out.indexWidth&&c.u32()==indices,"skin index bulk shape");out.indexOffset=c.p;
 out.indices.reserve(indices);for(size_t j=0;j<indices;++j)out.indices.push_back(out.indexWidth==2?u16():c.u32());
 auto na=c.u32();require(na<=nb,"skin active count");std::set<uint16_t> active;for(uint32_t j=0;j<na;++j){auto x=u16();require(x<nb&&active.insert(x).second,"skin active bone identity");out.activeBones.push_back(x);}
 auto nc=c.u32();require(nc>0&&nc<=64,"skin chunk count");uint64_t nv=0;
 for(uint32_t j=0;j<nc;++j){SkinChunk k;k.base=c.u32();require(k.base==nv&&c.u32()==0&&c.u32()==0,"skin source chunks unqualified uncooked vertices");auto n=c.u32();require(n>0&&n<=nb,"skin local bone count");std::set<uint16_t>seen;
  for(uint32_t i=0;i<n;++i){auto x=u16();require(x<nb&&active.contains(x)&&seen.insert(x).second,"skin chunk mapped bone");k.boneMap.push_back(x);}
  k.rigid=c.u32();k.soft=c.u32();k.maxInfluences=c.u32();nv+=uint64_t(k.rigid)+k.soft;require(nv<=65536&&(k.rigid||k.soft)&&k.maxInfluences>=1&&k.maxInfluences<=4,"skin chunk vertex/influence count");out.chunks.push_back(std::move(k));}
 require(c.u32()==0&&c.u32()==nv,"skin cooked vertex count");auto nr=c.u32();require(nr<=nb,"skin required count");std::set<uint8_t>required;for(uint32_t j=0;j<nr;++j){auto x=u8();require(x<nb&&required.insert(x).second,"skin required bone");out.requiredBones.push_back(x);}
 for(auto x:active)require(required.contains(uint8_t(x)),"skin active absent required");
 require(c.u32()==0&&c.u32()==0&&c.u32()==0,"skin unexpected raw point data");auto rawOffset=c.u32();require(rawOffset==m.object(ref).offset+c.p,"skin raw source offset");
 out.uvCount=c.u32();require(out.uvCount>0&&out.uvCount<=4&&c.u32()==out.uvCount,"skin UV channel count");out.fullPrecision=c.u32();require(out.fullPrecision<=1&&c.u32()==1,"skin unqualified GPU vertex format");
 for(int i=0;i<3;++i)require(f()==1.f,"skin GPU extent profile");for(int i=0;i<3;++i)require(f()==0.f,"skin GPU origin profile");
 out.stride=c.u32();require(out.stride==28+out.uvCount*(out.fullPrecision?8:4)&&c.u32()==nv,"skin GPU bulk shape");out.vertexOffset=c.p;
 c.need(size_t(nv)*out.stride);out.vertices.reserve(nv);size_t j=0;
 for(const auto&k:out.chunks)for(uint32_t i=0;i<k.rigid+k.soft;++i,++j){
  require(j==k.base+i,"skin GPU chunk vertex order");auto start=c.p;c.skip(8);
  std::array<uint8_t,4> local{};for(auto&x:local)x=u8();SkinVertex v;for(auto&x:v.weights)x=u8();
  require(std::accumulate(v.weights.begin(),v.weights.end(),0u)==255,"skin normalized packed weights");uint32_t nonzero=0;
  for(size_t a=0;a<4;++a)if(v.weights[a]){require(local[a]<k.boneMap.size(),"skin local index outside bone map");v.boneIndices[a]=k.boneMap[local[a]];++nonzero;}
  require(nonzero<=k.maxInfluences&&(i>=k.rigid||nonzero==1),"skin influence count");v.position=v3();
  if(out.fullPrecision){for(uint32_t a=0;a<out.uvCount*2;++a)(void)f();}else for(uint32_t a=0;a<out.uvCount*2;++a)require((u16()&0x7c00)!=0x7c00,"skin nonfinite half UV");
  require(c.p==start+out.stride,"skin vertex endpoint");out.vertices.push_back(v);
 }
 for(auto s:out.sections){require(s.chunk<nc,"skin section chunk index");auto&k=out.chunks[s.chunk];for(uint64_t j=s.first;j<uint64_t(s.first)+s.triangles*3;++j)require(out.indices[j]>=k.base&&uint64_t(out.indices[j])<uint64_t(k.base)+k.rigid+k.soft,"skin index outside section chunk");}
 out.vertexBytes.assign(bytes.begin()+out.vertexOffset,bytes.begin()+c.p);out.opaqueTail.assign(bytes.begin()+c.p,bytes.end());return out;
}
}
