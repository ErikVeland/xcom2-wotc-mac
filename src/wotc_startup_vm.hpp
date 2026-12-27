#pragma once
// Original transactional startup instruction VM subset. Executes only known
// local/out-string forwarding, exact final/virtual calls, void return and
// state stop. Unsupported engine/native behavior is a hard blocker.
#include "wotc_startup_bindings.hpp"
#include "wotc_frontend_bytecode.hpp"
#include "wotc_option_vm.hpp"
#include "wotc_startup_baseline.hpp"
#include "wotc_float_primitives.hpp"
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
 bool declaredFixture_=false;
 bool constructorWitness_=false;
 std::map<ScriptRef,DeclaredScalar,ScriptRefLess> declaredFields_;
 struct Frame{std::map<int32_t,StartupArg> locals;};
 static uint64_t flags(std::span<const uint8_t> b,const std::string& kind){
  size_t expected=(kind=="StrProperty"||kind=="IntProperty"||kind=="BoolProperty"||kind=="FloatProperty")?48:kind=="ObjectProperty"?52:kind=="ClassProperty"?56:0;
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
 // Verify exact native declaration identity and formal directions; this
 // deliberately does not install a native implementation.
 void signature(ScriptRef fn,std::span<const std::string> types,bool intReturn,const char* returnKind="IntProperty"){
  const auto&m=bindings_.package(fn.source).meta;auto bytes=bindings_.payload(fn);
  auto f=read_frontend_field(m,fn.object,bytes);size_t n=0;bool ret=false;
  std::set<int32_t> seen;
  for(auto r=f.children;r;){
   require(seen.insert(r).second&&seen.size()<=64,"expression signature bound");
   auto b=bindings_.payload({fn.source,r});auto d=read_frontend_field(m,r,b);
   auto k=object_name(m,m.object(r).cls);auto fl=flags(b,k);
   if(fl&0x80){
    if(fl&0x400){require(!ret&&intReturn&&k==returnKind&&(fl&0x100),"expression return signature");ret=true;}
    else {require(n<types.size()&&k==types[n]&&!(fl&0x100),"expression input signature");++n;}
   }
   r=d.next;
  }
  require(n==types.size()&&ret==intReturn,"expression signature count");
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
  auto instance=[&](const char* kindName){
   require(byte()==0x01,"instance field expression");
   auto r=object();auto target=bindings_.resolve(method.source,r);
   if(!target)throw std::runtime_error("unresolved instance field: "+path+" @"+std::to_string(c.p));
   if(kindName&&!bindings_.is_kind(*target,kindName))throw std::runtime_error("unqualified instance field kind: "+bindings_.qualified(*target)+" in "+path+" @"+std::to_string(c.p));
   auto owner=bindings_.resolve(target->source,bindings_.object(*target).outer);
   require(owner&&ancestor(*owner,cls_,"Class"),"instance field ancestry");return *target;
  };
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
   }else if(op==0x0f){
    c.need(1);
    if(c.b[c.p]==0){
     byte();auto ref=object();auto dest=frame.locals.find(ref);
     require(dest!=frame.locals.end()&&dest->second.cell,"unbound string assignment target");
     c.need(1);
     if(declaredFixture_&&c.b[c.p]==0x1b){
      require(bindings_.qualified({method.source,ref})=="Engine.GameInfo.InitGame.InOpt","unqualified local option destination");
      byte();auto n=fname();auto option=bindings_.method(cls_,state_,n);require(option&&n==ExactName::ansi("ParseOption"),"unqualified local option call");
      const std::string types[]={"StrProperty","StrProperty"};signature(*option,types,true,"StrProperty");
      auto arg=get_arg();require(!arg.out&&byte()==0x1f,"local option input");std::string key;
      for(auto v=byte();v;v=byte()){require(key.size()<1024,"local option key bound");key.push_back(char(v));}
      require(key=="GameSpeed"&&byte()==0x16,"unqualified local option key");
      auto engine=bindings_.root_class(1,"GameInfo");require(engine.has_value(),"declared option owner");
      std::set<ScriptRef,ScriptRefLess> accepted;
      for(auto name:{"GetIntOption","ParseOption","GrabOption","GetKeyValue"}){
       auto r=bindings_.method(*engine,std::nullopt,ExactName::ansi(name));require(r.has_value(),"declared option closure");accepted.insert(*r);
      }
      auto options=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(*arg.cell)});
      auto search=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(key)});
      OptionArgument arguments[]={{options,false},{search,false}};
      auto res=OptionVm(bindings_,std::move(accepted),actual_option_native_declarations(bindings_),true).run(cls_,*option,arguments);
      for(auto& line:res.trace)result_.trace.push_back("option "+line);
      if(!(res.complete&&res.value&&std::holds_alternative<std::string>(*res.value)))throw std::runtime_error("local option execution: "+res.blocker);
      *dest->second.cell=std::get<std::string>(*res.value);
     }else{
      auto value=get_arg();require(!value.out,"assignment value is out reference");*dest->second.cell=*value.cell;
     }
     result_.trace.push_back("assign local "+bindings_.qualified({method.source,ref}));
    }else{
     auto destination=instance(nullptr);
     if(bindings_.is_kind(destination,"FloatProperty")){
      require(declaredFixture_&&bindings_.qualified(destination)=="Engine.GameInfo.GameDifficulty","unqualified floating instance assignment");
      require(byte()==0xf5,"difficulty FMax token");
      auto core=bindings_.root_class(0,"Object");require(core.has_value(),"Core.Object class");
      auto fmax=bindings_.child(*core,ExactName::ansi("FMax"),"Function");require(fmax.has_value(),"FMax declaration");
      auto native=read_frontend_field(bindings_.package(fmax->source).meta,fmax->object,bindings_.payload(*fmax));
      require(native.nativeToken==245&&(native.funcFlags&0x400),"FMax identity");
      const std::string floats[]={"FloatProperty","FloatProperty"};signature(*fmax,floats,true,"FloatProperty");
      require(byte()==0x1e,"difficulty literal");uint32_t raw=uint32_t(c.i32());add(4);require(raw==0,"unqualified difficulty lower bound");
      require(byte()==0x38&&byte()==0x3f&&byte()==0x1b,"difficulty int to float and virtual call");
      auto n=fname();auto option=bindings_.method(cls_,state_,n);require(option&&n==ExactName::ansi("GetIntOption"),"difficulty option binding");
      const std::string opts[]={"StrProperty","StrProperty","IntProperty"};signature(*option,opts,true);
      auto arg=get_arg();require(!arg.out,"difficulty option argument");
      require(byte()==0x1f,"difficulty option key");std::string key;for(auto v=byte();v;v=byte()){require(key.size()<1024,"difficulty key cap");key.push_back(char(v));}
      require(key=="Difficulty"&&byte()==0x38&&byte()==0x44,"difficulty float-to-int cast");
      require(instance("FloatProperty")==destination&&byte()==0x16&&byte()==0x16,"difficulty fallback/terminators");
      auto initial=std::get<float>(declaredFields_.at(destination));
      auto engine=bindings_.root_class(1,"GameInfo");require(engine.has_value(),"declared option owner");
      std::set<ScriptRef,ScriptRefLess> accepted;
      for(auto name:{"GetIntOption","ParseOption","GrabOption","GetKeyValue"}){
       auto r=bindings_.method(*engine,std::nullopt,ExactName::ansi(name));require(r.has_value(),"declared option closure");accepted.insert(*r);
      }
      auto options=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(*arg.cell)});
      auto search=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(key)});
      auto fallback=std::make_shared<OptionCell>(OptionCell{OptionType::integer,OptionValue(witnessed_float_to_int(initial))});
      OptionArgument arguments[]={{options,false},{search,false},{fallback,false}};
      auto res=OptionVm(bindings_,std::move(accepted),actual_option_native_declarations(bindings_),true).run(cls_,*option,arguments);
      for(auto& line:res.trace)result_.trace.push_back("option "+line);
      if(!(res.complete&&res.value&&std::holds_alternative<int32_t>(*res.value)))throw std::runtime_error("difficulty option execution: "+res.blocker);
      auto value=std::get<int32_t>(*res.value);
      // Exact conversion domain only: every integer <= 2^24 in magnitude is
      // exactly representable; refuse unqualified FPU rounding modes.
      float assigned=witnessed_fmax(0.0f,witnessed_int_to_float(value));
      declaredFields_[destination]=assigned;result_.trace.push_back("provisional declared CDO/config fixture assignment "+bindings_.qualified(destination)+" = "+std::to_string(assigned));
      continue;
     }
     if(constructorWitness_&&bindings_.is_kind(destination,"ObjectProperty")){
      require(bindings_.qualified(destination)=="Engine.GameInfo.BroadcastHandler"&&byte()==0x1c,"unqualified object assignment");
      auto spawn=bindings_.resolve(method.source,object());require(spawn&&bindings_.qualified(*spawn)=="Engine.Actor.Spawn","exact Spawn target");
      auto spawnField=read_frontend_field(bindings_.package(spawn->source).meta,spawn->object,bindings_.payload(*spawn));
      require(spawnField.nativeToken==0&&(spawnField.funcFlags&0x400),"Spawn name-bound native declaration");
      auto src=instance("ClassProperty");require(bindings_.qualified(src)=="Engine.GameInfo.BroadcastHandlerClass","Spawn class field");
      for(int i=0;i<7;++i)require(byte()==0x4a,"Spawn omitted argument structure");
      require(byte()==0x16,"Spawn call terminator");
      const std::string expectedKinds[]={"ClassProperty","ObjectProperty","NameProperty","StructProperty","StructProperty","ObjectProperty","BoolProperty","ByteProperty","ObjectProperty"};
      const uint32_t expectedSizes[]={56,52,48,52,52,52,48,52,52};
      const uint64_t expectedFlags[]={0x80,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0xd80};
      auto& sm=bindings_.package(spawn->source).meta;auto formal=spawnField.children;
      for(size_t i=0;i<9;++i){
       require(formal>0,"Spawn formal extent");auto bytes=bindings_.payload({spawn->source,formal});
       require(object_name(sm,sm.object(formal).cls)==expectedKinds[i]&&bytes.size()==expectedSizes[i],"Spawn formal type/size");
       Cursor fc{bytes,16};require(fc.u32()==1,"Spawn formal scalar");uint64_t lo=fc.u32(),hi=fc.u32();
       require((lo|(hi<<32))==expectedFlags[i],"Spawn formal flags");
       formal=read_frontend_field(sm,formal,bytes).next;
      }
      require(formal==0,"Spawn formal chain end");
      auto desired=bindings_.root_class(1,"BroadcastHandler"),actor=bindings_.root_class(1,"Actor");
      require(desired&&actor&&ancestor(*actor,*desired,"Class"),"Spawn actual class ancestry");
      auto targetBytes=bindings_.payload(destination),classBytes=bindings_.payload(src);
      require(targetBytes.size()==52&&classBytes.size()==56,"Spawn property profile");
      Cursor targetCursor{targetBytes,48},classCursor{classBytes,52};
      require(bindings_.resolve(destination.source,targetCursor.i32())==desired&&bindings_.resolve(src.source,classCursor.i32())==desired,"Spawn property class compatibility");
      auto inherited=inherited_baseline(bindings_,cls_,true);
      std::optional<ScriptRef> chosen;uint32_t chosenTag=0;
      for(auto layer:inherited.lineage){
       const auto& lm=bindings_.package(layer.source).meta;
       auto cdo=class_default_ref(lm,layer.object,bindings_.payload(layer));auto bytes=bindings_.payload({layer.source,cdo});
       for(auto tag:read_cdo_envelopes(lm,cdo,bytes)){
        if(ascii_name(lm,tag.name)!="BroadcastHandlerClass")continue;
        require(ascii_name(lm,tag.type)=="ObjectProperty"&&!tag.arrayIndex&&tag.valueSize==4,"Spawn CDO class tag");
        Cursor value{bytes,tag.valueOffset};chosen=bindings_.resolve(layer.source,value.i32());chosenTag=tag.tagOffset;
       }
      }
      require(chosen==desired&&chosenTag==508,"actual BroadcastHandlerClass CDO value");
      result_.trace.push_back("resolved actual Actor.Spawn class Engine.BroadcastHandler, seven omitted arguments, CDO tag 508");
      throw std::runtime_error("unconstructed GWorld: actual AActor::execSpawn -> UWorld::SpawnActor");
     }
     require(bindings_.is_kind(destination,"IntProperty"),"unqualified instance assignment property");
     if(declaredFixture_&&bindings_.qualified(destination)=="Engine.GameInfo.TimeLimit"){
      require(byte()==0xfa&&byte()==0x25&&byte()==0x1b,"TimeLimit Max/get option structure");
      auto n=fname();auto option=bindings_.method(cls_,state_,n);require(option&&n==ExactName::ansi("GetIntOption"),"TimeLimit option binding");
      const std::string types[]={"StrProperty","StrProperty","IntProperty"};signature(*option,types,true);
      auto arg=get_arg();require(!arg.out&&byte()==0x1f,"TimeLimit option input");
      std::string key;for(auto v=byte();v;v=byte()){require(key.size()<1024,"TimeLimit key cap");key.push_back(char(v));}
      require(key=="TimeLimit"&&instance("IntProperty")==destination&&byte()==0x16&&byte()==0x16,"TimeLimit assignment extent");
      auto core=bindings_.root_class(0,"Object");require(core.has_value(),"TimeLimit native owner");
      auto max=bindings_.child(*core,ExactName::ansi("Max"),"Function");require(max.has_value(),"TimeLimit Max declaration");
      auto decl=read_frontend_field(bindings_.package(max->source).meta,max->object,bindings_.payload(*max));
      require(decl.nativeToken==250&&(decl.funcFlags&0x400),"TimeLimit Max identity");
      const std::string ints[]={"IntProperty","IntProperty"};signature(*max,ints,true);
      require(!declaredFields_.contains(destination),"TimeLimit now has declared value; qualification must advance");
      result_.trace.push_back("assignment dependency "+bindings_.qualified(destination)+" via GetIntOption and native Max index 250");
      if(!constructorWitness_)throw std::runtime_error("unconstructed TimeLimit fallback: no declared CDO/config value");
      // The verified normal class-allocation/default-copy fixture gives zero
      // at the native GameInfo word 0x2a4, beyond AInfo's 0x288 prefix.
      // No assumption about a live actor or arbitrary archetype is made.
      auto engine=bindings_.root_class(1,"GameInfo");require(engine.has_value(),"declared option owner");
      std::set<ScriptRef,ScriptRefLess> accepted;
      for(auto name:{"GetIntOption","ParseOption","GrabOption","GetKeyValue"}){
       auto r=bindings_.method(*engine,std::nullopt,ExactName::ansi(name));require(r.has_value(),"declared option closure");accepted.insert(*r);
      }
      auto options=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(*arg.cell)});
      auto search=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(key)});
      auto fallback=std::make_shared<OptionCell>(OptionCell{OptionType::integer,OptionValue(int32_t(0))});
      OptionArgument arguments[]={{options,false},{search,false},{fallback,false}};
      auto res=OptionVm(bindings_,std::move(accepted),actual_option_native_declarations(bindings_),true).run(cls_,*option,arguments);
      for(auto& line:res.trace)result_.trace.push_back("option "+line);
      if(!(res.complete&&res.value&&std::holds_alternative<int32_t>(*res.value)))throw std::runtime_error("TimeLimit option execution: "+res.blocker);
      auto assigned=std::max(int32_t(0),std::get<int32_t>(*res.value));
      declaredFields_[destination]=assigned;
      result_.trace.push_back("provisional constructor-backed default fixture assignment Engine.GameInfo.TimeLimit = "+std::to_string(assigned));
      continue;
     }
     require(byte()==0xfb,"unqualified instance assignment expression");
     auto core=bindings_.root_class(0,"Object");require(core.has_value(),"Core.Object class");
     auto clamp=bindings_.child(*core,ExactName::ansi("Clamp"),"Function");
     require(clamp.has_value(),"native Clamp declaration");
     auto native=read_frontend_field(bindings_.package(clamp->source).meta,clamp->object,bindings_.payload(*clamp));
     require(native.nativeToken==251&&(native.funcFlags&0x400),"native index/flag mismatch");
     const std::string ints[]={"IntProperty","IntProperty","IntProperty"};signature(*clamp,ints,true);
     require(byte()==0x1b,"unqualified Clamp first argument");
     auto n=fname();auto option=bindings_.method(cls_,state_,n);require(option.has_value(),"option method binding");
     require(n==ExactName::ansi("GetIntOption"),"unqualified option method");
     const std::string opts[]={"StrProperty","StrProperty","IntProperty"};signature(*option,opts,true);
     auto arg=get_arg();require(!arg.out,"option argument direction");
     require(byte()==0x1f,"unqualified option string constant");
     std::string key;for(auto v=byte();v;v=byte()){require(key.size()<1024,"option string bound");key.push_back(char(v));}
     auto current=instance("IntProperty");require(current==destination,"unexpected option fallback field");
     require(byte()==0x16&&byte()==0x25,"option/clamp argument terminator");
     auto maximum=instance("IntProperty");require(byte()==0x16,"clamp argument terminator");
     result_.trace.push_back("assignment dependency "+bindings_.qualified(destination));
     result_.trace.push_back("virtual declaration "+bindings_.qualified(*option));
     result_.trace.push_back("native declaration "+bindings_.qualified(*clamp)+" index 251");
     result_.trace.push_back("instance dependency "+bindings_.qualified(maximum));
     if(!declaredFixture_)throw std::runtime_error("unconstructed instance values and unimplemented native Clamp: "+path+" @"+std::to_string(pos));
     auto dstName=bindings_.qualified(destination),maxName=bindings_.qualified(maximum);
     require((dstName=="Engine.GameInfo.MaxPlayers"&&maxName=="Engine.GameInfo.MaxPlayersAllowed")||(dstName=="Engine.GameInfo.MaxSpectators"&&maxName=="Engine.GameInfo.MaxSpectatorsAllowed"),"unqualified declared assignment destination");
     require(declaredFields_.contains(destination)&&declaredFields_.contains(maximum),"missing declared fixture values");
     auto initial=std::get<int32_t>(declaredFields_.at(destination)), limit=std::get<int32_t>(declaredFields_.at(maximum));
     auto engine=bindings_.root_class(1,"GameInfo");require(engine.has_value(),"declared option owner");
     std::set<ScriptRef,ScriptRefLess> accepted;
     for(auto name:{"GetIntOption","ParseOption","GrabOption","GetKeyValue"}){
      auto r=bindings_.method(*engine,std::nullopt,ExactName::ansi(name));require(r.has_value(),"declared option closure");accepted.insert(*r);
     }
     auto options=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(*arg.cell)});
     auto search=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(key)});
     auto fallback=std::make_shared<OptionCell>(OptionCell{OptionType::integer,OptionValue(initial)});
     OptionArgument arguments[]={{options,false},{search,false},{fallback,false}};
     OptionVm vm(bindings_,std::move(accepted),actual_option_native_declarations(bindings_),true);
     auto res=vm.run(cls_,*option,arguments);
     for(auto& line:res.trace)result_.trace.push_back("option "+line);
     if(!(res.complete&&res.value&&std::holds_alternative<int32_t>(*res.value)))throw std::runtime_error("declared option execution: "+res.blocker);
     auto assigned=witnessed_int_clamp(std::get<int32_t>(*res.value),0,limit);
     declaredFields_[destination]=assigned;
     result_.trace.push_back("provisional declared CDO/config fixture assignment "+bindings_.qualified(destination)+" = "+std::to_string(assigned));

    }
   }else if(op==0x07){
    auto lo=byte(),hi=byte();uint32_t target=uint32_t(lo)|(uint32_t(hi)<<8);
    require(target<f.scriptMemory,"conditional target range");
    c.need(1);
    if(declaredFixture_&&c.b[c.p]==123){
     byte();auto value=get_arg();require(!value.out&&byte()==0x1f&&byte()==0&&byte()==0x16,"unqualified GameSpeed condition");
     auto core=bindings_.root_class(0,"Object");require(core.has_value(),"GameSpeed native owner");
     auto ne=bindings_.child(*core,ExactName::ansi("NotEqual_StrStr"),"Function");require(ne.has_value(),"GameSpeed native declaration");
     auto decl=read_frontend_field(bindings_.package(ne->source).meta,ne->object,bindings_.payload(*ne));
     require(decl.nativeToken==123&&(decl.funcFlags&0x400),"GameSpeed native identity");
     const std::string strings[]={"StrProperty","StrProperty"};signature(*ne,strings,true,"BoolProperty");
     if(!witnessed_str_equal(*value.cell,"",false))throw std::runtime_error("unqualified runtime SetGameSpeed side effects");
     // Validate the precise skipped call and statement destination, never
     // execute its unqualified float cast or world-state side effects.
     require(byte()==0x1b,"GameSpeed skipped virtual call");
     auto name=fname();auto fn=bindings_.method(cls_,state_,name);
     require(fn&&name==ExactName::ansi("SetGameSpeed"),"GameSpeed skipped target");
     require(byte()==0x38&&byte()==0x4c,"GameSpeed skipped string/float cast");
     require(*get_arg().cell==*value.cell&&byte()==0x16&&mem==target,"GameSpeed branch target boundary");
     result_.trace.push_back("declared GameSpeed option empty; skipped actual "+bindings_.qualified(*fn)+" at exact branch target "+std::to_string(target));
     continue;
    }
    require(byte()==0x2d,"unqualified bool expression");
    auto condition=instance("BoolProperty");
    result_.trace.push_back("conditional instance "+bindings_.qualified(condition)+" target memory "+std::to_string(target));
    throw std::runtime_error("unconstructed instance boolean: "+bindings_.qualified(condition));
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
 explicit StartupVm(const ScriptBindings& bindings,bool declaredFixture=false,bool constructorWitness=false):bindings_(bindings),declaredFixture_(declaredFixture),constructorWitness_(constructorWitness){}
 StartupVmResult run(ScriptRef cls,std::optional<ScriptRef> state,ScriptRef entry,std::span<const StartupArg> args){
  result_={};steps_=0;cls_=cls;state_=state;
  try{
   require(bindings_.is_kind(cls,"Class"),"unqualified runtime class");
   declaredFields_.clear();
   if(declaredFixture_)for(auto& f:inherited_baseline(bindings_,cls,true).fields)if(f.value)declaredFields_.emplace(f.declaration,*f.value);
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
