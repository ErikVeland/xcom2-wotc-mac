#pragma once
// Native retained geometry for the observed cooked UModel bulk-array
// serializer profile. It is collision/BSP geometry, NOT a live UModel,
// world, rendered visible map or complete native serialization.
#include "wotc_component_preload.hpp"
#include <array>
namespace xcom_native {
using ModelVector=std::array<float,3>;
struct ModelPolygon{
 std::vector<uint32_t> indices;
 ModelVector lower{},upper{};
};
struct ModelGeometry{
 int32_t ref=0,owner=0;
 ModelVector origin{},extent{};float radius=0;
 std::vector<ModelVector> vectors,points;
 std::vector<ModelPolygon> polygons;
 std::vector<std::array<uint32_t,3>> triangles;
 size_t surfaceCount=0,vertexCount=0;
 std::vector<uint8_t> nativeTail;
};
inline ModelGeometry decode_actual_model(const PackageMetadata&m,int32_t ref,std::span<const uint8_t> bytes){
 auto& obj=m.object(ref);require(ref>0&&obj.cls<0&&world_class_identity(m,obj.cls)==std::pair<std::string,std::string>{"Engine","Model"}&&obj.size==bytes.size()&&bytes.size()>=156&&bytes.size()<=1024*1024,"UModel identity/extent");
 ModelGeometry out;out.ref=ref;out.owner=obj.outer;
 Cursor c{bytes};(void)c.i32();auto name=c.i32(),n=c.i32();
 require(name>=0&&size_t(name)<m.nameTable.size()&&exact_world_name(m,{m.nameTable[name],n},"None"),"UModel tagged prefix");
 auto scalar=[&](){auto v=std::bit_cast<float>(c.u32());require(std::isfinite(v),"UModel nonfinite geometry");return v;};
 auto vector=[&](){return ModelVector{scalar(),scalar(),scalar()};};
 out.origin=vector();out.extent=vector();out.radius=scalar();
 require(std::all_of(out.extent.begin(),out.extent.end(),[](float x){return x>=0;})&&out.radius>=0,"UModel negative extent");
 auto bulk=[&](uint32_t width){require(c.u32()==width,"UModel bulk element width");auto count=c.u32();require(count<=65536&&uint64_t(count)*width<=bytes.size()-c.p,"UModel bulk array extent");return count;};
 for(auto k=bulk(12);k;--k)out.vectors.push_back(vector());
 for(auto k=bulk(12);k;--k)out.points.push_back(vector());
 auto nodes=bulk(64);auto nodeOffset=c.p;c.skip(size_t(nodes)*64);
 require(c.i32()==ref,"UModel surface owner reference");
 // Witnessed installed cooked surface serialization fixed 60-byte body,
 // including object reference; opaque except extent, not used as material.
 out.surfaceCount=c.u32();require(out.surfaceCount==nodes&&out.surfaceCount<=65536&&out.surfaceCount*60<=bytes.size()-c.p,"UModel surface count/extent");c.skip(out.surfaceCount*60);
 out.vertexCount=bulk(24);auto verts=c.p;c.skip(out.vertexCount*24);
 size_t covered=0;
 for(size_t j=0;j<nodes;++j){
  auto offset=nodeOffset+j*64;
  // Original GetNodeBoundingBox uses node +0x10 first vert, byte +0x36
  // count, FVert stride 24 first i32 index, and model point table.
  Cursor node{bytes,offset+16};auto first=node.i32(),surf=node.i32();auto count=bytes[offset+54];
  require(first>=0&&size_t(first)==covered&&count>=3&&surf>=0&&size_t(surf)<out.surfaceCount&&size_t(first)+count<=out.vertexCount,"UModel BSP node extent");
  ModelPolygon poly;
  for(size_t i=0;i<count;++i){
   Cursor v{bytes,verts+(size_t(first)+i)*24};auto idx=v.i32();
   require(idx>=0&&size_t(idx)<out.points.size(),"UModel point reference");
   auto p=out.points[size_t(idx)];poly.indices.push_back(uint32_t(idx));
   for(size_t axis=0;axis<3;++axis){if(!i)poly.lower[axis]=poly.upper[axis]=p[axis];else{poly.lower[axis]=std::min(poly.lower[axis],p[axis]);poly.upper[axis]=std::max(poly.upper[axis],p[axis]);}}
  }
  for(size_t i=1;i+1<poly.indices.size();++i)out.triangles.push_back({poly.indices[0],poly.indices[i],poly.indices[i+1]});
  out.polygons.push_back(std::move(poly));covered+=count;
 }
 require(covered==out.vertexCount,"UModel unreferenced vertex pool");
 out.nativeTail.assign(bytes.begin()+c.p,bytes.end());return out;
}
inline std::map<int32_t,ModelGeometry> load_actual_models(const PackageMetadata&m,const WorldMapRoots& roots,const std::function<std::vector<uint8_t>(int32_t)>& payload){
 std::set<int32_t> owners{roots.level};for(auto r:roots.actorRefs)if(r)owners.insert(r);
 std::map<int32_t,ModelGeometry> out;
 for(size_t j=0;j<m.exports.size();++j){
  auto ref=int32_t(j+1);auto& o=m.object(ref);
  if(o.cls>=0||!owners.contains(o.outer))continue;
  if(world_class_identity(m,o.cls)!=std::pair<std::string,std::string>{"Engine","Model"})continue;
  require(out.size()<256,"UModel arena cap");out.emplace(ref,decode_actual_model(m,ref,payload(ref)));
 }
 return out;
}
}
