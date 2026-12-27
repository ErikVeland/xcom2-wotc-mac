#pragma once
// Bounded original SM4.1 FRSMPixelShader translator. This is a diagnostic
// reflectance pass, not the lit base pass or a live game scene.
#include "wotc_dxbc_vertex.hpp"
namespace xcom_native {
struct RSMInstruction{uint32_t opcode=0;bool sat=false;VertexOperand dst;std::vector<VertexOperand>src;uint32_t texture=0,sampler=0;std::array<uint32_t,4>sampleSwizzle{};};
struct RSMProgram{
 uint32_t temps=0;std::array<uint32_t,16>inputs{},outputs{},buffers{};
 std::set<uint32_t> textures,samplers;std::map<std::pair<uint32_t,uint32_t>,uint32_t> reads;
 std::vector<RSMInstruction> instructions;
};
inline RSMProgram translate_rsm_tokens(const DXProgram&program,bool basePass=false){
 require(program.version==0x41,"RSM pixel profile");RSMProgram out;auto code=std::span<const uint32_t>(program.tokens);size_t p=0;bool exec=false,ret=false;
 std::array<uint32_t,128>rw{};std::array<uint32_t,16>ow{};
 while(p<code.size()){
  auto raw=code[p],op=raw&2047,n=(raw>>24)&127;require(n&&p+n<=code.size()&&!ret,"RSM instruction extent");auto ins=code.subspan(p,n);p+=n;size_t k=1;
  if(!exec){
   if(op==106){require(raw==0x0100086a,"RSM global flags");continue;}
   if(op==89){require(n==4&&ins[1]==0x00208e46&&ins[2]<16&&ins[3]>0&&ins[3]<256&&!out.buffers[ins[2]],"RSM buffer declaration");out.buffers[ins[2]]=ins[3];continue;}
   if(op==90){require(n==3&&ins[1]==0x00106000&&ins[2]<16&&out.samplers.insert(ins[2]).second,"RSM sampler declaration");continue;}
   if(op==88){require(n==4&&raw==0x04001858&&ins[1]==0x00107000&&ins[2]<16&&ins[3]==0x5555&&out.textures.insert(ins[2]).second,"RSM Texture2D declaration");continue;}
   if(op==98||op==101){require(n==3&&(raw==0x03001062||raw==0x03000065||(basePass&&raw==0x03001862)),"RSM interpolated IO declaration");auto v=dx_vertex_operand(ins,k,true,true);auto&table=op==98?out.inputs:out.outputs;require(v.type==(op==98?1u:2u)&&v.index<16&&!table[v.index]&&k==n,"RSM IO profile");table[v.index]=v.mask;continue;}
   if(op==104){require(n==2&&ins[1]&&ins[1]<=128&&!out.temps,"RSM temps");out.temps=ins[1];continue;}
  }
  require((raw&0x80ffd800u)==0,"RSM unsupported instruction control");if(op==62){require(exec&&n==1,"RSM return extent");ret=true;continue;}
  exec=true;RSMInstruction v;v.opcode=op;v.sat=(raw&0x2000)!=0;v.dst=dx_vertex_operand(ins,k,true,true);
  require(v.dst.type==0||v.dst.type==2,"RSM writable register");size_t count=op==54||(basePass&&(op==68||op==75))?1:op==50||op==55?3:op==0||op==49||op==51||op==56||(basePass&&(op==15||op==16||op==52))?2:op==74?2:0;require(count&&out.temps,"RSM unsupported opcode");
  auto read=[&](const VertexOperand&x,uint32_t lanes){uint32_t needed=0;for(size_t j=0;j<4;++j)if(lanes&(1u<<j))needed|=1u<<x.swizzle[j];uint32_t have=15;
   if(x.type==0){require(x.index<out.temps,"RSM temp index");have=rw[x.index];}else if(x.type==1){require(x.index<16,"RSM input index");have=out.inputs[x.index];}else if(x.type==2){require(x.index<16,"RSM output index");have=ow[x.index];}else if(x.type==8){require(x.index<16&&x.row<out.buffers[x.index],"RSM constant index");out.reads[{x.index,x.row}]|=needed;}else require(x.type==4,"RSM unqualified source");
   require((needed&have)==needed,"RSM source reads unwritten lanes");};
  if(op==74){
   require(!v.sat,"RSM sample saturation control");auto coord=dx_vertex_operand(ins,k,false,true);read(coord,3);v.src.push_back(coord);
   auto resource=dx_vertex_operand(ins,k,false,true);require(resource.type==7&&!resource.modifier&&out.textures.contains(resource.index),"RSM sample texture");v.texture=resource.index;v.sampleSwizzle=resource.swizzle;
   require(k+2<=n&&ins[k++]==0x00106000&&out.samplers.contains(ins[k]),"RSM sample sampler");v.sampler=ins[k++];
   auto bias=dx_vertex_operand(ins,k,false,true);read(bias,1);require(bias.type==4&&bias.immediate[0]==0,"unqualified RSM sample bias");v.src.push_back(bias);
  }else for(size_t j=0;j<count;++j){auto a=dx_vertex_operand(ins,k,false,true);read(a,op==15?3:op==16?7:v.dst.mask);v.src.push_back(a);}
  require(k==n,"RSM operand extent");if(v.dst.type==0){require(v.dst.index<out.temps,"RSM writable temp");rw[v.dst.index]|=v.dst.mask;}else{require(v.dst.index<16&&(out.outputs[v.dst.index]&v.dst.mask)==v.dst.mask,"RSM writable output");ow[v.dst.index]|=v.dst.mask;}
  out.instructions.push_back(std::move(v));
 }
 require(ret&&out.outputs==ow,"RSM output completeness");return out;
}
inline std::string rsm_operand(const VertexOperand&x){auto y=x;y.modifier=0;auto v=dx_metal_operand(y);if(x.modifier==1)return "(-"+v+")";if(x.modifier==2)return "abs("+v+")";return v;}
inline std::string rsm_metal_function(const RSMProgram&p,bool fragment){
 std::string name=fragment?"rsm_fragment":"rsm_compute";
 std::string s="inline float4 "+name+"(thread const float4 *v,constant float4 *cb0,constant float4 *cb2,texture2d<float> t0,texture2d<float> t1,texture2d<float> t2,sampler s0){float4 r["+std::to_string(p.temps)+"]={};float4 o[1]={};\n";
 size_t i=0;
 for(auto&v:p.instructions){std::vector<std::string>a;for(auto&x:v.src)a.push_back(rsm_operand(x));std::string rhs;
  switch(v.opcode){
   case 0:rhs=a[0]+"+"+a[1];break;
   case 49:rhs="as_type<float4>(select(uint4(0),uint4(0xffffffffu),"+a[0]+"<"+a[1]+"))";break;
   case 50:rhs="fma("+a[0]+","+a[1]+","+a[2]+")";break;
   case 51:rhs="min("+a[0]+","+a[1]+")";break;
   case 54:rhs=a[0];break;
   case 55:rhs="select("+a[2]+","+a[1]+",as_type<uint4>("+a[0]+")!=uint4(0))";break;
   case 56:rhs=a[0]+"*"+a[1];break;
   case 74:{require(v.sampler==v.texture&&v.texture<3,"RSM sampler slot pairing");rhs="t"+std::to_string(v.texture)+".sample(s0,("+a[0]+").xy,"+(fragment?"bias(0.0f)":"level(0.0f)")+").";for(auto j:v.sampleSwizzle)rhs+="xyzw"[j];break;}
   default:throw std::invalid_argument("unsupported RSM arithmetic");
  }
  if(v.sat)rhs="saturate("+rhs+")";auto q="q"+std::to_string(i++);s+="float4 "+q+"="+rhs+";\n";auto d=std::string(v.dst.type==0?"r":"o")+"["+std::to_string(v.dst.index)+"]";
  for(size_t j=0;j<4;++j)if(v.dst.mask&(1u<<j)){s+=d+"."+"xyzw"[j]+"="+q+"."+"xyzw"[j]+";\n";}
 }
 return s+"return o[0];}\n";
}
inline std::string basepass_metal_function(const RSMProgram&p,bool fragment){
 std::string name=fragment?"basepass_fragment":"basepass_compute";
 std::string s="inline void "+name+"(thread const float4 *v,constant float4 *cb0,constant float4 *cb2,texture2d<float> t0,texture2d<float> t1,texture2d<float> t2,texture2d<float> t3,texture2d<float> t4,sampler s0,thread float4 *o,thread float4 *samples,thread float4 *coordinates){float4 r["+std::to_string(p.temps)+"]={};\n";
 size_t i=0;
 for(auto&v:p.instructions){std::vector<std::string>a;for(auto&x:v.src)a.push_back(rsm_operand(x));std::string rhs;
  switch(v.opcode){
   case 0:rhs=a[0]+"+"+a[1];break;
   case 15:rhs="float4(dot(("+a[0]+").xy,("+a[1]+").xy))";break;
   case 16:rhs="float4(dot(("+a[0]+").xyz,("+a[1]+").xyz))";break;
   case 49:rhs="as_type<float4>(select(uint4(0),uint4(0xffffffffu),"+a[0]+"<"+a[1]+"))";break;
   case 50:rhs="fma("+a[0]+","+a[1]+","+a[2]+")";break;
   case 51:rhs="min("+a[0]+","+a[1]+")";break;
   case 52:rhs="max("+a[0]+","+a[1]+")";break;
   case 54:rhs=a[0];break;
   case 55:rhs="select("+a[2]+","+a[1]+",as_type<uint4>("+a[0]+")!=uint4(0))";break;
   case 56:rhs=a[0]+"*"+a[1];break;
   case 68:rhs="rsqrt("+a[0]+")";break;
   case 75:rhs="sqrt("+a[0]+")";break;
   case 74:{require(v.sampler==v.texture&&v.texture<5,"base-pass sampler slot pairing");auto slot=std::to_string(v.texture);s+="coordinates["+slot+"]="+a[0]+";\n";s+="samples["+slot+"]=t"+slot+".sample(s0,("+a[0]+").xy,"+(fragment?"bias(0.0f)":"level(0.0f)")+");\n";rhs="samples["+slot+"].";for(auto j:v.sampleSwizzle)rhs+="xyzw"[j];break;}
   default:throw std::invalid_argument("unsupported base-pass arithmetic");
  }
  if(v.sat)rhs="saturate("+rhs+")";auto q="q"+std::to_string(i++);s+="float4 "+q+"="+rhs+";\n";auto d=std::string(v.dst.type==0?"r":"o")+"["+std::to_string(v.dst.index)+"]";
  for(size_t j=0;j<4;++j)if(v.dst.mask&(1u<<j)){s+=d+"."+"xyzw"[j]+"="+q+"."+"xyzw"[j]+";\n";}
 }
 return s+"}\n";
}
}
