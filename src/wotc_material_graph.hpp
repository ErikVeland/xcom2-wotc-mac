#pragma once
// Retained cooked material topology. A null expression is preserved, never
// interpreted as an executable shader. Compiled shader map remains opaque.
#include "wotc_diffuse_resources.hpp"
namespace xcom_native {
struct MaterialOutput {std::string field;int32_t expression=0,outputIndex=0;bool hasExpression=false,hasIndex=false;};
struct MaterialExpression {int32_t ref=0;std::string kind,parameter;std::vector<uint8_t> bytes;};
struct CookedMaterialGraph {
 int32_t ref=0;
 std::vector<int32_t> slots;
 std::vector<MaterialOutput> outputs;
 std::vector<MaterialExpression> nodes;
 std::vector<uint8_t> nativeTail;
};
inline int32_t material_i32(const ResourceTag&t,const char*kind){require(t.kind==kind&&t.data.size()==4&&t.index==0,"material scalar tag");Cursor c{t.data};return c.i32();}
inline MaterialOutput material_output(const PackageMetadata&m,const ResourceTag&t){
 MaterialOutput out;out.field=t.field;
 require(t.kind=="StructProperty"&&t.index==0,"material output tag");Cursor c{t.data};
 for(auto p:resource_tags(m,c)){
  if(p.field=="Expression"){require(!out.hasExpression,"duplicate output expression");out.expression=object_tag(m,p);out.hasExpression=true;}
  else if(p.field=="OutputIndex"){require(!out.hasIndex,"duplicate output index");out.outputIndex=material_i32(p,"IntProperty");out.hasIndex=true;}
 }
 require(c.p==c.b.size(),"material output endpoint");return out;
}
inline CookedMaterialGraph cooked_material_graph(const PackageMetadata&m,int32_t ref,const std::function<std::vector<uint8_t>(int32_t)>&payload){
 require(ref>0&&resource_kind(m,ref)=="Material","cooked material class");
 auto bytes=payload(ref);require(bytes.size()==m.object(ref).size&&bytes.size()>=12&&bytes.size()<=4u*1024*1024,"cooked material extent");
 CookedMaterialGraph out;out.ref=ref;Cursor c{bytes,4};bool seen=false;std::set<int32_t> retained;
 const std::set<std::string> outputFields={"DiffuseColor","DiffusePower","SpecularColor","Roughness","Cavity","Normal","EmissiveColor","Opacity","OpacityMask","Distortion","CustomLighting","TwoSidedLightingMask","WorldPositionOffset"};
 for(auto t:resource_tags(m,c)){
  if(outputFields.contains(t.field)){out.outputs.push_back(material_output(m,t));continue;}
  if(t.field!="Expressions")continue;
  require(!seen&&t.kind=="ArrayProperty"&&t.index==0,"material expression list");seen=true;
  Cursor a{t.data};auto n=a.u32();require(n<=4096&&uint64_t(n)*4+4==a.b.size(),"material expression count");
  for(uint32_t i=0;i<n;++i){
   auto r=a.i32();out.slots.push_back(r);if(!r)continue;
   require(r>0&&m.object(r).outer==ref&&retained.insert(r).second,"material expression ownership/duplicate");
   auto kind=resource_kind(m,r);require(kind.starts_with("MaterialExpression"),"material expression class");
   auto d=payload(r);require(d.size()==m.object(r).size&&d.size()>=12&&d.size()<=65536,"material expression payload");
   MaterialExpression node;node.ref=r;node.kind=kind;Cursor ec{d,4};bool owner=false;
   for(auto p:resource_tags(m,ec)){
    if(p.field=="Material"){require(!owner&&object_tag(m,p)==ref,"material reverse owner");owner=true;}
    else if(p.field=="ParameterName"){require(node.parameter.empty()&&p.kind=="NameProperty"&&p.data.size()==8,"material parameter name");Cursor q{p.data};auto nr=resource_name(m,q);require(!nr.instance,"material parameter number");node.parameter=ascii_name(m,nr);}
   }
   require(owner&&ec.p==d.size(),"material node endpoint/owner");node.bytes=std::move(d);out.nodes.push_back(std::move(node));
  }
 }
 require(seen,"material expression list absent");
 for(auto&o:out.outputs)if(o.expression>0)require(retained.contains(o.expression),"material output expression not retained");
 out.nativeTail.assign(bytes.begin()+c.p,bytes.end());return out;
}
}
