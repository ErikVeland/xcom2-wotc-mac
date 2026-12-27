#pragma once
// Actual installed cooked D3D SM4 reference shader-cache stream, not a shader
// implementation. Keeps native instruction tokens and binding names exactly.
#include "wotc_diffuse_resources.hpp"
#include <unordered_set>
namespace xcom_native {
struct DXBinding{std::string name;uint32_t type=0,returnType=0,dimension=0,samples=0,slot=0,count=0,flags=0;};
struct DXConstantVariable{std::string buffer,name;uint32_t bufferSlot=0,offset=0,size=0,flags=0;};
struct DXSignature{std::string kind,semantic;uint32_t index=0,system=0,type=0,reg=0,mask=0;};
struct DXProgram{
 uint32_t version=0,instructions=0;
 std::vector<DXBinding>bindings;std::vector<DXConstantVariable>variables;std::vector<DXSignature>signatures;
 std::vector<uint32_t>tokens;
};
inline std::string dx_string(std::span<const uint8_t>b,uint32_t at){
 require(at<b.size(),"DXBC reflection string range");std::string s;
 for(size_t i=at;i<b.size();++i){auto v=b[i];if(!v){require(!s.empty(),"DXBC empty identifier");return s;}require(v>=32&&v<=126&&s.size()<1024,"DXBC reflection string");s+=char(v);}
 throw std::invalid_argument("DXBC unterminated string");
}
inline DXProgram decode_dxbc(std::span<const uint8_t>b,bool decodeConstantVariables=false){
 require(b.size()>=32&&b.size()<=4u*1024*1024,"DXBC source extent");Cursor c{b};require(c.u32()==0x43425844,"DXBC magic");c.skip(16);require(c.u32()==1&&c.u32()==b.size(),"DXBC version/size");auto n=c.u32();require(n>=5&&n<=16,"DXBC chunk count");
 std::map<std::string,std::span<const uint8_t>> chunks;std::vector<std::pair<uint32_t,uint32_t>> ranges;
 for(uint32_t i=0;i<n;++i){auto at=c.u32();require(at>=32+4*n&&uint64_t(at)+8<=b.size(),"DXBC chunk offset");Cursor k{b,at};std::string kind;for(int j=0;j<4;++j)kind+=char(b[k.p++]);auto len=k.u32();require(uint64_t(at)+8+len<=b.size()&&chunks.emplace(kind,b.subspan(k.p,len)).second,"DXBC chunk size/identity");ranges.emplace_back(at,at+8+len);}
 std::sort(ranges.begin(),ranges.end());require(ranges.front().first==32+4*n&&ranges.back().second==b.size(),"DXBC exact chunk extent");for(size_t i=1;i<ranges.size();++i)require(ranges[i-1].second==ranges[i].first,"DXBC chunk overlap/gap");
 require(chunks.contains("RDEF")&&chunks.contains("ISGN")&&chunks.contains("OSGN")&&chunks.contains("STAT")&&(chunks.contains("SHDR")!=chunks.contains("SHEX")),"DXBC shader chunks");
 DXProgram out;auto sh=chunks.at(chunks.contains("SHDR")?"SHDR":"SHEX");Cursor p{sh};out.version=p.u32();auto words=p.u32();
 require((out.version&0xffff)>=0x40&&(out.version&0xffff)<=0x50&&(out.version>>16)<=5&&uint64_t(words)*4==sh.size(),"DXBC token version/size");
 while(p.p<sh.size()){
  auto start=p.p;auto token=p.u32(),opcode=token&0x7ff,width=(token>>24)&127;
  if(opcode==53)width=p.u32();require(width>0&&uint64_t(start)+uint64_t(width)*4<=sh.size(),"DXBC instruction extent");
  p.p=start;for(uint32_t j=0;j<width;++j)out.tokens.push_back(p.u32());++out.instructions;
 }
 auto r=chunks.at("RDEF");Cursor z{r};auto cb=z.u32(),cbOff=z.u32(),nr=z.u32(),off=z.u32();auto target=z.u32();(void)z.u32();auto creator=z.u32();(void)dx_string(r,creator);
 require(cb<=1024&&nr<=4096&&uint64_t(cbOff)+uint64_t(cb)*24<=r.size()&&uint64_t(off)+uint64_t(nr)*32<=r.size(),"DXBC resource extents");
 // Reflection stage token must agree with the actual bytecode stage for this
 // observed pixel/vertex profile. Other shader stages stay unqualified.
 auto stage=out.version>>16;require(stage<=1&&target==((stage?0xfffeu:0xffffu)<<16|0x0401u),"DXBC reflection/bytecode stage");
 z.p=off;for(uint32_t i=0;i<nr;++i){
  DXBinding a;a.name=dx_string(r,z.u32());a.type=z.u32();a.returnType=z.u32();a.dimension=z.u32();a.samples=z.u32();a.slot=z.u32();a.count=z.u32();a.flags=z.u32();
  require(a.count>0&&a.count<=65536&&uint64_t(a.slot)+a.count<=65536,"DXBC resource binding range");out.bindings.push_back(std::move(a));
 }
 // SM4.1 RDEF uses 24-byte constant-buffer and 24-byte variable
 // descriptors. Preserve names/byte extents, do not infer their values.
 if(decodeConstantVariables){z.p=cbOff;std::set<std::string> bufferNames;
 for(uint32_t i=0;i<cb;++i){
  auto name=dx_string(r,z.u32());auto n=z.u32(),vo=z.u32(),size=z.u32(),flags=z.u32(),kind=z.u32();
  require(bufferNames.insert(name).second&&n<=4096&&size<=65536&&uint64_t(vo)+uint64_t(n)*24<=r.size(),"DXBC constant variable table");
  auto binding=std::find_if(out.bindings.begin(),out.bindings.end(),[&](auto&x){return x.type==0&&x.name==name;});
  // Unbound reflected constant buffers are legal, preserve absence.
  uint32_t slot=binding==out.bindings.end()?UINT32_MAX:binding->slot;
  Cursor v{r,vo};std::set<std::string> names;
  for(uint32_t j=0;j<n;++j){DXConstantVariable x;x.buffer=name;x.bufferSlot=slot;x.name=dx_string(r,v.u32());x.offset=v.u32();x.size=v.u32();x.flags=v.u32();auto type=v.u32(),defaults=v.u32();
   require(names.insert(x.name).second&&x.size>0&&uint64_t(x.offset)+x.size<=size&&type<r.size()&&(!defaults||uint64_t(defaults)+x.size<=r.size()),"DXBC constant variable extent");out.variables.push_back(std::move(x));}
 }
 }
 for(auto kind:{"ISGN","OSGN"}){
  auto sig=chunks.at(kind);Cursor q{sig};auto count=q.u32();auto constant=q.u32();
  require(count<=1024&&constant==8&&uint64_t(count)*24+8<=sig.size(),"DXBC signature extent");
  for(uint32_t j=0;j<count;++j){DXSignature a;a.kind=kind;a.semantic=dx_string(sig,q.u32());a.index=q.u32();a.system=q.u32();a.type=q.u32();a.reg=q.u32();a.mask=q.u32();out.signatures.push_back(std::move(a));}
 }
 return out;
}
struct MaterialShaderRecord{uint32_t offset=0,end=0,platform=0,frequency=0,parameterWords=0;std::string type;std::array<uint8_t,16> guid{};std::array<uint8_t,20> sourceHash{};std::vector<uint8_t> bytecode;DXProgram program;};
struct MaterialShaderCache{uint32_t total=0;std::vector<MaterialShaderRecord>records;};
inline MaterialShaderCache read_actual_shader_cache(const PackageMetadata&m,int32_t ref,const std::function<std::vector<uint8_t>(uint64_t,size_t)>&read,size_t limit){
 require(ref>0&&m.object(ref).outer==0&&resource_kind(m,ref)=="ShaderCache"&&limit>0&&limit<=4096,"shader cache object identity/budget");auto&obj=m.object(ref);
 auto h=read(obj.offset,25);require(h.size()==25,"shader cache prefix extent");Cursor c{h};require(c.i32()==-1&&ascii_name(m,resource_name(m,c))=="None"&&c.u32()==0,"shader cache prefix");c.need(1);require(c.b[c.p++]==3&&c.u32()==0,"shader cache platform/profile");
 MaterialShaderCache result;result.total=c.u32();require(result.total>=limit&&result.total<=1000000,"shader cache record count");
 uint64_t at=uint64_t(obj.offset)+25,allocation=0;std::set<std::array<uint8_t,16>> guids;
 for(size_t i=0;i<limit;++i){
  require(at+52<=uint64_t(obj.offset)+obj.size,"shader cache record header extent");auto prefix=read(at,52);require(prefix.size()==52,"shader cache prefix read");Cursor p{prefix};
  MaterialShaderRecord s;s.offset=uint32_t(at);auto name=resource_name(m,p);require(!name.instance,"shader cache FName instance");s.type=ascii_name(m,name);
  for(auto&x:s.guid)x=p.b[p.p++];for(auto&x:s.sourceHash)x=p.b[p.p++];require(guids.insert(s.guid).second,"shader cache duplicate GUID");s.end=p.u32();s.parameterWords=p.u32();
  require(s.end>at+52&&s.end<=uint64_t(obj.offset)+obj.size&&s.end-at<=4u*1024*1024&&s.parameterWords<=65536,"shader cache record extent");
  auto body=read(at+52,size_t(s.end-at-52));Cursor b{body};b.skip(size_t(s.parameterWords)*2);b.need(2);s.platform=b.b[b.p++];s.frequency=b.b[b.p++];auto size=b.u32();
  require(s.platform==3&&(s.frequency==0||s.frequency==3)&&size>=32&&size<=body.size()-b.p,"shader cache bytecode profile");
  allocation+=size;require(allocation<=64u*1024*1024,"shader cache bytecode budget");s.bytecode.assign(body.begin()+b.p,body.begin()+b.p+size);s.program=decode_dxbc(s.bytecode);
  require((s.frequency==3&&s.program.version>>16==0)||(s.frequency==0&&s.program.version>>16==1),"shader cache stage binding");result.records.push_back(std::move(s));at=result.records.back().end;
 }
 return result;
}
using ShaderGuid=std::array<uint8_t,16>;
inline ShaderGuid shader_guid(Cursor&c){ShaderGuid g{};c.need(g.size());for(auto&v:g)v=c.b[c.p++];return g;}
struct ShaderHeader{uint32_t record=0,end=0,bytecode=0,size=0;NameRef type{};uint8_t frequency=0;};
struct ShaderMapRef{ShaderGuid shader{};NameRef type{};};
struct ShaderFactoryRef{NameRef factory{};std::vector<ShaderMapRef> shaders;};
struct ShaderMapCandidate{
 ShaderGuid guid{};uint32_t offset=0,end=0,tail=0;std::array<uint32_t,4>parameters{};std::vector<uint8_t> staticKey;
 std::vector<ShaderMapRef> shaders;std::vector<ShaderFactoryRef> factories;
};
struct MaterialShaderDirectory{
 std::map<ShaderGuid,ShaderHeader> headers;
 std::multimap<ShaderGuid,ShaderMapCandidate> maps;
 uint32_t tableOffset=0;size_t references=0,pixels=0,vertices=0;std::set<uint32_t>types,factoryTypes;
 uint64_t headerFingerprint=14695981039346656037ull,mapFingerprint=14695981039346656037ull;
};
inline void shader_fingerprint(uint64_t&h,std::span<const uint8_t>b){for(auto v:b){h^=v;h*=1099511628211ull;}}
inline MaterialShaderDirectory index_actual_shader_directory(const PackageMetadata&m,int32_t ref,const std::function<std::vector<uint8_t>(uint64_t,size_t)>&read){
 require(ref>0&&resource_kind(m,ref)=="ShaderCache"&&m.object(ref).outer==0,"shader directory identity");auto&o=m.object(ref);uint64_t eof=uint64_t(o.offset)+o.size;
 auto prefix=read(o.offset,25);Cursor c{prefix};require(c.i32()==-1,"shader directory prefix");auto none=resource_name(m,c);require(!none.instance&&ascii_name(m,none)=="None"&&c.u32()==0&&c.b[c.p++]==3&&c.u32()==0,"shader directory prefix/platform");auto total=c.u32();require(total>0&&total<=200000,"shader directory record cap");MaterialShaderDirectory out;
 uint64_t at=uint64_t(o.offset)+25;
 for(uint32_t j=0;j<total;++j){
  require(at+52<=eof,"shader directory header range");auto bytes=read(at,52);Cursor h{bytes};auto type=resource_name(m,h);require(!type.instance,"shader directory type");
  auto guid=shader_guid(h);h.skip(20);auto end=h.u32(),parameters=h.u32();
  require(end>at+52&&end<=eof&&end-at<=4u*1024*1024&&parameters<=65536,"shader directory record range");auto code=at+52+2ull*parameters;
  require(code+6<end,"shader directory code header range");auto codeHeader=read(code,6);Cursor q{codeHeader};require(q.b[q.p++]==3,"shader directory platform");auto freq=q.b[q.p++];auto n=q.u32();require((freq==0||freq==3)&&n>=32&&code+6+n<=end,"shader directory code extent/stage");
  require(out.headers.emplace(guid,ShaderHeader{uint32_t(at),end,uint32_t(code+6),n,type,freq}).second,"shader directory duplicate GUID");out.types.insert(type.atom);
  freq==3?++out.pixels:++out.vertices;shader_fingerprint(out.headerFingerprint,bytes);at=end;
 }
 require(at+4<=eof,"shader map table count extent");out.tableOffset=uint32_t(at);auto countBytes=read(at,4);Cursor z{countBytes};auto maps=z.u32();require(maps>0&&maps<=20000,"shader map count");at+=4;
 for(uint32_t j=0;j<maps;++j){
  auto bytes=read(at,size_t(std::min<uint64_t>(65536,eof-at)));Cursor b{bytes};ShaderMapCandidate v;v.offset=uint32_t(at);v.guid=shader_guid(b);
  const std::array<uint32_t,4> width{32,44,29,32};
  for(size_t i=0;i<4;++i){
   auto n=b.u32();require(n<=1024,"shader static parameter count");v.parameters[i]=n;
   for(uint32_t k=0;k<n;++k){(void)resource_name(m,b);b.skip(width[i]-8);}
  }
  v.staticKey.assign(bytes.begin(),bytes.begin()+b.p);
  require(b.u32()==845&&b.u32()==120,"shader map engine/licensee version");v.end=b.u32();require(v.end>at+b.p&&v.end<=eof&&v.end-at<=bytes.size(),"shader map extent");shader_fingerprint(out.mapFingerprint,std::span<const uint8_t>(bytes).first(b.p));b.b=b.b.first(v.end-at);
  auto refs=[&](){auto ns=b.u32();require(ns<=512&&out.references+ns<=500000,"shader map reference cap");std::vector<ShaderMapRef> rs;
   for(uint32_t k=0;k<ns;++k){auto type=resource_name(m,b);auto id=shader_guid(b);auto repeat=resource_name(m,b);auto it=out.headers.find(id);
    require(type==repeat&&!type.instance&&it!=out.headers.end()&&it->second.type==type,"shader map compiled GUID/type binding");rs.push_back({id,type});}
   out.references+=ns;return rs;
  };
  v.shaders=refs();auto nf=b.u32();require(nf<=128,"shader map factory count");
  for(uint32_t k=0;k<nf;++k){auto r=refs();auto name=resource_name(m,b);require(!name.instance,"shader factory name");out.factoryTypes.insert(name.atom);v.factories.push_back({name,std::move(r)});}
  require(b.p<=v.end-at,"shader map reference endpoint");v.tail=uint32_t(at+b.p);at=v.end;out.maps.emplace(v.guid,std::move(v));
 }
 require(at==eof,"shader map table EOF");return out;
}
}
