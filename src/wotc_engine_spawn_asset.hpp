#pragma once
// Bounded original AISpawnManager asset decoding: only the admitted local
// seek-free package and exact original three distribution archetypes. This
// records source fields and graph ownership, not tactical AI execution.
#include "wotc_shell_actor_runtime.hpp"
#include <array>
namespace xcom_native {
struct AssetTag{std::string kind,extra;std::vector<uint8_t> bytes;};
using AssetTags=std::map<std::string,AssetTag>;
inline std::string asset_name(Cursor&c,const PackageMetadata&m){
 auto i=c.i32(),n=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&!n,"actual asset FName");return ascii_name(m,{m.nameTable[i],n});
}
inline AssetTags asset_tags(Cursor&c,const PackageMetadata&m){
 AssetTags out;for(;;){auto n=asset_name(c,m);if(n=="None")return out;require(out.size()<64,"bounded asset tag count");
  auto type=asset_name(c,m);auto size=c.i32(),index=c.i32();require(size>=0&&!index&&size<=65536,"actual asset tag length/index");std::string extra;
  if(type=="StructProperty"||type=="ByteProperty")extra=asset_name(c,m);
  if(type=="BoolProperty"){require(size==0,"actual asset bool tag");size=1;}
  require(type=="FloatProperty"||type=="IntProperty"||type=="ObjectProperty"||type=="BoolProperty"||type=="ByteProperty"||type=="ArrayProperty"||type=="StructProperty","unqualified asset tag type");
  if(type=="FloatProperty"||type=="IntProperty"||type=="ObjectProperty")require(size==4,"actual scalar asset tag size");if(type=="ByteProperty")require(size==8,"actual enum asset tag size");
  c.need(size);std::vector<uint8_t> b(c.b.begin()+c.p,c.b.begin()+c.p+size);c.skip(size);
  require(out.emplace(n,AssetTag{type,extra,std::move(b)}).second,"duplicate asset tag");
 }
}
inline size_t validate_curve(const AssetTags& tags,const PackageMetadata&m){
 require(tags.size()==1,"actual curve top-level tag count");auto& curve=tags.at("ConstantCurve");require(curve.kind=="StructProperty"&&curve.extra=="InterpCurveFloat","actual curve struct");
 Cursor c{curve.bytes};auto cv=asset_tags(c,m);require(c.p==c.b.size()&&cv.size()==1,"actual curve struct extent");auto& points=cv.at("Points");require(points.kind=="ArrayProperty","actual curve point array");
 Cursor p{points.bytes};auto n=p.u32();require(n>0&&n<=64,"actual curve point count");
 for(size_t i=0;i<n;++i){auto point=asset_tags(p,m);require(!point.empty()&&point.contains("OutVal"),"actual curve point output");
  for(auto& [name,tag]:point)if(name=="InVal"||name=="OutVal"){require(tag.kind=="FloatProperty","actual curve scalar");Cursor x{tag.bytes};require(std::isfinite(std::bit_cast<float>(x.u32())),"actual finite curve value");}else if(name=="InterpMode"){require(tag.kind=="ByteProperty"&&tag.extra=="EInterpCurveMode","actual interpolation enum");Cursor x{tag.bytes};require(asset_name(x,m)=="CIM_CurveAuto"&&x.p==x.b.size(),"actual authored curve mode");}else throw std::invalid_argument("unsupported curve point property");
 }require(p.p==p.b.size(),"actual curve points complete");return n;
}
struct SpawnAssetGraph{
 int32_t package=0,manager=0;ScriptRef cls{},cdo{},curveClass{};
 std::array<int32_t,3> curves{},archetypeImports{};std::array<ScriptRef,3> sourceArchetypes{};
 std::array<size_t,3> points{},lookupCounts{};std::array<bool,3> inheritedCurve{};std::array<RuntimeHandle,3> runtimeCurves{};
 std::array<AssetTags,3> curveFields;AssetTags managerFields;std::array<std::vector<uint8_t>,4> serialized;
 uint64_t fingerprint=0;size_t leaderBumps=0;
};
inline SpawnAssetGraph load_spawn_asset(const ScriptBindings& b,const PackageMetadata&m,const std::function<std::vector<uint8_t>(int32_t)>& read){
 require(m.exports.size()==7&&m.imports.size()==11,"actual spawn asset table extent");
 auto name=[&](int32_t r){return ascii_name(m,m.object(r).name);};
 auto clsName=[&](int32_t r,const char* pkg,const char* cl){auto& a=m.object(r);require(r<0&&name(r)==cl&&a.outer<0&&name(a.outer)==pkg&&ascii_name(m,a.classPackage)=="Core"&&ascii_name(m,a.className)=="Class","actual spawn import class");};
 auto find=[&](int32_t outer,const char* n){std::vector<int32_t> ids;for(size_t i=0;i<m.exports.size();++i){auto&r=m.exports[i];if(r.outer==outer&&!r.name.instance&&ascii_name(m,r.name)==n)ids.push_back(int32_t(i+1));}require(ids.size()==1,"exact authored spawn asset identity");return ids[0];};
 SpawnAssetGraph g;g.package=find(0,"XComSpawnManager");g.manager=find(g.package,"SpawnManager");clsName(m.object(g.package).cls,"Core","Package");clsName(m.object(g.manager).cls,"XComGame","XComAISpawnManager");
 auto cls=b.root_class(2,"XComAISpawnManager"),curve=b.root_class(1,"DistributionFloatConstantCurve");require(cls&&curve,"actual source spawn/distribution classes");g.cls=*cls;g.curveClass=*curve;
 auto& x=b.package(2).meta;int32_t cdo=class_default_ref(x,cls->object,b.payload(*cls));g.cdo={2,cdo};
 require(m.object(g.manager).archetype==0,"actual cooked spawn object default-class fallback");int32_t defaultImport=0;for(size_t i=0;i<m.imports.size();++i){auto& a=m.imports[i];if(ascii_name(m,a.name)=="Default__XComAISpawnManager"){require(!defaultImport&&a.outer<0&&name(a.outer)=="XComGame"&&ascii_name(m,a.classPackage)=="XComGame"&&ascii_name(m,a.className)=="XComAISpawnManager","actual imported source CDO");defaultImport=-int32_t(i+1);}}require(defaultImport,"actual nested curve archetype owner import");
 const char* curveNames[]={"ALTPPVMCD","ForceLevelToIdealPodPointValueCurveDistribution","NDTPWCD"};
 for(size_t i=0;i<3;++i){auto id=find(g.manager,curveNames[i]);g.curves[i]=id;auto&o=m.object(id);clsName(o.cls,"Engine","DistributionFloatConstantCurve");auto a=o.archetype;require(a<0&&name(a)==curveNames[i]&&m.object(a).outer==defaultImport,"actual curve archetype owner");g.archetypeImports[i]=a;
  std::vector<int32_t> source;for(size_t k=0;k<x.exports.size();++k){auto& z=x.exports[k];if(z.outer==cdo&&!z.name.instance&&ascii_name(x,z.name)==curveNames[i])source.push_back(int32_t(k+1));}require(source.size()==1,"actual source CDO curve child");ScriptRef sr{2,source[0]};auto& so=b.object(sr);require(b.resolve(2,so.cls)==curve,"actual inherited curve class");g.sourceArchetypes[i]=sr;
  // Actual seek-free component stores 4-byte net index then an ordinal
  // native component prefix (0/1/2); tagged curve follows. Inherited
  // CDO component has template FName + self-index prefix before tags.
  auto raw=read(id);require(raw.size()==o.size,"actual curve bytes");Cursor r{raw};require(r.u32()==0&&r.u32()==i,"actual seek-free component prefix");auto tags=asset_tags(r,m);require(r.p==r.b.size(),"actual curve object complete");
  auto sourceRaw=b.payload(sr);Cursor z{sourceRaw};require(z.u32()==0,"actual source curve net index");require(asset_name(z,x)==curveNames[i]&&z.i32()!=0,"actual source component template");auto base=asset_tags(z,x);require(z.p==z.b.size(),"actual source curve complete");auto basePoints=validate_curve(base,x);
  if(tags.empty()){g.inheritedCurve[i]=true;g.points[i]=basePoints;g.curveFields[i]=std::move(base);}else{g.points[i]=validate_curve(tags,m);g.curveFields[i]=std::move(tags);}
  g.serialized[i]=std::move(raw);
 }
 auto raw=read(g.manager);require(raw.size()==m.object(g.manager).size,"actual manager source bytes");Cursor r{raw};require(r.u32()==3,"actual spawn manager net index");g.managerFields=asset_tags(r,m);require(r.p==r.b.size()&&g.managerFields.size()==7,"actual manager tag extent");
 const char* distNames[]={"AlertLevelToPodPointValueModifierCurve","ForceLevelToIdealPodPointValueCurve","NormalizedDistanceToPatrolWeightingCurve"};
 for(size_t i=0;i<3;++i){auto& tag=g.managerFields.at(distNames[i]);require(tag.kind=="StructProperty"&&tag.extra=="RawDistributionFloat","actual distribution field");Cursor v{tag.bytes};auto fields=asset_tags(v,m);require(v.p==v.b.size(),"actual distribution extent");auto& obj=fields.at("Distribution");require(obj.kind=="ObjectProperty","actual distribution pointer field");Cursor a{obj.bytes};require(a.i32()==g.curves[i],"actual linked local distribution child");
  for(auto&[n,f]:fields)if(n=="LookupTable"){require(f.kind=="ArrayProperty","actual distribution lookup array");Cursor t{f.bytes};auto count=t.u32();require(count<=512&&t.b.size()==4+4*count,"actual distribution lookup size");while(t.p<t.b.size())require(std::isfinite(std::bit_cast<float>(t.u32())),"actual finite lookup value");g.lookupCounts[i]=count;}else if(n=="LookupTableStartTime"||n=="LookupTableTimeScale"){require(f.kind=="FloatProperty","actual distribution lookup scalar");}else require(n=="Distribution","unsupported distribution payload");
 }
 for(const char*n:{"BaseExclusionRange","BaseRoamRange","PointOverageModifier"}){auto& f=g.managerFields.at(n);require(f.kind=="FloatProperty","actual manager scalar patch");Cursor x{f.bytes};require(std::isfinite(std::bit_cast<float>(x.u32())),"actual finite spawn scalar");}
 auto& bump=g.managerFields.at("LeaderLevelBumps");require(bump.kind=="ArrayProperty","actual leader bump array");Cursor l{bump.bytes};g.leaderBumps=l.u32();require(g.leaderBumps<=16,"actual bounded leader bump count");
 for(size_t i=0;i<g.leaderBumps;++i){auto fields=asset_tags(l,m);require(fields.size()==3,"actual leader bump struct");for(auto&[n,f]:fields)require((n=="DifficultyLevel"&&f.kind=="IntProperty")||(n=="ForceLevelBump"&&f.kind=="IntProperty")||(n=="ChanceToApply"&&f.kind=="FloatProperty"),"actual leader bump field");}require(l.p==l.b.size(),"actual leader bump struct extent");
 g.serialized[3]=std::move(raw);g.fingerprint=14695981039346656037ull;for(auto &bytes:g.serialized)for(auto x:bytes){g.fingerprint^=x;g.fingerprint*=1099511628211ull;}
 return g;
}
}
