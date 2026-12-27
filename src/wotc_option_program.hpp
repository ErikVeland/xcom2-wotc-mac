#pragma once
// Original constrained instruction-tree decoder for the four witnessed
// Engine.GameInfo option methods. Parses actual operands and validates
// control-flow destinations; does not execute or implement native semantics.
#include "wotc_startup_bindings.hpp"
#include <map>
namespace xcom_native {
enum class OptionOp{local,localOut,instance,defaultField,stateField,objectConst,returnValue,jump,jumpIfNot,
 assign,virtualCall,finalCall,globalCall,nameConst,stringConst,intConst,boolConst,emptyArg,primitiveCast,
 nativeCall,returnNothing,stop,nothing,self,noObject,end};
struct OptionNode{
 OptionOp op=OptionOp::nothing;
 uint32_t stored=0,memory=0,storedEnd=0,memoryEnd=0;
 int32_t object=0,integer=0;
 NameRef name{};
 std::string text; // transient local payload only; never included in receipts
 uint32_t target=0,native=0,cast=0;
 bool boolean=false;
 std::vector<OptionNode> children;
};
struct OptionProgram{
 uint32_t storedBytes=0,memoryBytes=0,tokens=0,branches=0,callCount=0;
 std::vector<OptionNode> statements;
 std::map<uint32_t,size_t> statementAt;
};
class OptionDecoder{
 const PackageMetadata& m_;
 int32_t method_;
 Cursor c_;
 uint32_t mem_=0,memCap_=0;
 OptionProgram program_;
 std::vector<uint32_t> targets_;
 bool ended_=false;
 void add(uint32_t n){require(mem_<=memCap_&&n<=memCap_-mem_,"option script memory extent");mem_+=n;}
 uint8_t byte(){c_.need(1);auto v=c_.b[c_.p++];add(1);return v;}
 uint16_t u16(){auto a=byte(),b=byte();return uint16_t(a)|uint16_t(b)<<8;}
 int32_t integer(){auto n=c_.i32();add(4);return n;}
 int32_t object(){auto r=c_.i32();if(r)m_.object(r);add(8);return r;}
 NameRef name(){auto idx=c_.i32(),num=c_.i32();require(idx>=0&&size_t(idx)<m_.nameTable.size()&&num>=0,"option name ref");add(8);return {m_.nameTable[idx],num};}
 void args(OptionNode& n,size_t depth){
  require(++program_.callCount<=1024,"option call cap");
  for(;;){
   c_.need(1);
   if(c_.b[c_.p]==0x16){byte();++program_.tokens;return;}
   require(n.children.size()<32,"option argument cap");n.children.push_back(expr(depth+1,true));
  }
 }
 OptionNode expr(size_t depth,bool argument=false){
  require(depth<=32&&program_.tokens<8192&&!ended_,"option instruction cap");
  OptionNode node;node.stored=uint32_t(c_.p);node.memory=mem_;auto op=byte();++program_.tokens;
  auto child=[&](){node.children.push_back(expr(depth+1));};
  auto local=[&](){node.object=object();require(node.object>0&&m_.object(node.object).outer==method_,"option local field owner");};
  switch(op){
   case 0:node.op=OptionOp::local;local();break;
   case 0x48:node.op=OptionOp::localOut;local();break;
   case 1:node.op=OptionOp::instance;node.object=object();break;
   case 2:node.op=OptionOp::defaultField;node.object=object();break;
   case 3:node.op=OptionOp::stateField;node.object=object();break;
   case 0x20:node.op=OptionOp::objectConst;node.object=object();break;
   case 4:require(!depth,"nested return");node.op=OptionOp::returnValue;child();break;
   case 6:case 7:
    require(!depth,"nested branch");node.op=op==6?OptionOp::jump:OptionOp::jumpIfNot;node.target=u16();
    require(node.target<memCap_,"option branch target range");targets_.push_back(node.target);++program_.branches;
    if(op==7)child();break;
   case 0x0f:node.op=OptionOp::assign;child();child();break;
   case 0x1b:case 0x37:node.op=op==0x1b?OptionOp::virtualCall:OptionOp::globalCall;node.name=name();args(node,depth);break;
   case 0x1c:node.op=OptionOp::finalCall;node.object=object();require(node.object,"null final call");args(node,depth);break;
   case 0x21:node.op=OptionOp::nameConst;node.name=name();break;
   case 0x1f:node.op=OptionOp::stringConst;for(;;){auto b=byte();if(!b)break;require(node.text.size()<4096,"option string cap");node.text.push_back(char(b));}break;
   case 0x1d:node.op=OptionOp::intConst;node.integer=integer();break;
   case 0x24:case 0x2c:node.op=OptionOp::intConst;node.integer=byte();break;
   case 0x25:case 0x26:node.op=OptionOp::intConst;node.integer=op==0x26;break;
   case 0x27:case 0x28:node.op=OptionOp::boolConst;node.boolean=op==0x27;break;
   case 0x4a:require(argument,"empty operand outside call");node.op=OptionOp::emptyArg;break;
   case 0x38:node.op=OptionOp::primitiveCast;node.cast=byte();require(node.cast==0x4a,"unqualified option cast");child();break;
   case 0x3a:node.op=OptionOp::returnNothing;local();break;
   case 8:node.op=OptionOp::stop;break;
   case 11:node.op=OptionOp::nothing;break;
   case 0x17:node.op=OptionOp::self;break;
   case 0x2a:node.op=OptionOp::noObject;break;
   case 0x2d: // observed bool wrapper: retain child and typed wrapping
    node.op=OptionOp::primitiveCast;node.cast=0x2d;child();break;
   case 0x51:throw std::invalid_argument("unqualified interface context");
   case 0x53:require(!depth&&c_.p==c_.b.size(),"option terminal extent");node.op=OptionOp::end;ended_=true;break;
   default:{
    require(op>=0x60,"unsupported option opcode");
    node.op=OptionOp::nativeCall;node.native=op>=0x70?op:uint32_t(op-0x60)*256+byte();
    const std::set<uint32_t> witnessed={122,123,124,126,127,128,146,153,251};
    require(witnessed.contains(node.native),"unqualified option native index");args(node,depth);break;}
  }
  node.storedEnd=uint32_t(c_.p);node.memoryEnd=mem_;return node;
 }
public:
 OptionDecoder(const PackageMetadata&m,int32_t method,std::span<const uint8_t> payload):m_(m),method_(method),c_{} {
  require(object_name(m,m.object(method).cls)=="Function","option function type");auto f=read_frontend_field(m,method,payload);
  require(f.scriptData&&f.scriptData<=65536&&f.scriptMemory<=131072,"option script range");
  program_.storedBytes=f.scriptData;program_.memoryBytes=f.scriptMemory;memCap_=f.scriptMemory;
  c_=Cursor{payload.subspan(f.scriptOffset,f.scriptData)};
 }
 OptionProgram decode(){
  while(c_.p<c_.b.size()){
   require(program_.statements.size()<2048,"option statement cap");
   require(program_.statementAt.emplace(mem_,program_.statements.size()).second,"option statement collision");
   program_.statements.push_back(expr(0));
  }
  require(ended_&&mem_==memCap_,"option exact script extent");
  for(auto t:targets_)require(program_.statementAt.contains(t),"option target not a statement boundary");
  return std::move(program_);
 }
};
struct OptionFormal{ScriptRef field;std::string kind;uint64_t flags=0;};
inline std::vector<OptionFormal> option_formals(const ScriptBindings& bindings,ScriptRef method){
 const auto&m=bindings.package(method.source).meta;auto bytes=bindings.payload(method);
 auto f=read_frontend_field(m,method.object,bytes);std::set<int32_t> seen;std::vector<OptionFormal> forms;
 for(auto r=f.children;r;){
  require(seen.size()<64&&seen.insert(r).second,"option formal chain");
  auto b=bindings.payload({method.source,r});auto child=read_frontend_field(m,r,b);
  auto kind=object_name(m,m.object(r).cls);
  require((kind=="StrProperty"||kind=="IntProperty"||kind=="BoolProperty")&&b.size()==48,"option formal profile");
  Cursor c{b,16};require(c.u32()==1,"option formal dimension");uint64_t low=c.u32(),high=c.u32();
  forms.push_back({{method.source,r},kind,low|(high<<32)});r=child.next;
 }
 return forms;
}
inline std::map<uint32_t,ScriptRef> actual_option_native_declarations(const ScriptBindings& bindings){
 auto core=bindings.root_class(0,"Object");require(core.has_value(),"Core.Object native declarations");
 const std::pair<uint32_t,const char*> wanted[]={{122,"EqualEqual_StrStr"},{123,"NotEqual_StrStr"},{124,"ComplementEqual_StrStr"},
 {126,"InStr"},{127,"Mid"},{128,"Left"},{146,"Add_IntInt"},{153,"GreaterEqual_IntInt"},{251,"Clamp"}};
 std::map<uint32_t,ScriptRef> result;
 for(auto [index,name]:wanted){
  auto fn=bindings.child(*core,ExactName::ansi(name),"Function");require(fn.has_value(),"native declaration missing");
  auto f=read_frontend_field(bindings.package(fn->source).meta,fn->object,bindings.payload(*fn));
  require(f.nativeToken==index&&(f.funcFlags&0x400),"native declaration token/flag mismatch");
  (void)option_formals(bindings,*fn);result.emplace(index,*fn);
 }
 return result;
}
}
