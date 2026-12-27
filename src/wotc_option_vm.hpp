#pragma once
// Typed transactional evaluator for witnessed option-method script trees.
// Opt-in installed-revision arithmetic and ASCII string witnesses only.
// Unsupported native declarations, casts and contexts fail closed.
#include "wotc_option_program.hpp"
#include "wotc_option_primitives.hpp"
#include <memory>
#include <variant>
namespace xcom_native {
using OptionValue=std::variant<int32_t,bool,std::string>;
enum class OptionType{integer,boolean,string};
inline OptionType option_type(const std::string& k){
 if(k=="IntProperty")return OptionType::integer;
 if(k=="BoolProperty")return OptionType::boolean;
 if(k=="StrProperty")return OptionType::string;
 throw std::invalid_argument("option value type");
}
inline OptionType option_type(const OptionValue& v){
 return std::holds_alternative<int32_t>(v)?OptionType::integer:
  std::holds_alternative<bool>(v)?OptionType::boolean:OptionType::string;
}
struct OptionCell{OptionType type;std::optional<OptionValue> value;};
using OptionCellPtr=std::shared_ptr<OptionCell>;
struct OptionArgument{OptionCellPtr cell;bool out=false;};
struct OptionVmResult{
 bool complete=false;std::optional<OptionValue> value;
 std::string blocker;std::vector<std::string> trace;size_t steps=0;
};
class OptionVm{
 const ScriptBindings& bindings_;
 std::set<ScriptRef,ScriptRefLess> accepted_;
 std::map<uint32_t,ScriptRef> native_;
 ScriptRef cls_;
 bool witnessed_=false;
 OptionVmResult result_;
 struct Eval{std::optional<OptionValue> value;OptionCellPtr cell;bool empty=false;};
 struct Frame{std::map<int32_t,OptionCellPtr> cells;std::optional<OptionType> returnType;};
 static OptionValue value(const Eval& e){
  require(!e.empty,"empty option value");
  if(e.cell){require(e.cell->value.has_value(),"uninitialized option cell");return *e.cell->value;}
  require(e.value.has_value(),"void option value");return *e.value;
 }
 static OptionCellPtr cell(OptionType t,std::optional<OptionValue> v={}){
  if(v)require(option_type(*v)==t,"option typed cell");
  return std::make_shared<OptionCell>(OptionCell{t,std::move(v)});
 }
 void step(){
  require(result_.steps<16384,"option VM budget");++result_.steps;
 }
 Frame bind(ScriptRef fn,std::span<const Eval> args){
  Frame frame;size_t next=0;
  for(auto form:option_formals(bindings_,fn)){
   auto t=option_type(form.kind);bool parm=(form.flags&0x80)!=0,out=(form.flags&0x100)!=0,ret=(form.flags&0x400)!=0;
   OptionCellPtr slot;
   if(ret){require(parm&&out&&!frame.returnType,"option return declaration");frame.returnType=t;slot=cell(t);}
   else if(parm){
    require(next<args.size()&&!args[next].empty,"option argument count/default");
    const auto& a=args[next++];
    if(out){require(a.cell&&a.cell->type==t,"option out argument type");slot=a.cell;}
    else slot=cell(t,value(a));
   }else slot=cell(t); // unwritten locals are uninitialized, not guessed
   require(frame.cells.emplace(form.field.object,std::move(slot)).second,"option duplicate field");
  }
  require(next==args.size(),"option formal count");return frame;
 }
 Eval invoke_native(uint32_t index,std::span<const Eval> args,ScriptRef context){
  auto found=native_.find(index);require(found!=native_.end(),"unqualified native index");
  auto fn=found->second;size_t n=0,omitted=0;bool ret=false;
  for(auto form:option_formals(bindings_,fn)){
   if(!(form.flags&0x80))continue;
   if(form.flags&0x400){require(!ret,"duplicate native return");ret=true;continue;}
   require(n<args.size()&&!(form.flags&0x100),"unqualified native argument declaration");
   auto& a=args[n++];
   if(a.empty){require(form.flags&0x10,"missing required native argument");++omitted;}
   else require(option_type(value(a))==option_type(form.kind),"native argument type");
  }
  require(n==args.size(),"native argument count");
  auto target=bindings_.qualified(fn);result_.trace.push_back("native declaration "+target+" index "+std::to_string(index)+" omitted "+std::to_string(omitted));
  if(witnessed_){
   auto integer=[&](size_t i){return std::get<int32_t>(value(args[i]));};
   auto string=[&](size_t i){return std::get<std::string>(value(args[i]));};
   std::optional<OptionValue> out;
   if(index==128&&target=="Core.Object.Left"&&omitted==0)out=witnessed_left(string(0),integer(1));
   else if(index==127&&target=="Core.Object.Mid"&&(omitted==0||args[2].empty))out=witnessed_mid(string(0),integer(1),args[2].empty?INT32_MAX:integer(2));
   else if(index==126&&target=="Core.Object.InStr"&&omitted==3&&args[2].empty&&args[3].empty&&args[4].empty)out=witnessed_instr(string(0),string(1));
   else if(index==122&&target=="Core.Object.EqualEqual_StrStr"&&omitted==0&&bindings_.qualified(context)=="Engine.GameInfo.GrabOption")out=witnessed_str_equal(string(0),string(1),false);
   else if(index==123&&target=="Core.Object.NotEqual_StrStr"&&omitted==0)out=!witnessed_str_equal(string(0),string(1),false);
   else if(index==124&&target=="Core.Object.ComplementEqual_StrStr"&&omitted==0)out=witnessed_str_equal(string(0),string(1),true);
   else if(index==146&&target=="Core.Object.Add_IntInt"&&omitted==0)out=witnessed_int_add(integer(0),integer(1));
   else if(index==153&&target=="Core.Object.GreaterEqual_IntInt"&&omitted==0)out=witnessed_int_ge(integer(0),integer(1));
   else if(index==251&&target=="Core.Object.Clamp"&&omitted==0)out=witnessed_int_clamp(integer(0),integer(1),integer(2));
   if(out){result_.trace.push_back("witnessed return "+target);return {*out,{},false};}
  }
  throw std::runtime_error("unverified native semantics: "+target+" (index "+std::to_string(index)+", omitted "+std::to_string(omitted)+")");
 }
 Eval eval(const OptionNode& node,ScriptRef fn,Frame& frame,size_t depth){
  require(depth<32,"option expression depth");step();
  auto one=[&](){require(node.children.size()==1,"option unary extent");return eval(node.children[0],fn,frame,depth+1);};
  switch(node.op){
   case OptionOp::local:case OptionOp::localOut:{
    auto it=frame.cells.find(node.object);require(it!=frame.cells.end(),"unbound local option field");return {{},it->second,false};}
   case OptionOp::stringConst:return {OptionValue(node.text),{},false};
   case OptionOp::intConst:return {OptionValue(node.integer),{},false};
   case OptionOp::boolConst:return {OptionValue(node.boolean),{},false};
   case OptionOp::emptyArg:return {{},{},true};
   case OptionOp::assign:{
    require(node.children.size()==2,"option assignment extent");
    auto dest=eval(node.children[0],fn,frame,depth+1);require(bool(dest.cell),"option assignment lvalue");
    auto v=value(eval(node.children[1],fn,frame,depth+1));require(option_type(v)==dest.cell->type,"option assignment type");
    dest.cell->value=v;return {std::move(v),{},false};}
   case OptionOp::primitiveCast:{
    auto v=value(one());
    if(node.cast==0x2d){require(option_type(v)==OptionType::boolean,"option bool wrapper");return {v,{},false};}
    if(witnessed_&&node.cast==0x4a&&option_type(v)==OptionType::string){auto out=witnessed_decimal(std::get<std::string>(v));result_.trace.push_back("witnessed decimal cast");return {OptionValue(out),{},false};}
    throw std::runtime_error("unverified primitive cast semantics");}
   case OptionOp::virtualCall:case OptionOp::globalCall:case OptionOp::finalCall:case OptionOp::nativeCall:{
    std::vector<Eval> args;args.reserve(node.children.size());
    for(auto& child:node.children)args.push_back(eval(child,fn,frame,depth+1));
    if(node.op==OptionOp::nativeCall)return invoke_native(node.native,args,fn);
    std::optional<ScriptRef> target;
    if(node.op==OptionOp::finalCall)target=bindings_.resolve(fn.source,node.object);
    else {const auto&m=bindings_.package(fn.source).meta;target=bindings_.method(cls_,std::nullopt,{m.atoms.at(node.name.atom),node.name.instance});}
    require(target&&accepted_.contains(*target),"unqualified option call");
    result_.trace.push_back("call "+bindings_.qualified(*target));
    return {execute(*target,args,depth+1),{},false};}
   default:throw std::runtime_error("unsupported option expression");
  }
 }
 std::optional<OptionValue> execute(ScriptRef fn,std::span<const Eval> args,size_t depth){
  require(depth<16&&accepted_.contains(fn),"option frame bound/identity");
  result_.trace.push_back("enter "+bindings_.qualified(fn));
  auto b=bindings_.payload(fn);const auto&m=bindings_.package(fn.source).meta;auto p=OptionDecoder(m,fn.object,b).decode();
  auto frame=bind(fn,args);size_t pc=0;
  auto jump=[&](uint32_t target){auto i=p.statementAt.find(target);require(i!=p.statementAt.end(),"unqualified jump target");pc=i->second;};
  while(pc<p.statements.size()){
   step();auto& st=p.statements[pc];
   switch(st.op){
    case OptionOp::jump:jump(st.target);break;
    case OptionOp::jumpIfNot:{
     require(st.children.size()==1,"condition extent");auto v=value(eval(st.children[0],fn,frame,depth+1));require(option_type(v)==OptionType::boolean,"condition type");
     if(!std::get<bool>(v))jump(st.target);else ++pc;break;}
    case OptionOp::returnValue:{
     require(st.children.size()==1,"return extent");
     if(!frame.returnType){require(st.children[0].op==OptionOp::nothing,"void return value");result_.trace.push_back("return "+bindings_.qualified(fn));return std::nullopt;}
     auto v=value(eval(st.children[0],fn,frame,depth+1));require(option_type(v)==*frame.returnType,"option return type");result_.trace.push_back("return "+bindings_.qualified(fn));return v;}
    case OptionOp::returnNothing:throw std::runtime_error("unqualified ReturnNothing runtime semantics");
    case OptionOp::end:throw std::runtime_error("option fall-through without qualified return");
    default:(void)eval(st,fn,frame,depth+1);++pc;break;
   }
  }
  throw std::runtime_error("option execution fell through");
 }
public:
 OptionVm(const ScriptBindings& b,std::set<ScriptRef,ScriptRefLess> accepted,std::map<uint32_t,ScriptRef> native,bool witnessed=false)
  :bindings_(b),accepted_(std::move(accepted)),native_(std::move(native)),witnessed_(witnessed){require(!accepted_.empty()&&accepted_.size()<=16,"option accepted method cap");}
 OptionVmResult run(ScriptRef cls,ScriptRef entry,std::span<const OptionArgument> args){
  result_={};cls_=cls;
  try{
   require(bindings_.is_kind(cls,"Class")&&accepted_.contains(entry),"option root identity");
   std::map<OptionCellPtr,OptionCellPtr,std::owner_less<OptionCellPtr>> clones;std::vector<Eval> local;
   for(auto& a:args){
    require(bool(a.cell),"null option argument");auto [i,added]=clones.try_emplace(a.cell);
    if(added)i->second=cell(a.cell->type,a.cell->value);
    if(a.out)local.push_back({{},i->second,false});
    else{require(a.cell->value.has_value(),"uninitialized input");local.push_back({a.cell->value,{},false});}
   }
   result_.value=execute(entry,local,0);
   for(auto& a:args)if(a.out)a.cell->value=clones.at(a.cell)->value;
   result_.complete=true;
  }catch(const std::exception&e){result_.complete=false;result_.value.reset();result_.blocker=e.what();}
  return result_;
 }
};
}
