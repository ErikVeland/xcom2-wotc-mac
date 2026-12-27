#pragma once
// Original transactional startup instruction VM subset. Executes only known
// local/out-string forwarding, exact final/virtual calls, void return and
// state stop. Unsupported engine/native behavior is a hard blocker.
#include "wotc_startup_bindings.hpp"
#include "wotc_frontend_bytecode.hpp"
#include <memory>
#include <map>
#include <sstream>
namespace xcom_native {
struct StartupArg{std::shared_ptr<std::string> cell;bool out=false;};
struct StartupVmResult{bool complete=false,stateStopped=false;std::string blocker;std::vector<std::string> trace;};
class StartupVm{
 const ScriptBindings& bindings_;
 StartupVmResult result_;
 ScriptRef cls_;
 std::optional<ScriptRef> state_;
 size_t steps_=0;
 struct Frame{std::map<int32_t,StartupArg> locals;};
 static uint64_t flags(std::span<const uint8_t> b,const std::string& kind){
  size_t expected=(kind=="StrProperty"||kind=="IntProperty")?48:kind=="ObjectProperty"?52:kind=="ClassProperty"?56:0;
  require(expected&&b.size()==expected,"unqualified parameter/field type");
  Cursor c{b,16};require(c.u32()==1,"parameter dimension");uint64_t lo=c.u32(),hi=c.u32();return lo|(hi<<32);
 }
 void bind(Frame& frame,ScriptRef method,const SerializedField& field,std::span<const StartupArg> args){
  auto& m=bindings_.package(method.source).meta;
  size_t i=0;std::set<int32_t> seen;
  for(auto r=field.children;r;){
   require(seen.insert(r).second&&seen.size()<=256,"parameter chain bound");
   ScriptRef item{method.source,r};auto b=bindings_.payload(item);auto f=read_frontend_field(m,r,b);
   auto kind=object_name(m,m.object(r).cls);
   if(object_name(m,m.object(method.object).cls)=="State"&&(kind=="Function"||kind=="State")){r=f.next;continue;}
   // Observed Engine.InitGame includes exactly these typed locals. Only
   // string parameters/locals are allocated; non-string locals remain
   // unbound until their actual value semantics are implemented.
   auto fl=flags(b,kind);
   if(fl&0x80){
    require(kind=="StrProperty"&&!(fl&0x400)&&i<args.size(),"unsupported return/parameter type/count");
    bool out=(fl&0x100)!=0;
    require(args[i].cell&&out==args[i].out,"string parameter direction");
    frame.locals.emplace(r,StartupArg{out?args[i].cell:std::make_shared<std::string>(*args[i].cell),out});++i;
   }else if(kind=="StrProperty")frame.locals.emplace(r,StartupArg{std::make_shared<std::string>(),false});
   r=f.next;
  }
  require(i==args.size(),"argument count mismatch");
 }
 bool ancestor(ScriptRef owner,ScriptRef current,const char* kind){
  std::set<ScriptRef,ScriptRefLess> seen;
  while(true){
   require(bindings_.is_kind(current,kind)&&seen.insert(current).second&&seen.size()<=64,"class/state ancestry");
   if(owner==current)return true;
   auto s=bindings_.super(current);if(!s)return false;current=*s;
  }
 }
 void execute(ScriptRef method,std::span<const StartupArg> args,size_t depth){
  require(depth<16,"VM call depth");
  auto path=bindings_.qualified(method);result_.trace.push_back("enter "+path);
  require(bindings_.is_kind(method,"Function")||bindings_.is_kind(method,"State"),"unqualified callable");
  const auto& m=bindings_.package(method.source).meta;auto b=bindings_.payload(method);
  auto f=read_frontend_field(m,method.object,b);auto kind=object_name(m,m.object(method.object).cls);
  if(!f.scriptData)throw std::runtime_error("no qualified script body/native binding: "+path);
  require(f.scriptData<=65536&&f.scriptMemory<=131072,"VM script bounds");
  if(kind=="State")require(read_startup_script(m,method.object,b).beginAtZero,"unqualified Begin state entry");
  Frame frame;bind(frame,method,f,args);
  Cursor c{std::span<const uint8_t>(b).subspan(f.scriptOffset,f.scriptData)};uint32_t mem=0;
  auto add=[&](uint32_t n){require(mem<=f.scriptMemory&&n<=f.scriptMemory-mem,"VM memory extent");mem+=n;};
  auto byte=[&](){c.need(1);auto v=c.b[c.p++];add(1);return v;};
  auto object=[&](){auto r=c.i32();if(r)m.object(r);add(8);return r;};
  auto fname=[&](){auto n=c.i32(),i=c.i32();require(n>=0&&size_t(n)<m.nameTable.size()&&i>=0,"VM name ref");add(8);return ExactName{m.atoms[m.nameTable[n]],i};};
  auto get_arg=[&](){auto op=byte();require(op==0||op==0x48,"unsupported call argument expression");auto ref=object();
   auto found=frame.locals.find(ref);require(found!=frame.locals.end(),"unbound local field");
   if(op==0x48)require(found->second.out,"out argument is not a qualified reference");
   return StartupArg{op==0x48?found->second.cell:std::make_shared<std::string>(*found->second.cell),op==0x48};};
  auto call_args=[&](){std::vector<StartupArg> result;
   while(true){c.need(1);if(c.b[c.p]==0x16){byte();break;}require(result.size()<32,"argument limit");result.push_back(get_arg());}
   return result;};
  while(c.p<c.b.size()){
   require(++steps_<=1024,"VM instruction budget");auto pos=c.p;auto op=byte();
   if(op==0x1c||op==0x1b){
    std::optional<ScriptRef> target;
    if(op==0x1c){
     auto r=object();target=bindings_.resolve(method.source,r);
     if(!target)throw std::runtime_error("unresolved final call: "+path+" @"+std::to_string(pos));
     require(bindings_.is_kind(*target,"Function"),"final target type");
     auto owner=bindings_.resolve(target->source,bindings_.object(*target).outer);require(owner.has_value(),"final target owner");
     bool valid=ancestor(*owner,cls_,"Class");
     if(!valid&&state_)valid=ancestor(*owner,*state_,"State");
     require(valid,"final call target outside actual ancestry");
    }else{
     auto n=fname();target=bindings_.method(cls_,state_,n);
     if(!target)throw std::runtime_error("unresolved virtual call "+n.encoded.substr(1)+": "+path+" @"+std::to_string(pos));
    }
    auto arguments=call_args();result_.trace.push_back(std::string(op==0x1c?"final ":"virtual ")+bindings_.qualified(*target));
    execute(*target,arguments,depth+1);
   }else if(op==0x04){
    require(kind=="Function"&&byte()==0x0b&&byte()==0x53&&c.p==c.b.size()&&mem==f.scriptMemory,"unqualified void return");
    result_.trace.push_back("return "+path);return;
   }else if(op==0x08){
    require(kind=="State","stop outside state");result_.stateStopped=true;
    result_.trace.push_back("stop "+path);return;
   }else{
    std::ostringstream reason;reason<<"unsupported opcode 0x"<<std::hex<<unsigned(op)<<std::dec<<" at "<<path<<" stored offset "<<pos;
    throw std::runtime_error(reason.str());
   }
  }
  throw std::runtime_error("missing qualified terminal instruction: "+path);
 }
public:
 explicit StartupVm(const ScriptBindings& bindings):bindings_(bindings){}
 StartupVmResult run(ScriptRef cls,std::optional<ScriptRef> state,ScriptRef entry,std::span<const StartupArg> args){
  result_={};steps_=0;cls_=cls;state_=state;
  try{
   require(bindings_.is_kind(cls,"Class"),"unqualified runtime class");
   if(state){require(bindings_.is_kind(*state,"State"),"unqualified runtime state");
    auto owner=bindings_.resolve(state->source,bindings_.object(*state).outer);
    require(owner&&ancestor(*owner,cls,"Class"),"state owner ancestry");}
   if(bindings_.is_kind(entry,"State"))require(state&&*state==entry,"entry state mismatch");
   else {auto owner=bindings_.resolve(entry.source,bindings_.object(entry).outer);require(owner&&ancestor(*owner,cls,"Class"),"entry owner ancestry");}
   // Clone external arguments, preserve aliases within this private
   // transaction, and commit out values only once full execution returns.
   std::map<std::shared_ptr<std::string>,std::shared_ptr<std::string>,std::owner_less<std::shared_ptr<std::string>>> clones;
   std::vector<StartupArg> local;
   for(const auto& a:args){require(bool(a.cell),"null argument");auto [i,added]=clones.try_emplace(a.cell);if(added)i->second=std::make_shared<std::string>(*a.cell);local.push_back({i->second,a.out});}
   execute(entry,local,0);
   for(const auto& a:args)if(a.out)*a.cell=*clones.at(a.cell);
   result_.complete=true;
  }catch(const std::exception& e){result_.blocker=e.what();result_.complete=false;result_.stateStopped=false;}
  return result_;
 }
};
}
