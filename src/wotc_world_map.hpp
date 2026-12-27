#pragma once
// Original bounded serialization witness for the installed cooked map
// prefix. A reference graph is NOT live UObject allocation or GWorld.
#include "wotc_metadata.hpp"
#include <set>
#include <functional>
namespace xcom_native {
struct WorldMapRoots {int32_t world=0,level=0,worldInfo=0;std::vector<int32_t> actorRefs;size_t nulls=0;int32_t visGroup=0,postProcess=0;uint32_t physicsBytes=0;};
inline bool exact_world_name(const PackageMetadata&m,NameRef n,std::string_view name,int32_t number=0){
 return n.instance==number&&m.atoms.at(n.atom)==std::string(1,char(1))+std::string(name);
}
inline bool exact_world_class(const PackageMetadata&m,int32_t r,std::string_view name){
 auto cl=m.object(r).cls;if(cl>=0)return false;
 auto& c=m.object(cl);
 if(!exact_world_name(m,c.name,name)||!exact_world_name(m,c.classPackage,"Core")||!exact_world_name(m,c.className,"Class")||c.outer>=0)return false;
 auto& root=m.object(c.outer);
 return root.outer==0&&exact_world_name(m,root.name,"Engine")&&exact_world_name(m,root.classPackage,"Core")&&exact_world_name(m,root.className,"Package");
}
inline WorldMapRoots world_map_roots(const PackageMetadata&m,const std::function<std::vector<uint8_t>(int32_t)>& payload){
 WorldMapRoots result;
 auto unique=[&](int32_t outer,std::string_view name,int32_t number,std::string_view cls){
  int32_t hit=0;
  for(size_t i=0;i<m.exports.size();++i){auto& x=m.exports[i];int32_t r=int32_t(i+1);
   if(x.outer==outer&&exact_world_name(m,x.name,name,number)){
    require(exact_world_class(m,r,cls)&&!hit,"ambiguous or incorrect canonical world object");
    hit=r;
   }
  }
  require(hit,"missing canonical world object");return hit;
 };
 result.world=unique(0,"TheWorld",0,"World");
 result.level=unique(result.world,"PersistentLevel",0,"Level");
 result.worldInfo=unique(result.level,"WorldInfo",1,"WorldInfo");
 auto prefix=[&](int32_t r,const std::vector<uint8_t>& b){
  require(b.size()==m.object(r).size&&b.size()>=16&&b.size()<=1024*1024,"world export payload extent");
  Cursor c{b};(void)c.i32();auto name=c.i32(),number=c.i32();
  require(name>=0&&size_t(name)<m.nameTable.size()&&exact_world_name(m,{m.nameTable[name],number},"None"),"unexpected tagged properties before native world prefix");
  return c;
 };
 auto wb=payload(result.world);auto wc=prefix(result.world,wb);
 require(wc.i32()==result.level,"actual world persistent level reference");
 // Beyond this native reference, UWorld::Serialize has more state. Do
 // not infer it from unqualified bytes or manufacture a world struct.
 auto lb=payload(result.level);auto lc=prefix(result.level,lb);
 require(lc.i32()==result.level,"actual level self reference");
 auto count=lc.i32();require(count>1&&count<=65536&&size_t(count)<=((lb.size()-lc.p)/4),"level actor roster extent");
 std::set<int32_t> seen;
 for(int32_t i=0;i<count;++i){
  auto r=lc.i32();result.actorRefs.push_back(r);
  if(!r){++result.nulls;continue;}
  require(r>0&&m.object(r).outer==result.level&&m.object(r).cls!=0&&seen.insert(r).second,"actor roster reference/owner/duplicate");
 }
 require(result.actorRefs[0]==result.worldInfo&&result.actorRefs[1]==0,"actual WorldInfo first actor / null slot");
 // Exact witnessed WorldInfo tag layout after a still-opaque 26-byte
 // state-frame prefix. Do not pretend to execute its state or PhysX struct.
 auto ib=payload(result.worldInfo);require(ib.size()==m.object(result.worldInfo).size&&ib.size()==342,"WorldInfo payload extent");
 Cursor ic{ib,26};
 auto name=[&](std::string_view wanted){auto n=ic.i32(),number=ic.i32();require(n>=0&&size_t(n)<m.nameTable.size()&&exact_world_name(m,{m.nameTable[n],number},wanted),"WorldInfo tag identity");};
 auto tag=[&](std::string_view field,std::string_view kind,uint32_t bytes){name(field);name(kind);require(ic.u32()==bytes&&ic.u32()==0,"WorldInfo tag extent");};
 tag("bPathsRebuilt","BoolProperty",0);ic.need(1);require(ic.b[ic.p++]==1,"WorldInfo paths flag");
 tag("VisGroupData","ObjectProperty",4);result.visGroup=ic.i32();
 require(result.visGroup>0&&m.object(result.visGroup).outer==result.worldInfo&&exact_world_class(m,result.visGroup,"XComVisGroupData"),"WorldInfo visibility reference");
 tag("WorldPostProcessChain","ObjectProperty",4);result.postProcess=ic.i32();
 require(result.postProcess>0&&exact_world_class(m,result.postProcess,"PostProcessChain"),"WorldInfo post-process reference");
 tag("PhysicsProperties","StructProperty",138);name("PhysXSceneProperties");result.physicsBytes=138;ic.skip(138);
 tag("bDirtyComponents","BoolProperty",0);ic.need(1);require(ic.b[ic.p++]==0,"WorldInfo dirty flag");
 tag("Tag","NameProperty",8);name("WorldInfo");name("None");require(ic.p==ib.size(),"WorldInfo tagged property endpoint");
 return result;
}
}
