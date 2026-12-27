#pragma once
// Actual sequential installed single-LOD StaticMesh cooked render buffers.
// Material identity and native buffer bytes are retained; shader binding,
// component transforms/visibility, skinning and scene publication remain
// separate. No scanning/guessed offsets or silently substituted data.
#include "wotc_model_geometry.hpp"
namespace xcom_native {
struct StaticMeshSection {int32_t material=0;uint32_t first=0,triangles=0,minVertex=0,maxVertex=0;};
struct StaticMeshGeometry{
 int32_t ref=0,bodySetup=0;size_t positionOffset=0;
 ModelVector origin{},extent{};float radius=0;
 std::vector<ModelVector> positions;
 std::vector<StaticMeshSection> sections;
 std::vector<uint8_t> positionBytes,tangentUvBytes,colorBytes,indexBytes,opaqueTail;
 std::vector<uint32_t> indices;
 uint32_t uvCount=0,uvStride=0,fullPrecision=0,indexWidth=0;
};
inline StaticMeshGeometry decode_actual_static_mesh(const PackageMetadata&m,int32_t ref,std::span<const uint8_t> bytes){
 auto& obj=m.object(ref);
 require(ref>0&&obj.cls<0&&world_class_identity(m,obj.cls)==std::pair<std::string,std::string>{"Engine","StaticMesh"}&&bytes.size()==obj.size&&bytes.size()>=128&&bytes.size()<=4u*1024*1024,"StaticMesh identity/extent");
 StaticMeshGeometry out;out.ref=ref;Cursor c{bytes};(void)c.i32();
 auto name=[&](){auto i=c.i32(),n=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&n==0,"StaticMesh tag identity");return NameRef{m.nameTable[i],n};};
 std::optional<int32_t> taggedBody;std::set<std::string> seen;
 for(;;){
  auto field=ascii_name(m,name());if(field=="None")break;
  require(seen.size()<64&&seen.insert(field).second,"StaticMesh duplicate tag");
  auto kind=ascii_name(m,name());auto size=c.u32();require(c.u32()==0,"StaticMesh tag index");
  if(field=="BodySetup"){require(kind=="ObjectProperty"&&size==4,"StaticMesh BodySetup tag");taggedBody=c.i32();}
  else if(field=="LightMapCoordinateIndex"||field=="LightMapResolution"){require(kind=="IntProperty"&&size==4,"StaticMesh lightmap tag");c.skip(4);}
  else if(field=="UseSimpleRigidBodyCollision"||field=="UseSimpleBoxCollision"||field=="UseSimpleLineCollision"){require(kind=="BoolProperty"&&size==0,"StaticMesh collision tag");c.need(1);require(c.b[c.p++]<=1,"StaticMesh collision bool");}
  else throw std::invalid_argument("unqualified StaticMesh property");
 }
 auto scalar=[&](){auto v=std::bit_cast<float>(c.u32());require(std::isfinite(v),"StaticMesh nonfinite bound/position");return v;};auto vector=[&](){return ModelVector{scalar(),scalar(),scalar()};};
 out.origin=vector();out.extent=vector();out.radius=scalar();
 require(out.radius>=0&&std::all_of(out.extent.begin(),out.extent.end(),[](float x){return x>=0;}),"StaticMesh bounds");
 auto body=c.i32();require(body>=0&&(!taggedBody||*taggedBody==body),"StaticMesh body setup serialization");
 if(body)require(world_class_identity(m,m.object(body).cls)==std::pair<std::string,std::string>{"Engine","RB_BodySetup"},"StaticMesh body setup class");out.bodySetup=body;
 auto lo=vector(),hi=vector();for(size_t i=0;i<3;++i)require(lo[i]<=hi[i],"StaticMesh compact collision bounds");
 auto bulk=[&](uint32_t width,uint32_t cap){require(c.u32()==width,"StaticMesh bulk width");auto n=c.u32();require(n<=cap&&uint64_t(n)*width<=bytes.size()-c.p,"StaticMesh bulk count");return n;};
 for(auto width:{6u,8u}){auto n=bulk(width,262144);c.skip(size_t(n)*width);}
 // Actual WotC internal version 18; single cooked render LOD with empty
 // raw-triangle bulk payload. These selected source meshes use this
 // complete fixed prefix only (unknown/multi-LOD profile refused).
 for(auto v:{18u,0u,0u,0u,1u,0u,0u,0u})require(c.u32()==v,"StaticMesh unqualified LOD envelope");
 (void)c.i32(); // raw bulk offset not used when size/count are zero
 auto sections=c.u32();require(sections>0&&sections<=64,"StaticMesh material section cap");
 uint64_t covered=0;
 for(uint32_t j=0;j<sections;++j){
  StaticMeshSection s;s.material=c.i32();require(s.material!=0,"StaticMesh missing material");
  std::string materialClass;
  if(s.material>0){auto [pkg,k]=world_class_identity(m,m.object(s.material).cls);require(pkg=="Engine","StaticMesh material package");materialClass=k;}
  else{auto& imp=m.object(s.material);require(exact_world_name(m,imp.classPackage,"Engine"),"StaticMesh material import package");materialClass=ascii_name(m,imp.className);}
  require(materialClass=="Material"||materialClass=="MaterialInstanceConstant","StaticMesh material class");
  for(int i=0;i<3;++i)require(c.u32()==1,"StaticMesh section flags profile");
  s.first=c.u32();s.triangles=c.u32();s.minVertex=c.u32();s.maxVertex=c.u32();
  require(s.first==covered&&s.triangles>0&&s.minVertex<=s.maxVertex&&c.u32()==j&&c.u32()==1&&c.u32()==s.first&&c.u32()==s.triangles,"StaticMesh section range");covered+=uint64_t(s.triangles)*3;require(covered<=3000000,"StaticMesh index cap");
  c.skip(5);out.sections.push_back(s);
 }
 out.positionOffset=c.p;require(c.u32()==12,"StaticMesh position stride");auto count=c.u32();require(count>=3&&count<=65536&&bulk(12,65536)==count,"StaticMesh position buffer count");
 auto begin=c.p;out.positions.reserve(count);
 for(uint32_t j=0;j<count;++j){auto v=vector();for(size_t k=0;k<3;++k){float slack=std::max(0.001f,std::fabs(out.extent[k])*0.001f);require(std::fabs(v[k]-out.origin[k])<=out.extent[k]+slack,"StaticMesh position outside serialized bounds");}out.positions.push_back(v);}
 out.positionBytes.assign(bytes.begin()+begin,bytes.begin()+c.p);
 out.uvCount=c.u32();out.uvStride=c.u32();require(c.u32()==count,"StaticMesh UV vertex count");out.fullPrecision=c.u32();
 require(out.uvCount>=1&&out.uvCount<=8&&out.fullPrecision<=1&&out.uvStride==8+out.uvCount*(out.fullPrecision?8u:4u)&&bulk(out.uvStride,65536)==count,"StaticMesh UV stream layout");
 begin=c.p;c.skip(size_t(count)*out.uvStride);out.tangentUvBytes.assign(bytes.begin()+begin,bytes.begin()+c.p);
 auto colorStride=c.u32(),colors=c.u32();
 if(colorStride||colors){require(colorStride==4&&colors==count&&bulk(4,65536)==count,"StaticMesh color stream layout");begin=c.p;c.skip(size_t(colors)*4);out.colorBytes.assign(bytes.begin()+begin,bytes.begin()+c.p);}
 require(c.u32()==count,"StaticMesh final vertex count");out.indexWidth=c.u32();require(out.indexWidth==2,"unqualified StaticMesh index width");auto ic=c.u32();require(ic==covered&&ic%3==0&&ic<=3000000,"StaticMesh triangle index count");
 begin=c.p;c.need(size_t(ic)*2);out.indices.reserve(ic);
 for(uint32_t i=0;i<ic;++i){uint32_t v=bytes[c.p]|(uint32_t(bytes[c.p+1])<<8);c.p+=2;require(v<count,"StaticMesh index outside position buffer");out.indices.push_back(v);}
 for(auto s:out.sections){require(s.maxVertex<count,"StaticMesh section vertex cap");for(size_t k=s.first;k<s.first+size_t(s.triangles)*3;++k)require(out.indices[k]>=s.minVertex&&out.indices[k]<=s.maxVertex,"StaticMesh section index range");}
 out.indexBytes.assign(bytes.begin()+begin,bytes.begin()+c.p);out.opaqueTail.assign(bytes.begin()+c.p,bytes.end());return out;
}
struct StaticMeshArena{
 std::map<int32_t,StaticMeshGeometry> meshes;
 std::map<int32_t,int32_t> componentResources;
 std::map<int32_t,int32_t> externalResources;
};
inline StaticMeshArena load_actual_static_meshes(const PackageMetadata&m,const ComponentPreloadArena& components,const std::function<std::vector<uint8_t>(int32_t)>& payload){
 StaticMeshArena result;size_t bytes=0;
 for(auto&[r,v]:components.records)for(auto&p:v.properties)if(ascii_name(m,p.name)=="StaticMesh"&&p.kind=="ObjectProperty"){
  require(p.refs.size()==1,"StaticMesh component link width");auto mesh=p.refs[0];if(!mesh)continue;
  if(mesh<0){auto&o=m.object(mesh);require(exact_world_name(m,o.classPackage,"Engine")&&exact_world_name(m,o.className,"StaticMesh"),"StaticMesh external link class");require(result.externalResources.emplace(r,mesh).second,"duplicate StaticMesh external link");continue;}
  require(result.componentResources.emplace(r,mesh).second,"duplicate StaticMesh component link");
  if(!result.meshes.contains(mesh)){require(result.meshes.size()<256&&bytes+m.object(mesh).size<=64u*1024*1024,"StaticMesh aggregate cap");auto data=payload(mesh);bytes+=data.size();result.meshes.emplace(mesh,decode_actual_static_mesh(m,mesh,data));}
 }
 return result;
}
}
