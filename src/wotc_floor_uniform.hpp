#pragma once
#include "wotc_shader_material_binding.hpp"
#include <bit>
namespace xcom_native {
struct FloorUniform {std::string name,kind;uint32_t index;std::vector<uint32_t> words;};
inline std::vector<FloorUniform> floor_uniform_expressions(const PackageMetadata& m,const ShaderMapCandidate& map,std::span<const uint8_t> tail){
 require(tail.size()==map.end-map.tail&&tail.size()<=65536,"uniform map tail extent");
 Cursor c{tail};(void)shader_guid(c);
 auto len=c.u32();require(len>0&&len<=1024,"shader material friendly name extent");c.need(len);require(tail[c.p+len-1]==0,"shader material friendly name termination");c.skip(len);
 c.need(map.staticKey.size());require(std::equal(map.staticKey.begin(),map.staticKey.end(),tail.begin()+c.p),"duplicate exact shader static key");c.skip(map.staticKey.size());
 std::vector<FloorUniform> out;
 for(auto [kind,words]:{std::pair{"VectorParameter",4u},{"ScalarParameter",1u},{"TextureParameter",1u}}){
  auto n=c.u32();require(n<=128,"uniform expression count");std::set<std::string> names;
  for(uint32_t i=0;i<n;++i){
   auto type=resource_name(m,c);require(!type.instance&&ascii_name(m,type)==std::string("FMaterialUniformExpression")+kind,"unqualified uniform expression kind");
   auto name=resource_name(m,c);auto nm=ascii_name(m,name);require(!name.instance&&names.insert(nm).second,"uniform expression name");
   FloorUniform u{nm,kind,i,{}};for(uint32_t j=0;j<words;++j)u.words.push_back(c.u32());out.push_back(std::move(u));
  }
 }
 // Other-frequency arrays have not been semantically qualified. This
 // exact profile explicitly has no nonzero entries in their native tail.
 require(c.b.size()-c.p==76,"unqualified uniform expression trailing extent");
 for(int i=0;i<18;++i)require(c.u32()==0,"nonempty trailing uniform expression profile");
 require(c.u32()==3&&c.p==c.b.size(),"shader material platform endpoint");return out;
}
struct FloorOverride{std::string name,kind;std::vector<uint32_t>words;};
inline std::vector<FloorOverride> floor_material_overrides(const PackageMetadata&m,int32_t ref,std::span<const uint8_t>b){
 require(resource_kind(m,ref)=="MaterialInstanceConstant"&&b.size()==m.object(ref).size,"material override identity");
 Cursor c{b,4};std::vector<FloorOverride> out;std::set<std::pair<std::string,std::string>> seen;
 for(auto t:resource_tags(m,c)){
  if(t.field!="TextureParameterValues"&&t.field!="ScalarParameterValues"&&t.field!="VectorParameterValues")continue;
  require(t.kind=="ArrayProperty"&&!t.index,"override array profile");auto kind=t.field.substr(0,t.field.size()-6);
  Cursor a{t.data};auto n=a.u32();require(n<=1024,"override count");
  for(uint32_t i=0;i<n;++i){
   FloorOverride row{"",kind,{}};bool value=false;
   for(auto f:resource_tags(m,a)){
    require(f.index==0,"override index");
    if(f.field=="ParameterName"){
     require(row.name.empty()&&f.kind=="NameProperty"&&f.data.size()==8,"override name property");Cursor x{f.data};auto name=resource_name(m,x);require(!name.instance,"numbered override");row.name=ascii_name(m,name);
    }else if(f.field=="ParameterValue"){
     require(!value,"duplicate override value");value=true;Cursor x{f.data};
     if(kind=="VectorParameter")require(f.kind=="StructProperty"&&f.extra=="LinearColor"&&f.data.size()==16,"vector override profile");
     else if(kind=="ScalarParameter")require(f.kind=="FloatProperty"&&f.data.size()==4,"scalar override profile");
     else {require(f.kind=="ObjectProperty"&&f.data.size()==4,"texture override profile");auto r=x.i32();if(r)require(resource_kind(m,r)=="Texture2D","texture override class");x.p=0;}
     while(x.p<x.b.size())row.words.push_back(x.u32());
    }else require(f.field=="ExpressionGUID"&&f.kind=="StructProperty"&&f.extra=="Guid"&&f.data.size()==16,"unqualified override field");
   }
   require(value&&!row.name.empty()&&seen.emplace(kind,row.name).second,"override entry completeness");out.push_back(std::move(row));
  }require(a.p==a.b.size(),"override array endpoint");
 }
 return out;
}
struct FloorTextureSlot{uint32_t slot,expression;std::string name;int32_t directOverride=0;};
inline std::vector<FloorTextureSlot> floor_texture_slots(const DXProgram&p,const std::vector<FloorUniform>&expressions,const std::vector<FloorOverride>&overrides){
 require(p.version>>16==0,"texture binding shader stage");std::vector<FloorTextureSlot> out;std::set<uint32_t>slots;
 for(auto&b:p.bindings)if(b.type==2){
  constexpr std::string_view prefix="PixelTexture2D_";require(b.name.starts_with(prefix)&&b.count==1,"unqualified texture binding");
  auto suffix=b.name.substr(prefix.size());require(!suffix.empty()&&suffix.size()<=3,"texture binding expression index");uint32_t i=0;for(char ch:suffix){require(ch>='0'&&ch<='9',"texture binding index syntax");i=i*10+uint32_t(ch-'0');}
  auto found=std::find_if(expressions.begin(),expressions.end(),[&](auto&e){return e.kind=="TextureParameter"&&e.index==i;});
  require(found!=expressions.end()&&slots.insert(b.slot).second,"texture expression/slot missing or duplicate");
  auto sampler=std::count_if(p.bindings.begin(),p.bindings.end(),[&](auto&s){return s.type==3&&s.name==b.name&&s.slot==b.slot&&s.count==1;});require(sampler==1,"texture sampler mismatch");
  FloorTextureSlot row{b.slot,i,found->name,0};
  for(auto&o:overrides)if(o.kind==found->kind&&o.name==found->name){require(o.words.size()==1,"texture override width");row.directOverride=int32_t(o.words[0]);}
  out.push_back(std::move(row));
 }return out;
}
}
