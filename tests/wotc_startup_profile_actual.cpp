#include "../src/wotc_logical_reader.hpp"
#include "../src/wotc_startup_baseline.hpp"
#include "../src/wotc_option_program.hpp"
#include "../src/wotc_option_vm.hpp"
#include "../src/wotc_startup_vm.hpp"
#include <iostream>
using namespace xcom_native;
StartupIniEvidence ini(const char* path,const char* label){
 OpenedPackage f(path);require(f.revision().size<=4*1024*1024,"config read cap");
 std::vector<uint8_t> b(size_t(f.revision().size));require(f.read(0,b),"config read");
 return startup_ini_evidence(label,std::string_view(reinterpret_cast<const char*>(b.data()),b.size()));
}
int main(int argc,char** argv){
 if(argc!=7&&argc!=8)return 1;
 bool witnessed=argc==8&&std::string_view(argv[7])=="witnessed";
 try{
 std::vector<std::unique_ptr<LogicalReader>> readers;std::vector<ScriptPackage> sources;
 const char* aliases[]={"Core","Engine","XComGame"};
 for(size_t i=0;i<3;++i){
  auto reader=std::make_unique<LogicalReader>(argv[i+1],[i](uint32_t flags,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
   std::cout<<"D "<<i<<' '<<flags<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
   std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();
   std::string status;std::getline(std::cin,status);if(status!="OK")throw std::runtime_error("reference refusal");
   std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
  },4u*1024*1024,PackageLayout::outerWrapper);
  auto h=reader->metadata_header();auto m=read_wotc_header(h,reader->map().logicalEnd);auto ptr=reader.get();
  std::vector<std::pair<uint32_t,uint32_t>> extents;for(auto&o:m.exports)extents.push_back({o.offset,o.size});
  sources.push_back({aliases[i],std::move(m),[ptr,extents=std::move(extents)](int32_t r){auto [offset,size]=extents.at(size_t(r-1));return ptr->read(offset,size);}});
  readers.push_back(std::move(reader));
 }
 ScriptBindings bindings(std::move(sources));
 auto base=ini(argv[4],"BaseGame"),installed=ini(argv[5],"DefaultGame"),generated=ini(argv[6],"Generated");
 for(auto name:{"XComStartupGameInfo","XComMainMenuGame"}){
  auto cls=bindings.root_class(2,name);require(cls.has_value(),"actual class");
  auto baseline=inherited_baseline(bindings,*cls);
  std::cout<<"B "<<name<<' '<<baseline.cdoCount<<' '<<baseline.tagCount<<' '<<baseline.opaqueCount<<'\n';
  for(auto r:baseline.lineage)std::cout<<"L "<<bindings.qualified(r)<<'\n';
  for(auto& f:baseline.fields){
   std::cout<<"F "<<bindings.qualified(f.declaration)<<' '<<f.kind<<' '<<f.flags<<' ';
   if(!f.value)std::cout<<"unknown";
   else if(std::holds_alternative<int32_t>(*f.value))std::cout<<std::get<int32_t>(*f.value);
   else std::cout<<std::get<bool>(*f.value);
   std::cout<<' '<<(f.layer?bindings.qualified(*f.layer):"None")<<' '<<f.tagOffset<<'\n';
  }
  require(confirm_baseline_config(baseline,base,installed,generated),"config baseline witness");
  std::cout<<"C matching declared CDO/config witnesses only\n";
 }
 auto native=actual_option_native_declarations(bindings);
 for(auto [index,r]:native)std::cout<<"N "<<index<<' '<<bindings.qualified(r)<<'\n';
 auto engine=bindings.root_class(1,"GameInfo");require(engine.has_value(),"GameInfo class");
 std::set<ScriptRef,ScriptRefLess> accepted;std::optional<ScriptRef> entry;
 for(auto name:{"GetIntOption","ParseOption","GrabOption","GetKeyValue"}){
  auto fn=bindings.method(*engine,std::nullopt,ExactName::ansi(name));require(fn.has_value(),"option method");accepted.insert(*fn);if(std::string(name)=="GetIntOption")entry=fn;
  auto bytes=bindings.payload(*fn);auto&m=bindings.package(fn->source).meta;
  auto program=OptionDecoder(m,fn->object,bytes).decode();
  std::cout<<"M "<<bindings.qualified(*fn)<<' '<<program.storedBytes<<' '<<program.memoryBytes<<' '<<program.branches<<' '<<program.tokens<<' '<<program.statements.size()<<'\n';
  auto print=[&](auto&& self,const OptionNode& n)->void{
   for(auto& child:n.children)self(self,child);
   if(n.op==OptionOp::jump||n.op==OptionOp::jumpIfNot)std::cout<<"J "<<n.target<<'\n';
   if(n.op==OptionOp::nativeCall||n.op==OptionOp::virtualCall||n.op==OptionOp::globalCall||n.op==OptionOp::finalCall){
    std::string target;std::optional<ScriptRef> r;
    if(n.op==OptionOp::nativeCall){r=native.at(n.native);target="native "+std::to_string(n.native)+":"+bindings.qualified(*r);}
    else if(n.op==OptionOp::finalCall){r=bindings.resolve(fn->source,n.object);require(r.has_value(),"option final call");target=bindings.qualified(*r);}
    else{target=ascii_name(m,n.name);r=bindings.method(*engine,std::nullopt,{m.atoms[n.name.atom],n.name.instance});}
    require(r.has_value(),"option call binding");
    size_t formals=0,empty=0;
    for(auto f:option_formals(bindings,*r))if((f.flags&0x80)&&!(f.flags&0x400))++formals;
    require(formals==n.children.size(),"actual call argument extent");
    for(auto& arg:n.children)empty+=arg.op==OptionOp::emptyArg;
    std::cout<<"A "<<target<<' '<<formals<<' '<<empty<<'\n';
   }
  };
  for(auto& n:program.statements)print(print,n);
 }
 require(entry.has_value(),"option entry");OptionVm vm(bindings,std::move(accepted),native,witnessed);
 for(auto fixture:{"","?MaxPlayers=24"}){
  auto options=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(std::string(fixture))});
  auto key=std::make_shared<OptionCell>(OptionCell{OptionType::string,OptionValue(std::string("MaxPlayers"))});
  auto current=std::make_shared<OptionCell>(OptionCell{OptionType::integer,OptionValue(int32_t(16))});
  OptionArgument args[]={{options,false},{key,false},{current,false}};auto res=vm.run(*engine,*entry,args);
  std::cout<<"V "<<(fixture[0]?"nonempty":"empty")<<' '<<res.complete<<' '<<res.blocker;
  if(res.value&&std::holds_alternative<int32_t>(*res.value))std::cout<<" value "<<std::get<int32_t>(*res.value);std::cout<<'\n';
  for(auto& line:res.trace)std::cout<<"T "<<line<<'\n';
  require((witnessed||(!res.complete&&!res.value))&&std::get<std::string>(*options->value)==fixture&&std::get<int32_t>(*current->value)==16,"option VM unqualified result or mutation");
 }
 if(witnessed)for(auto name:{"XComStartupGameInfo","XComMainMenuGame"}){
  auto cls=bindings.root_class(2,name);require(cls.has_value(),"fixture class");
  auto init=bindings.child(*cls,ExactName::ansi("InitGame"),"Function");require(init.has_value(),"fixture function");
  auto extra=inherited_baseline(bindings,*cls,true);
  require(selected_ini(base,"Engine.GameInfo","MaxSpectators")=="2"&&selected_ini(generated,"Engine.GameInfo","MaxSpectators")=="2","spectator config agreement");
  for(auto* conf:{&base,&installed,&generated})for(auto& [k,v]:conf->selected){
   if(k.second=="MaxSpectators")require(k.first=="Engine.GameInfo"&&v=="2","spectator config override");
   require(k.second!="MaxSpectatorsAllowed","spectator limit override");
  }
  require(selected_ini(base,"Engine.GameInfo","GameDifficulty")=="+1.0"&&selected_ini(generated,"Engine.GameInfo","GameDifficulty")=="+1.0","difficulty config agreement");
  for(auto* conf:{&base,&installed,&generated})for(auto& [k,v]:conf->selected)if(k.second=="GameDifficulty")require(k.first=="Engine.GameInfo"&&v=="+1.0","difficulty config override");
  for(auto& f:extra.fields)if(f.name=="TimeLimit")require(f.flags==0x4000&&!f.value&&!f.layer,"TimeLimit must remain unknown");
  for(auto* conf:{&base,&installed,&generated})for(auto& [k,v]:conf->selected)require(k.second!="TimeLimit","TimeLimit config now present");
  for(auto& f:extra.fields)if(f.name=="GameDifficulty"){
   require(f.value&&std::get<float>(*f.value)==1.0f&&f.tagOffset==104,"difficulty CDO disagreement");
   std::cout<<"Q "<<name<<' '<<bindings.qualified(f.declaration)<<' '<<f.flags<<' '<<std::get<float>(*f.value)<<' '<<f.tagOffset<<'\n';
  }
  for(auto& f:extra.fields)if(f.name=="MaxSpectators"||f.name=="MaxSpectatorsAllowed"){
   require(f.value&&std::get<int32_t>(*f.value)==(f.name=="MaxSpectators"?2:32),"spectator CDO disagreement");
   std::cout<<"Q "<<name<<' '<<bindings.qualified(f.declaration)<<' '<<f.flags<<' '<<std::get<int32_t>(*f.value)<<' '<<f.tagOffset<<'\n';
  }
  for(auto fixture:{"","?MaxPlayers=24?Difficulty=3?TimeLimit=15"}){
   auto options=std::make_shared<std::string>(fixture),error=std::make_shared<std::string>("unchanged");
   StartupArg args[]={{options,false},{error,true}};
   auto res=StartupVm(bindings,true,true).run(*cls,std::nullopt,*init,args);
   std::cout<<"I "<<name<<' '<<(fixture[0]?"nonempty":"empty")<<' '<<res.complete<<' '<<res.blocker<<'\n';
   for(auto& line:res.trace)std::cout<<"U "<<line<<'\n';
   require(!res.complete&&*error=="unchanged","unqualified complete InitGame or out mutation");
  }
 }
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
