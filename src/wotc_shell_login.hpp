#pragma once
#include "wotc_shell_environment.hpp"
namespace xcom_native {
enum class DriverState { absent, driverWithoutServerConnection, driverWithServerConnection };
inline bool original_world_is_server(DriverState net,DriverState demo){
 return net!=DriverState::driverWithServerConnection&&demo!=DriverState::driverWithServerConnection;
}
// Original source-bound callback plan. Not a live player or a completed
// Login: actual native side effects remain gated until a real result.
struct ShellLoginPlan{
 ShellLocalClasses classes;ScriptRef login{},postLogin{},localPlayer{},spawnPlay{},uniqueID{},messageClass{},messageCdo{},error{},admin{},usingArb{},handshake{},baseMutator{},boolAnd{};
 bool initialArb=false,initialHandshake=false;std::string rejectedMessage;
};
inline ShellLoginPlan actual_shell_login_plan(const ScriptBindings&b){
 ShellLoginPlan p;p.classes=actual_shell_local_classes(b);
 auto method=[&](ScriptRef cls,const char*n){auto r=b.method(cls,std::nullopt,ExactName::ansi(n));require(r.has_value(),"qualified actual Login method");return *r;};
 p.login=method(p.classes.shell,"Login");p.postLogin=method(p.classes.shell,"PostLogin");
 require(b.qualified(p.login)=="XComGame.XComGameInfo.Login"&&b.qualified(p.postLogin)=="XComGame.XComShell.PostLogin","actual shell callback identity");
 auto lp=b.root_class(1,"LocalPlayer");require(lp.has_value(),"actual local player class");p.localPlayer=*lp;p.spawnPlay=method(*lp,"SpawnPlayActor");p.uniqueID=method(*lp,"GetUniqueNetId");
 auto engine=b.root_class(1,"GameInfo"),core=b.root_class(0,"Object");require(engine&&core,"actual Login classes");
 auto member=[&](ScriptRef owner,const char*n,const char*k){auto x=b.child(owner,ExactName::ansi(n),k);require(x.has_value(),"actual Login field");return *x;};
 p.admin=member(p.login,"bAdmin","BoolProperty");p.error=member(p.login,"ErrorMessage","StrProperty");
 p.usingArb=member(*engine,"bUsingArbitration","BoolProperty");p.handshake=member(*engine,"bHasArbitratedHandshakeBegun","BoolProperty");
 p.baseMutator=member(*engine,"BaseMutator","ObjectProperty");p.boolAnd=member(*core,"AndAnd_BoolBool","Function");
 auto native=read_frontend_field(b.package(p.boolAnd.source).meta,p.boolAnd.object,b.payload(p.boolAnd));require(native.nativeToken==130,"actual short-circuit bool AND native index");
 auto line=world_ancestry(b,p.classes.shell);
 for(auto i=line.rbegin();i!=line.rend();++i){
  auto cl=*i;auto&m=b.package(cl.source).meta;auto cd=class_default_ref(m,cl.object,b.payload(cl));auto raw=b.payload({cl.source,cd});
  for(auto t:read_cdo_envelopes(m,cd,raw)){
   auto n=ascii_name(m,t.name);
   if(n=="bUsingArbitration"||n=="bHasArbitratedHandshakeBegun"){require(ascii_name(m,t.type)=="BoolProperty"&&!t.arrayIndex,"arbitration CDO");(n=="bUsingArbitration"?p.initialArb:p.initialHandshake)=t.boolean;}
   if(n=="GameMessageClass"){require(ascii_name(m,t.type)=="ObjectProperty"&&t.valueSize==4&&!t.arrayIndex,"message Class tag");Cursor c{raw,t.valueOffset};auto found=b.resolve(cl.source,c.i32());require(found&&b.is_kind(*found,"Class"),"actual message class reference");p.messageClass=*found;}
  }
 }
 require(b.qualified(p.messageClass)=="Engine.GameMessage","actual message class");auto&m=b.package(p.messageClass.source).meta;
 p.messageCdo={p.messageClass.source,class_default_ref(m,p.messageClass.object,b.payload(p.messageClass))};
 auto raw=b.payload(p.messageCdo);
 for(auto t:read_cdo_envelopes(m,p.messageCdo.object,raw))if(ascii_name(m,t.name)=="MaxedOutMessage"){
  require(ascii_name(m,t.type)=="StrProperty"&&!t.arrayIndex,"actual message type");Cursor c{raw,t.valueOffset};auto msg=c.name(1024);require(msg.size()>1&&msg[0]==1,"message encoding");p.rejectedMessage=msg.substr(1);
 }
 require(!p.rejectedMessage.empty(),"actual CDO rejection message");return p;
}
struct ShellLoginFirstResult{bool admin=false,readHandshake=false,rejected=false;size_t storedResume=0;uint32_t memoryResume=0;std::string error;};
// Executes exact first original bytecode branch. ReadHandshake is false
// when short-circuit suppresses the second instance read. Accepted path
// must subsequently run BaseMutator and remaining Login script.
inline ShellLoginFirstResult execute_shell_login_first(const ScriptBindings&b,const ShellLoginPlan&p,bool usingArb,bool handshake){
 auto bytes=b.payload(p.login);auto&m=b.package(p.login.source).meta;auto f=read_frontend_field(m,p.login.object,bytes);require(f.scriptData==1181&&f.scriptMemory==1697,"actual Login extent");
 Cursor c{std::span<const uint8_t>(bytes).subspan(f.scriptOffset,f.scriptData)};uint32_t mem=0;
 auto byte=[&](){++mem;return shell_byte(c);};auto ref=[&](){mem+=8;auto r=b.resolve(p.login.source,c.i32());require(r.has_value(),"Login exact ref");return *r;};auto word=[&](){mem+=2;return shell_word(c);};
 auto boolField=[&](bool instance){require(byte()==0x2d&&byte()==(instance?1:0),"actual Login bool operand");return ref();};
 ShellLoginFirstResult r;require(byte()==0x14&&boolField(false)==p.admin&&byte()==0x28,"actual bAdmin=false");
 require(byte()==7,"actual Login first JumpIfNot");auto jump=word();require(byte()==130&&boolField(true)==p.usingArb&&byte()==0x18,"original Login short-circuit AND");auto skip=word();auto before=mem;
 require(boolField(true)==p.handshake&&byte()==0x16&&mem-before==skip,"actual short circuit span");
 r.readHandshake=usingArb;r.rejected=usingArb&&handshake;
 require(byte()==0x0f&&byte()==0x48&&ref()==p.error&&byte()==0x12&&byte()==1,"actual rejection assignment context");
 auto classField=ref();require(b.qualified(classField)=="Engine.GameInfo.GameMessageClass","actual message field");
 auto len=word();auto field=ref();require(b.qualified(field)=="Engine.GameMessage.MaxedOutMessage"&&byte()==0&&len==9,"actual class-context field/skip");
 require(byte()==2&&ref()==field&&byte()==4&&byte()==0x2a,"actual default property and None return");
 require(mem==jump&&c.p==54,"actual Login branch target");
 if(r.rejected)r.error=p.rejectedMessage;
 else {r.storedResume=c.p;r.memoryResume=mem;require(byte()==7,"actual next condition");(void)word();require(byte()==119&&byte()==1&&ref()==p.baseMutator&&byte()==0x2a&&byte()==0x16,"actual BaseMutator pointer gate");}
 return r;
}
}
