#pragma once
#include "wotc_shell_spawn.hpp"
namespace xcom_native {
struct RuntimeHandle{uint32_t slot=0,generation=0;explicit operator bool()const{return slot!=0;}bool operator==(const RuntimeHandle&)const=default;};
struct RuntimeField{ScriptRef layer;std::string kind;std::vector<uint8_t> payload;};
struct RuntimeActorObject{
 RuntimeHandle handle{},outer{},owner{},worldInfo{};ScriptRef cls{},cdo{};ExactName name;int32_t source=0;std::vector<RuntimeHandle> children;
 std::map<std::string,RuntimeField> fields;bool stateFrame=false,initialized=false,prePlayed=false,postPlayed=false,inheritedPrePlayed=false;
 ScriptRef stateNode{};uint16_t latent=0;
 std::optional<ShellEnvironmentCandidate> environment;
};
class ShellActorRuntime{
 const ScriptBindings&b_;const PackageMetadata&m_;WorldMapRoots roots_;
 std::vector<std::unique_ptr<RuntimeActorObject>> slots_{1};std::map<int32_t,RuntimeHandle> source_;
 std::map<ScriptRef,uint32_t,ScriptRefLess> classCounter_;
 std::map<ScriptRef,std::vector<RuntimeHandle>,ScriptRefLess> classBuckets_;
 std::vector<RuntimeHandle> roster_;RuntimeHandle world_,level_,info_,environment_,gri_,worldGRI_,sound_;
 RuntimeActorObject& get(RuntimeHandle r){require(r&&r.slot<slots_.size()&&slots_[r.slot]&&slots_[r.slot]->handle==r,"stale runtime object handle");return *slots_[r.slot];}
 RuntimeHandle insert(RuntimeActorObject a){
  require(slots_.size()<65536,"portable registry cap");a.handle={uint32_t(slots_.size()),1};auto h=a.handle;slots_.push_back(std::make_unique<RuntimeActorObject>(std::move(a)));return h;
 }
 ExactName exact(NameRef n)const{return {m_.atoms.at(n.atom),n.instance};}
 RuntimeHandle sourceRecord(int32_t r,RuntimeHandle outer){
  require(r>0&&!source_.contains(r),"source runtime object duplicate");auto&o=m_.object(r);RuntimeActorObject a;a.name=exact(o.name);a.source=r;a.outer=outer;if(r==roots_.world||r==roots_.level){require(exact_world_class(m_,r,r==roots_.world?"World":"Level"),"actual native map root class");}
  else{a.cls=world_class_link(m_,o.cls,b_);auto&m=b_.package(a.cls.source).meta;a.cdo={a.cls.source,class_default_ref(m,a.cls.object,b_.payload(a.cls))};}
  auto h=insert(std::move(a));source_.emplace(r,h);return h;
 }
 void copyDefaults(RuntimeActorObject&a){
  auto line=world_ancestry(b_,a.cls);for(auto i=line.rbegin();i!=line.rend();++i){
   auto cl=*i;auto&m=b_.package(cl.source).meta;auto cd=class_default_ref(m,cl.object,b_.payload(cl));auto raw=b_.payload({cl.source,cd});
   for(auto t:read_cdo_envelopes(m,cd,raw)){
    require(!t.name.instance&&!t.arrayIndex,"unsupported actor CDO array index");auto name=ascii_name(m,t.name),kind=ascii_name(m,t.type);
    size_t n=kind=="BoolProperty"?1:t.valueSize;require(t.valueOffset+n<=raw.size(),"runtime CDO bounds");
    a.fields[name]={{cl.source,cd},kind,std::vector<uint8_t>(raw.begin()+t.valueOffset,raw.begin()+t.valueOffset+n)};
   }
  }
 }
 bool boolean(const RuntimeActorObject&a,const char*n)const{
  auto f=a.fields.find(n);if(f==a.fields.end())return false;require(f->second.kind=="BoolProperty"&&f->second.payload.size()==1&&f->second.payload[0]<=1,"actual runtime bool");return bool(f->second.payload[0]);
 }
 void emptyCallback(ScriptRef cls,const char*n){
  auto fn=b_.method(cls,std::nullopt,ExactName::ansi(n));require(fn.has_value(),"actual callback");auto raw=b_.payload(*fn);auto&m=b_.package(fn->source).meta;auto f=read_frontend_field(m,fn->object,raw);
  auto z=std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData);require(z.size()==3&&z[0]==4&&z[1]==0x0b&&z[2]==0x53&&!f.nativeToken,"not an empty original callback");
 }
 ExactName unique(ScriptRef cls){
  auto&m=b_.package(cls.source).meta;auto name=m.object(cls.object).name;require(!name.instance,"nonzero class number");auto text=m.atoms[name.atom];
  auto&counter=classCounter_[cls];
  for(size_t tries=0;tries<65536;++tries){
   require(counter<INT32_MAX,"runtime unique name cap");ExactName key{text,int32_t(++counter)};
   bool hit=false;for(auto&o:m_.exports)if(o.outer==roots_.level&&exact(o.name)==key){hit=true;break;}
   if(!hit)for(size_t i=1;i<slots_.size();++i)if(slots_[i]&&slots_[i]->outer==level_&&slots_[i]->name==key){hit=true;break;}
   if(!hit)return key;
  }throw std::runtime_error("runtime name collision limit");
 }
 void initExecution(RuntimeActorObject&a){require(!a.stateFrame,"state frame already initialized");a.stateFrame=true;a.stateNode=a.cls;a.latent=0;}
 void runRelevance(RuntimeActorObject&a,const ShellLocalClasses&classes,const MutatorOptionGate&mutator,bool inheritedOnly=false){
  // Only the declared no-mutator local startup context qualifies. The
  // actual inherited Actor.PreBeginPlay relevant branch and actual
  // GameInfo.CheckRelevance true return are checked in full.
  require(mutator.empty&&!boolean(a,"bGameRelevant")&&!boolean(a,"bStatic"),"unqualified relevance runtime context");
  auto fn=b_.method(classes.shell,std::nullopt,ExactName::ansi("CheckRelevance"));require(fn&&b_.qualified(*fn)=="Engine.GameInfo.CheckRelevance","actual relevance override");
  auto raw=b_.payload(*fn);auto&m=b_.package(fn->source).meta;auto f=read_frontend_field(m,fn->object,raw);Cursor c{std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData)};
  require(shell_byte(c)==7&&shell_word(c)==17&&shell_byte(c)==114&&shell_byte(c)==1,"actual relevance guard");auto r=b_.resolve(fn->source,c.i32());require(r&&b_.qualified(*r)=="Engine.GameInfo.BaseMutator"&&shell_byte(c)==0x2a&&shell_byte(c)==0x16&&shell_byte(c)==4&&shell_byte(c)==0x27,"actual empty mutator true return");
  auto target=inheritedOnly?b_.root_class(1,"Actor"):std::optional<ScriptRef>(a.cls);require(target.has_value(),"actual actor pre target");
  auto pre=b_.method(*target,std::nullopt,ExactName::ansi("PreBeginPlay"));require(pre&&b_.qualified(*pre)=="Engine.Actor.PreBeginPlay","actual inherited PreBeginPlay");
  raw=b_.payload(*pre);f=read_frontend_field(b_.package(pre->source).meta,pre->object,raw);
  auto z=std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData);
  require(z.size()==127&&f.scriptMemory==167,"actual PreBeginPlay extent");
  Cursor api{z};auto ex=[&](uint8_t n){require(shell_byte(api)==n,"actual relevance expression");};
  auto ref=[&](const char*n){auto q=b_.resolve(pre->source,api.i32());require(q&&b_.qualified(*q)==n,"actual relevance field");};
  auto named=[&](const char*n){auto&m=b_.package(pre->source).meta;auto i=api.i32(),num=api.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&!num&&ascii_name(m,{m.nameTable[i],num})==n,"actual callback name");};
  ex(7);require(shell_word(api)==164,"actual PreBeginPlay false jump");ex(130);ex(130);ex(130);ex(129);ex(0x2d);ex(1);ref("Engine.Actor.bGameRelevant");ex(0x16);
  ex(0x18);require(shell_word(api)==13,"actual lazy bool span");ex(129);ex(0x2d);ex(1);ref("Engine.Actor.bStatic");ex(0x16);ex(0x16);
  ex(0x18);require(shell_word(api)==39,"actual network branch span");ex(155);ex(0x38);ex(0x3a);ex(0x19);ex(1);ref("Engine.Actor.WorldInfo");require(shell_word(api)==9,"actual network context span");ref("Engine.WorldInfo.NetMode");ex(0);ex(1);ref("Engine.WorldInfo.NetMode");ex(0x38);ex(0x3a);ex(0x24);ex(3);ex(0x16);ex(0x16);
  ex(0x18);require(shell_word(api)==56,"actual relevance callback span");ex(129);ex(0x19);ex(0x19);ex(1);ref("Engine.Actor.WorldInfo");require(shell_word(api)==9,"actual Game context");ref("Engine.WorldInfo.Game");ex(0);ex(1);ref("Engine.WorldInfo.Game");require(shell_word(api)==11,"actual relevance context span");ref("Engine.GameInfo.CheckRelevance.ReturnValue");ex(0);ex(0x1b);named("CheckRelevance");ex(0x17);ex(0x16);ex(0x16);ex(0x16);
  // Declared standalone, no mutator: true relevance makes the enclosing
  // condition false. Original memory PC164 is final void return.
  require(z[124]==4&&z[125]==0x0b&&z[126]==0x53,"actual relevance return endpoint");
  if(inheritedOnly)a.inheritedPrePlayed=true;else a.prePlayed=true;
 }
 void initialState(RuntimeActorObject&a){
  auto fn=b_.method(a.cls,std::nullopt,ExactName::ansi("SetInitialState"));require(fn&&b_.qualified(*fn)=="Engine.Actor.SetInitialState","actual initial state callback");
  auto raw=b_.payload(*fn);auto&m=b_.package(fn->source).meta;auto f=read_frontend_field(m,fn->object,raw);Cursor c{std::span<const uint8_t>(raw).subspan(f.scriptOffset,f.scriptData)};
  require(shell_byte(c)==0x14&&shell_byte(c)==0x2d&&shell_byte(c)==1,"actual initial state assignment");auto v=b_.resolve(fn->source,c.i32());require(v&&b_.qualified(*v)=="Engine.Actor.bScriptInitialized"&&shell_byte(c)==0x27,"actual initialized field");
  require(!a.fields.contains("InitialState"),"explicit initial state unqualified");
  auto ex=[&](uint8_t n){require(shell_byte(c)==n,"actual initial state branch opcode");};auto ref=[&](const char*n){auto q=b_.resolve(fn->source,c.i32());require(q&&b_.qualified(*q)==n,"actual state field");};auto named=[&](const char*n){auto i=c.i32(),num=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&!num&&ascii_name(m,{m.nameTable[i],num})==n,"actual initial state name");};
  ex(7);require(shell_word(c)==52,"actual initial state jump");ex(255);ex(1);ref("Engine.Actor.InitialState");ex(0x21);named("None");ex(0x16);
  ex(113);ex(1);ref("Engine.Actor.InitialState");for(int i=0;i<3;++i)ex(0x4a);ex(0x16);ex(6);require(shell_word(c)==66,"actual GotoState return target");
  ex(113);ex(0x21);named("Auto");for(int i=0;i<3;++i)ex(0x4a);ex(0x16);ex(4);ex(0x0b);ex(0x53);require(c.p==c.b.size(),"actual initial state full script");
  for(auto cl:world_ancestry(b_,a.cls)){
   auto&m=b_.package(cl.source).meta;for(const auto& child:m.exports)if(child.outer==cl.object)require(object_name(m,child.cls)!="State","actual Auto state needs activation");
  }
  // GotoState(Auto) in the actual state-less class returns to class node.
  a.stateNode=a.cls;a.latent=0;a.initialized=true;
 }
public:
 struct GRIPrefix {RuntimeHandle handle{};ScriptRef post{},basePost{},firstIterator{},blockedClass{};size_t storedPC=0,matchingPRI=0,matchingTeams=0,soundBanks=0;RuntimeHandle sound{};ScriptRef soundPre{};bool assignedWorld=false,baseComplete=false,completed=false;};
 // A suspended, original source lifecycle prefix in the portable registry.
 // This is not a successful Spawn return: callbacks after this point must
 // finish before exposing GameInfo.GameReplicationInfo or invoking ReceivedGameClass.
 GRIPrefix beginGRI(const ShellGRIPlan&p,const MutatorOptionGate&mutator){
  require(!gri_&&!worldGRI_&&!sound_&&slots_.size()<65534&&p.world==roots_.world&&p.level==roots_.level&&p.worldInfo==roots_.worldInfo&&mutator.empty&&p.gri.passes,"actual GRI source world and declared standalone/no-mutator prefix");
  RuntimeActorObject a;a.outer=level_;a.worldInfo=info_;a.cls=p.gri.cls;a.cdo=p.gri.cdo;a.name=unique(a.cls);copyDefaults(a);
  auto components=a.fields.find("Components");require(components!=a.fields.end()&&components->second.kind=="ArrayProperty"&&components->second.payload==std::vector<uint8_t>(4)&&!a.fields.contains("CollisionComponent"),"actual GRI inherited empty components");
  auto col=a.fields.find("CollisionType");require(col!=a.fields.end()&&col->second.kind=="ByteProperty","GRI collision enum");
  Cursor cc{col->second.payload};auto& cm=b_.package(col->second.layer.source).meta;auto ci=cc.i32(),cn=cc.i32();require(ci>=0&&size_t(ci)<cm.nameTable.size()&&!cn&&ascii_name(cm,{cm.nameTable[ci],cn})=="COLLIDE_CustomDefault","actual GRI custom collision");
  require(!boolean(a,"bCollideActors")&&!boolean(a,"bCollideWorld")&&!boolean(a,"bCollideWhenPlacing")&&!boolean(a,"bStatic")&&!boolean(a,"bNoDelete")&&!boolean(a,"bDeleteMe"),"actual GRI collision flags");
  auto shellPost=b_.method(a.cls,std::nullopt,ExactName::ansi("PostBeginPlay"));require(shellPost&&b_.qualified(*shellPost)=="XComGame.XComShellGRI.PostBeginPlay","actual shell GRI PostBeginPlay");
  auto script=[&](ScriptRef q){auto raw=b_.payload(q);auto f=read_frontend_field(b_.package(q.source).meta,q.object,raw);return std::vector<uint8_t>(raw.begin()+f.scriptOffset,raw.begin()+f.scriptOffset+f.scriptData);};
  auto next=[&](ScriptRef from,const char*n){auto bytes=script(from);Cursor c{bytes};require(shell_byte(c)==0x1c,"actual inherited post callback");auto r=b_.resolve(from.source,c.i32());require(r&&b_.qualified(*r)==n&&shell_byte(c)==0x16,"exact inherited GRI post call");return *r;};
  auto parent=next(*shellPost,"XComGame.XComGameReplicationInfo.PostBeginPlay");auto base=next(parent,"Engine.GameReplicationInfo.PostBeginPlay");
  auto bytes=script(base);Cursor c{bytes};auto ex=[&](uint8_t v){require(shell_byte(c)==v,"actual GRI post prefix opcode");};
  auto ref=[&](const char*n){auto r=b_.resolve(base.source,c.i32());require(r&&b_.qualified(*r)==n,"actual GRI post prefix field");return *r;};
  ex(7);require(shell_word(c)==53,"actual client branch endpoint");ex(154);ex(0x38);ex(0x3a);ex(0x19);ex(1);ref("Engine.Actor.WorldInfo");require(shell_word(c)==9,"actual net context span");ref("Engine.WorldInfo.NetMode");ex(0);ex(1);ref("Engine.WorldInfo.NetMode");ex(0x38);ex(0x3a);ex(0x24);ex(3);ex(0x16);
  // NetMode=NM_Standalone (declared 0): client-only initialization skipped.
  ex(0x0f);ex(1);ref("Engine.GameReplicationInfo.ServerName");ex(0x1f);ex(0);ex(0x61);ex(0x18);ex(0x19);ex(1);ref("Engine.Actor.WorldInfo");require(shell_word(c)==9,"actual TimeDilation context");ref("Engine.WorldInfo.TimeDilation");ex(0);ex(1);ref("Engine.WorldInfo.TimeDilation");ex(0x27);ex(0x4a);ex(0x4a);ex(0x16);
  ex(0x0f);ex(0x19);ex(1);ref("Engine.Actor.WorldInfo");require(shell_word(c)==9,"actual WorldInfo GRI context");ref("Engine.WorldInfo.GRI");ex(0);ex(1);ref("Engine.WorldInfo.GRI");ex(0x17);
  ex(0x2f);ex(0x61);ex(0x39);ex(0x20);auto pri=ref("Engine.PlayerReplicationInfo");
  auto actor=b_.root_class(1,"Actor");require(actor.has_value(),"actual Actor class");auto iterator=b_.method(*actor,std::nullopt,ExactName::ansi("DynamicActors"));require(iterator.has_value(),"actual DynamicActors");
  auto declaration=read_frontend_field(b_.package(iterator->source).meta,iterator->object,b_.payload(*iterator));require(declaration.nativeToken==313&&(declaration.funcFlags&0x400),"actual DynamicActors native declaration");
  // The original native iterator enumerates GWorld's levels, starting at
  // each level's dynamic-actor boundary, excluding null/deleted slots and
  // checking the requested class ancestry. In this explicitly single
  // source-level scope, an empty *superset* of matching actors proves the
  // empty iterator independently of unqualified visibility/filter flags.
  auto count=[&](ScriptRef target){size_t n=0;for(auto h:roster_)if(h){auto chain=world_ancestry(b_,get(h).cls);if(std::find(chain.begin(),chain.end(),target)!=chain.end())++n;}return n;};
  auto matches=count(pri);require(!matches,"nonempty native PRI iterator unqualified");
  auto named=[&](const char*n){auto&m=b_.package(base.source).meta;auto i=c.i32(),v=c.i32();require(i>=0&&size_t(i)<m.nameTable.size()&&!v&&ascii_name(m,{m.nameTable[i],v})==n,"actual GRI iterator call name");};
  ex(0);ref("Engine.GameReplicationInfo.PostBeginPlay.PRI");ex(0x4a);ex(0x16);require(shell_word(c)==166,"actual PRI iterator skip");ex(0x1b);named("AddPRI");ex(0);ref("Engine.GameReplicationInfo.PostBeginPlay.PRI");ex(0x16);ex(0x31);ex(0x30);
  ex(0x2f);ex(0x61);ex(0x39);ex(0x20);auto team=ref("Engine.TeamInfo");auto teams=count(team);require(!teams,"nonempty native TeamInfo iterator unqualified");
  ex(0);ref("Engine.GameReplicationInfo.PostBeginPlay.TI");ex(0x4a);ex(0x16);require(shell_word(c)==278,"actual TeamInfo iterator skip");
  ex(7);require(shell_word(c)==277,"actual TeamInfo condition");ex(153);ex(0x19);ex(0);ref("Engine.GameReplicationInfo.PostBeginPlay.TI");require(shell_word(c)==9,"actual TeamIndex context");ref("Engine.TeamInfo.TeamIndex");ex(0);ex(1);ref("Engine.TeamInfo.TeamIndex");ex(0x25);ex(0x16);ex(0x1b);named("SetTeam");ex(0x19);ex(0);ref("Engine.GameReplicationInfo.PostBeginPlay.TI");require(shell_word(c)==9,"actual SetTeam context");ref("Engine.TeamInfo.TeamIndex");ex(0);ex(1);ref("Engine.TeamInfo.TeamIndex");ex(0);ref("Engine.GameReplicationInfo.PostBeginPlay.TI");ex(0x16);ex(0x31);ex(0x30);ex(4);ex(0x0b);ex(0x53);require(c.p==c.b.size(),"actual complete Engine GRI PostBeginPlay");
  // Parent's next actual operation spawns the source-selected sound manager
  // with self as owner. Resolve the inherited CDO field, not a guessed class.
  auto data=script(parent);Cursor q{data,6};
  auto op=[&](uint8_t n){require(shell_byte(q)==n,"actual GRI sound spawn opcode");};
  auto rr=[&](const char*n){auto r=b_.resolve(parent.source,q.i32());require(r&&b_.qualified(*r)==n,"actual GRI sound field");};
  op(0x0f);op(1);rr("XComGame.XComGameReplicationInfo.SoundManager");op(0x1c);rr("Engine.Actor.Spawn");op(1);rr("XComGame.XComGameReplicationInfo.SoundManagerClassToSpawn");op(0x17);for(int i=0;i<6;++i)op(0x4a);op(0x16);
  auto sf=a.fields.find("SoundManagerClassToSpawn");require(sf!=a.fields.end()&&sf->second.kind=="ObjectProperty"&&sf->second.payload.size()==4,"actual default sound manager class");
  Cursor sc{sf->second.payload};auto soundClass=b_.resolve(sf->second.layer.source,sc.i32());require(soundClass&&b_.qualified(*soundClass)=="XComGame.XComTacticalSoundManager","actual inherited tactical sound manager");
  auto sg=original_spawn_class_gate(b_,*soundClass);require(sg.passes,"actual tactical sound actor class gate");
  RuntimeActorObject sound;sound.outer=level_;sound.worldInfo=info_;sound.cls=sg.cls;sound.cdo=sg.cdo;sound.name=unique(sound.cls);copyDefaults(sound);
  require(!sound.fields.contains("Components")&&!sound.fields.contains("CollisionComponent")&&!boolean(sound,"bCollideActors")&&!boolean(sound,"bCollideWorld")&&!boolean(sound,"bCollideWhenPlacing")&&!boolean(sound,"bStatic")&&!boolean(sound,"bNoDelete")&&!boolean(sound,"bDeleteMe"),"actual sound actor empty collision path");
  emptyCallback(a.cls,"GainedChild");
  auto spre=b_.method(sound.cls,std::nullopt,ExactName::ansi("PreBeginPlay"));require(spre&&b_.qualified(*spre)=="XComGame.XComTacticalSoundManager.PreBeginPlay","actual tactical sound PreBeginPlay");
  require(next(*spre,"Engine.Actor.PreBeginPlay")==*b_.method(*actor,std::nullopt,ExactName::ansi("PreBeginPlay")),"actual sound inherited PreBeginPlay");
  auto sb=script(*spre);require(sb.size()==487,"actual sound PreBeginPlay extent");Cursor v{sb,6};
  auto sop=[&](uint8_t n){require(shell_byte(v)==n,"actual sound loop opcode");};
  auto sr=[&](const char*n){auto r=b_.resolve(spre->source,v.i32());require(r&&b_.qualified(*r)==n,"actual sound loop field");return *r;};
  sop(0x0f);sop(0);sr("XComGame.XComTacticalSoundManager.PreBeginPlay.Index");sop(0x25);sop(7);require(shell_word(v)==181,"actual sound loop exit");sop(150);sop(0);sr("XComGame.XComTacticalSoundManager.PreBeginPlay.Index");sop(0x36);sop(1);sr("XComGame.XComTacticalSoundManager.WiseSoundBankNames");sop(0x16);
  auto core=b_.root_class(0,"Object");require(core.has_value(),"actual Core.Object");auto less=b_.method(*core,std::nullopt,ExactName::ansi("Less_IntInt"));require(less.has_value(),"actual signed comparison");auto lf=read_frontend_field(b_.package(less->source).meta,less->object,b_.payload(*less));require(lf.nativeToken==150&&(lf.funcFlags&0x400),"actual signed native comparison");
  auto bank=sound.fields.find("WiseSoundBankNames");require(bank!=sound.fields.end()&&bank->second.kind=="ArrayProperty","actual authored bank reference array");Cursor bankData{bank->second.payload};auto bankCount=bankData.u32();require(bankCount>0&&bankCount<256,"actual initial sound loop nonempty");for(uint32_t i=0;i<bankCount;++i){auto n=bankData.i32();require(n>0&&n<=512,"actual sound path byte count");bankData.need(n);require(bankData.b[bankData.p+n-1]==0,"sound path termination");bankData.skip(n);}require(bankData.p==bankData.b.size(),"actual sound bank references exact extent");
  auto pc=v.p; // Index=0 < actual bank count: first content-manager lookup.
  sop(0x19);sop(0x2e);sr("XComGame.XComContentManager");sop(0x19);sop(0x12);sop(0x20);sr("Engine.Engine");require(shell_word(v)==10,"actual Engine context");sr("Engine.Engine.GetEngine.ReturnValue");sop(0);sop(0x1c);sr("Engine.Engine.GetEngine");sop(0x16);
  // Both actors remain pending: no content manager, audio device or bank
  // load is fabricated; no Spawn success, Init or ReceivedGameClass.
  initExecution(a);runRelevance(a,p.classes,mutator);
  initExecution(sound);runRelevance(sound,p.classes,mutator,true); // exact super branch; override remains pending
  auto h=insert(std::move(a));auto&bucket=classBuckets_[p.gri.cls];bucket.push_back(h);roster_.push_back(h);
  gri_=h;worldGRI_=h;
  sound.owner=h;RuntimeHandle sh;
  try{sh=insert(std::move(sound));classBuckets_[sg.cls].push_back(sh);roster_.push_back(sh);get(h).children.push_back(sh);sound_=sh;}
  catch(...){
   if(sh){if(!roster_.empty()&&roster_.back()==sh)roster_.pop_back();auto i=classBuckets_.find(sg.cls);if(i!=classBuckets_.end()&&!i->second.empty()&&i->second.back()==sh)i->second.pop_back();slots_[sh.slot].reset();}
   bucket.pop_back();roster_.pop_back();slots_[h.slot].reset();gri_={};worldGRI_={};throw;
  }
  return {h,*shellPost,base,*iterator,pri,pc,matches,teams,bankCount,sh,*spre,true,true,false};
 }
 void rollbackGRIPrefix(RuntimeHandle h){
  require(gri_==h&&worldGRI_==h&&!get(h).postPlayed&&!get(h).initialized&&sound_&&roster_.back()==sound_,"actual pending GRI rollback");
  auto& snd=get(sound_);require(snd.owner==h&&!snd.prePlayed&&!snd.postPlayed&&get(h).children==std::vector<RuntimeHandle>{sound_},"actual pending sound owner");
  auto& sb=classBuckets_[snd.cls];require(!sb.empty()&&sb.back()==sound_,"pending sound bucket");sb.pop_back();roster_.pop_back();slots_[sound_.slot].reset();sound_={};get(h).children.clear();
  require(roster_.back()==h,"actual pending GRI roster");auto& bucket=classBuckets_[get(h).cls];require(!bucket.empty()&&bucket.back()==h,"pending GRI bucket");bucket.pop_back();roster_.pop_back();slots_[h.slot].reset();gri_={};worldGRI_={};
 }
 RuntimeHandle pendingWorldGRI()const{return worldGRI_;}
 ShellActorRuntime(const ScriptBindings&b,const PackageMetadata&m,const WorldMapRoots&r):b_(b),m_(m),roots_(r){
  world_=sourceRecord(r.world,{});level_=sourceRecord(r.level,world_);
  for(auto x:r.actorRefs)if(x){auto id=sourceRecord(x,level_);get(id).worldInfo={};if(x==r.worldInfo)info_=id;roster_.push_back(id);classBuckets_[get(id).cls].push_back(id);}else roster_.push_back({});
  require(info_&&roster_.front()==info_,"actual world first actor");for(auto h:roster_)if(h)get(h).worldInfo=info_;
 }
 RuntimeHandle allocateEnvironment(const ShellEnvironmentPlan&p,const ShellLocalClasses&classes,const MutatorOptionGate&mutator){
  require(!environment_&&p.world==roots_.world&&p.level==roots_.level&&p.owner==roots_.worldInfo&&mutator.empty,"actual source world and declared empty mutator context");
  auto gate=original_spawn_class_gate(b_,p.managerClass);require(gate.passes,"native SpawnActor class gate");
  RuntimeActorObject a;a.outer=level_;a.worldInfo=info_;a.cls=p.managerClass;a.cdo=p.cdo;a.name=unique(a.cls);copyDefaults(a);
  auto col=a.fields.find("CollisionType");require(col!=a.fields.end()&&col->second.kind=="ByteProperty","actual collision enum");Cursor c{col->second.payload};auto&m=b_.package(col->second.layer.source).meta;auto ni=c.i32(),nu=c.i32();require(ni>=0&&size_t(ni)<m.nameTable.size()&&!nu&&ascii_name(m,{m.nameTable[ni],nu})=="COLLIDE_CustomDefault","actual manager custom default collision");
  require(!boolean(a,"bCollideActors")&&!boolean(a,"bCollideWorld")&&!boolean(a,"bCollideWhenPlacing")&&!boolean(a,"bStatic")&&!boolean(a,"bNoDelete")&&!boolean(a,"bDeleteMe"),"unsupported actual actor collision/delete flags");
  require(!a.fields.contains("Components")&&!a.fields.contains("CollisionComponent"),"unsupported manager components");
  a.environment=construct_shell_environment_candidate(p);
  // Validate exact script paths without changing the registered world,
  // then apply those same operations in original order. Never publish
  // a manager property until the staged lifecycle succeeds.
  auto witness=a;initExecution(witness);runRelevance(witness,classes,mutator);emptyCallback(witness.cls,"PostBeginPlay");initialState(witness);emptyCallback(get(info_).cls,"GainedChild");
  auto h=insert(std::move(a));auto&record=get(h);auto&owner=get(info_);
  roster_.push_back(h);auto&bucket=classBuckets_[p.managerClass];bucket.push_back(h);
  try {
   record.owner=info_;owner.children.push_back(h);emptyCallback(owner.cls,"GainedChild");
   initExecution(record);runRelevance(record,classes,mutator);emptyCallback(record.cls,"PostBeginPlay");initialState(record);record.postPlayed=true;
  }catch(...){if(!owner.children.empty()&&owner.children.back()==h)owner.children.pop_back();bucket.pop_back();roster_.pop_back();slots_[h.slot].reset();throw;}
  environment_=h; // original WorldInfo assignment after Spawn returns.
  return h;
 }
 size_t setEnableCaptures(RuntimeHandle h,bool enable){
  auto&a=get(h);require(environment_==h&&a.owner==info_&&a.worldInfo==info_&&a.outer==level_&&a.prePlayed&&a.postPlayed&&a.initialized&&a.environment.has_value(),"manager not initialized in portable world scope");
  return execute_shell_environment_setter(b_,*a.environment,enable);
 }
 const RuntimeActorObject& actor(RuntimeHandle h){return get(h);}
 size_t actors()const{return roster_.size();}
 size_t bucket(ScriptRef cls){return classBuckets_[cls].size();}
 RuntimeHandle level()const{return level_;}
 RuntimeHandle worldInfo()const{return info_;}
};
}
