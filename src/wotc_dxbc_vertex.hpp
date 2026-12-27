#pragma once
// Bounded original SM4.1 straight-line vertex program translator. Unknown
// arithmetic, control flow, resources, relative addressing and modifiers are
// refused. Exact DXBC tokens drive both emitted Metal code and register checks.
#include "wotc_shader_material_binding.hpp"
#include <sstream>
namespace xcom_native {
using ShaderFloat4=std::array<float,4>;
struct VertexOperand{
 uint32_t type=0,index=0,row=0,mask=0xf,modifier=0;
 std::array<uint32_t,4>swizzle{0,1,2,3},immediate{};
};
struct VertexInstruction{uint32_t opcode=0;VertexOperand dst;std::vector<VertexOperand> src;};
struct OriginalVertexProgram{
 uint32_t temps=0;
 std::array<uint32_t,16>inputs{},outputs{},buffers{};
 std::vector<VertexInstruction>instructions;
 std::map<std::pair<uint32_t,uint32_t>,uint32_t> constantReads;
};
inline VertexOperand dx_vertex_operand(std::span<const uint32_t> words,size_t&p,bool dest,bool pixel=false){
 require(p<words.size(),"DXBC operand truncated");auto raw=words[p++];VertexOperand x;x.type=(raw>>12)&255;auto n=raw&3,mode=(raw>>2)&3,dims=(raw>>20)&3;
 require(n==2||(!dest&&n==1),"DXBC unsupported operand component count");
 if(raw>>31){require(!dest&&p<words.size(),"DXBC extended operand truncated");auto e=words[p++];require((e&63)==1&&(e>>31)==0&&(e&~0x3fc1u)==0,"DXBC unsupported extended operand");x.modifier=(e>>6)&255;require(x.modifier==1||(pixel&&x.modifier==2),"DXBC unsupported operand modifier");}
 if(x.type==4){require(!dest&&dims==0&&mode==0&&x.modifier==0,"DXBC unsupported immediate");size_t count=n==1?1:4;require(p+count<=words.size(),"DXBC immediate extent");for(size_t i=0;i<count;++i)x.immediate[i]=words[p++];if(count==1)x.immediate.fill(x.immediate[0]);return x;}
 require(n==2,"DXBC register component profile");
 if(dest){require(mode==0,"DXBC destination mask mode");x.mask=(raw>>4)&15;require(x.mask!=0,"DXBC zero destination mask");}
 else if(mode==1){for(size_t i=0;i<4;++i)x.swizzle[i]=(raw>>(4+2*i))&3;}
 else if(mode==2){x.swizzle.fill((raw>>4)&3);}
 else throw std::invalid_argument("DXBC unsupported source component selection");
 require((raw&0x7fc00000u)==0,"DXBC unsupported relative register addressing");
 if(x.type==8){require(!dest&&dims==2&&p+2<=words.size(),"DXBC constant operand index");x.index=words[p++];x.row=words[p++];}
 else {require((x.type==0||x.type==1||x.type==2||(pixel&&x.type==7))&&dims==1&&p<words.size(),"DXBC unsupported register type/index");x.index=words[p++];}
 return x;
}
inline OriginalVertexProgram translate_vertex_tokens(const DXProgram&program){
 require(program.version==0x00010041,"unqualified DXBC vertex profile");OriginalVertexProgram out;auto words=std::span<const uint32_t>(program.tokens);size_t p=0;bool exec=false,ret=false;
 auto declBit=[&](auto&table,uint32_t r,uint32_t mask){require(r<table.size()&&!table[r]&&mask,"DXBC duplicate/invalid register declaration");table[r]=mask;};
 std::array<uint32_t,128>tempWrites{};std::array<uint32_t,16>outputWrites{};
 while(p<words.size()){
  auto raw=words[p],opcode=raw&0x7ffu,n=(raw>>24)&127u;require(n>0&&p+n<=words.size()&&!ret,"DXBC vertex instruction extent");auto ins=words.subspan(p,n);p+=n;size_t k=1;
  if(opcode==106){require(!exec&&n==1&&(raw&0x7ffu)==106,"DXBC global flags");require((raw&0x00fff800u)==0x800,"DXBC unqualified global flags");continue;}
  if(opcode==89){require(!exec&&n==4&&ins[1]==0x00208e46,"DXBC constant-buffer declaration");auto slot=ins[2],count=ins[3];require(slot<out.buffers.size()&&!out.buffers[slot]&&count>0&&count<=256,"DXBC constant-buffer extent");out.buffers[slot]=count;continue;}
  if(opcode==95||opcode==101||opcode==103){
   require(!exec&&n==(opcode==103?4u:3u),"DXBC IO declaration extent");auto x=dx_vertex_operand(ins,k,true);require((opcode==95?x.type==1:x.type==2),"DXBC IO declaration kind");
   if(opcode==95)declBit(out.inputs,x.index,x.mask);else declBit(out.outputs,x.index,x.mask);
   if(opcode==103)require(ins[k++]==1,"DXBC unqualified system-value output");
   require(k==ins.size(),"DXBC IO endpoint");continue;
  }
  if(opcode==104){require(!exec&&n==2&&out.temps==0&&ins[1]>0&&ins[1]<=128,"DXBC temps declaration");out.temps=ins[1];continue;}
  require((raw&0x80fff800u)==0,"DXBC unqualified arithmetic opcode extension/control");
  if(opcode==62){require(exec&&n==1,"DXBC return extent");ret=true;continue;}
  exec=true;VertexInstruction v;v.opcode=opcode;size_t sources=opcode==54?1:opcode==50?3:(opcode==16||opcode==56)?2:0;require(sources>0&&out.temps>0,"DXBC unsupported vertex opcode");
  v.dst=dx_vertex_operand(ins,k,true);require(v.dst.type==0||v.dst.type==2,"DXBC invalid writable register");
  auto registerMask=[&](const VertexOperand&x){if(x.type==0){require(x.index<out.temps,"DXBC temp range");return tempWrites[x.index];}if(x.type==1){require(x.index<out.inputs.size(),"DXBC input range");return out.inputs[x.index];}if(x.type==2){require(x.index<out.outputs.size(),"DXBC output range");return outputWrites[x.index];}if(x.type==8){require(x.index<out.buffers.size()&&x.row<out.buffers[x.index],"DXBC buffer access range");return 15u;}require(x.type==4,"DXBC unknown source");return 15u;};
  for(size_t j=0;j<sources;++j){auto x=dx_vertex_operand(ins,k,false);uint32_t required=0;
   for(size_t lane=0;lane<4;++lane)if(opcode==16?lane<3:(v.dst.mask&(1u<<lane)))required|=1u<<x.swizzle[lane];
   require((registerMask(x)&required)==required,"DXBC read uninitialized register lanes");
   if(x.type==8)out.constantReads[{x.index,x.row}]|=required;v.src.push_back(x);
  }
  require(k==ins.size(),"DXBC arithmetic operand endpoint");
  if(v.dst.type==0){require(v.dst.index<out.temps,"DXBC destination temp range");tempWrites[v.dst.index]|=v.dst.mask;}
  else{require(v.dst.index<out.outputs.size()&&(out.outputs[v.dst.index]&v.dst.mask)==v.dst.mask,"DXBC destination output range");outputWrites[v.dst.index]|=v.dst.mask;}
  out.instructions.push_back(std::move(v));
 }
 require(ret&&out.instructions.size()>0,"DXBC missing return");for(size_t i=0;i<out.outputs.size();++i)require(out.outputs[i]==outputWrites[i],"DXBC declared outputs not fully written");return out;
}
inline std::string dx_metal_operand(const VertexOperand&x){
 std::string s;if(x.type==4){s="as_type<float4>(uint4(";for(size_t i=0;i<4;++i){if(i)s+=",";std::ostringstream h;h<<"0x"<<std::hex<<x.immediate[i]<<"u";s+=h.str();}return s+"))";}
 if(x.type==8)s="cb"+std::to_string(x.index)+"["+std::to_string(x.row)+"]";
 else s=std::string(x.type==0?"r":x.type==1?"v":"o")+"["+std::to_string(x.index)+"]";
 s+=".";for(auto i:x.swizzle)s+="xyzw"[i];return x.modifier?"(-"+s+")":s;
}
inline std::string metal_vertex_function(const OriginalVertexProgram&p){
 require(p.buffers[0]>0&&p.buffers[1]>0&&std::none_of(p.buffers.begin()+2,p.buffers.end(),[](auto x){return x!=0;}),"DXBC unqualified Metal buffer interface");
 std::string s="inline void original_vertex(thread const float4 *v, constant float4 *cb0, constant float4 *cb1, thread float4 *o){float4 r["+std::to_string(p.temps)+"]={};\n";
 size_t i=0;
 for(auto&v:p.instructions){
  std::vector<std::string>a;for(auto&x:v.src)a.push_back(dx_metal_operand(x));
  std::string rhs;
  if(v.opcode==54)rhs=a[0];else if(v.opcode==56)rhs=a[0]+"*"+a[1];else if(v.opcode==50)rhs="fma("+a[0]+","+a[1]+","+a[2]+")";
  else if(v.opcode==16)rhs="float4(dot(("+a[0]+").xyz,("+a[1]+").xyz))";else throw std::invalid_argument("unknown Metal expression");
  auto tmp="q"+std::to_string(i++);s+="float4 "+tmp+"="+rhs+";\n";
  auto dest=std::string(v.dst.type==0?"r":"o")+"["+std::to_string(v.dst.index)+"]";
  for(size_t j=0;j<4;++j)if(v.dst.mask&(1u<<j)){s+=dest+".";s+="xyzw"[j];s+="="+tmp+".";s+="xyzw"[j];s+=";\n";}
 }
 return s+"}\n";
}
using ShaderRegisterFile=std::array<ShaderFloat4,16>;
inline ShaderRegisterFile execute_vertex_cpu(const OriginalVertexProgram&p,const ShaderRegisterFile&v,const std::vector<ShaderFloat4>&cb0,const std::vector<ShaderFloat4>&cb1){
 std::vector<ShaderFloat4>r(p.temps);ShaderRegisterFile o{};
 auto value=[&](const VertexOperand&x){ShaderFloat4 a{},b{};if(x.type==4){for(size_t i=0;i<4;++i)b[i]=std::bit_cast<float>(x.immediate[i]);}
  else{if(x.type==0)a=r.at(x.index);else if(x.type==1)a=v.at(x.index);else if(x.type==2)a=o.at(x.index);else a=(x.index==0?cb0:cb1).at(x.row);
   for(size_t i=0;i<4;++i)b[i]=(x.modifier?-1.f:1.f)*a[x.swizzle[i]];}return b;};
 for(auto&i:p.instructions){std::vector<ShaderFloat4>a;for(auto&x:i.src)a.push_back(value(x));ShaderFloat4 q{};
  for(size_t j=0;j<4;++j){if(i.opcode==54)q[j]=a[0][j];else if(i.opcode==56)q[j]=a[0][j]*a[1][j];else if(i.opcode==50)q[j]=std::fma(a[0][j],a[1][j],a[2][j]);else if(i.opcode==16)q[j]=(a[0][0]*a[1][0]+a[0][1]*a[1][1])+a[0][2]*a[1][2];}
  auto&dst=i.dst.type==0?r.at(i.dst.index):o.at(i.dst.index);for(size_t j=0;j<4;++j)if(i.dst.mask&(1u<<j))dst[j]=q[j];
 }return o;
}
}
