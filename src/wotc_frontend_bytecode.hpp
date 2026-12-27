#pragma once
// Original constrained UE3 startup bytecode envelope decoder. Recognizes only
// observed expression framing and label tables; does not execute instructions,
// resolve native calls, allocate VM frames, or pretend unsupported tokens work.
#include "wotc_frontend_field.hpp"
#include <set>
namespace xcom_native {
struct ScriptEnvelope {
 uint32_t tokens=0,objectRefs=0,nameRefs=0,labels=0,nativeCalls=0;
 uint32_t storedBytes=0,memoryBytes=0;bool beginAtZero=false;
};
inline ScriptEnvelope read_startup_script(const PackageMetadata& m,int32_t ref,std::span<const uint8_t> payload){
 auto& o=m.object(ref);auto kind=object_name(m,o.cls);require(kind=="Function"||kind=="State","script kind");
 auto f=read_frontend_field(m,ref,payload);require(f.scriptData&&f.scriptData<=65536&&f.scriptMemory<=131072,"script scope");
 Cursor c{payload.subspan(f.scriptOffset,f.scriptData)};
 ScriptEnvelope stats;uint32_t mem=0,labelTableStart=0;bool ended=false,table=false;std::set<uint32_t> boundaries,targets;
 auto add=[&](uint32_t n){require(mem<=f.scriptMemory&&n<=f.scriptMemory-mem,"script memory bound");mem+=n;};
 auto byte=[&](){c.need(1);auto v=c.b[c.p++];add(1);return v;};
 auto fname=[&](){auto idx=c.i32(),instance=c.i32();require(idx>=0&&size_t(idx)<m.nameTable.size()&&instance>=0,"script name ref");add(8);return NameRef{m.nameTable[idx],instance};};
 auto object=[&](){auto r=c.i32();if(r)m.object(r);add(8);++stats.objectRefs;return r;};
 auto arguments=[&](auto&& decode,size_t depth){while(true){c.need(1);if(c.b[c.p]==0x16){boundaries.insert(mem);byte();++stats.tokens;break;}decode(decode,depth+1);}};
 auto token=[&](auto&& self,size_t depth)->void{
  require(depth<=16&&stats.tokens<8192&&!ended,"script token cap or end");
  boundaries.insert(mem);uint8_t op=byte();++stats.tokens;
  switch(op){
   case 0x00:case 0x48:{auto r=object();require(r>0&&m.object(r).outer==ref&&object_name(m,m.object(r).cls).ends_with("Property"),"local field owner");break;}
   case 0x1c:{auto r=object();require(r>0&&object_name(m,m.object(r).cls)=="Function","final call target");arguments(self,depth);break;}
   case 0x1b:case 0x37:(void)fname();++stats.nameRefs;arguments(self,depth);break;
   case 0x21:(void)fname();++stats.nameRefs;break;
   case 0x04:require(kind=="Function","return outside function");self(self,depth+1);break;
   case 0x08:case 0x0b:case 0x17:case 0x25:case 0x26:case 0x27:case 0x28:case 0x2a:break;
   case 0x0c:{
    require(kind=="State"&&!depth&&!table,"state label table context");table=true;labelTableStart=mem-1;
    auto p=f.tailOffset+4;require(p+2<=payload.size(),"state label offset");
    auto offset=uint32_t(payload[p])|(uint32_t(payload[p+1])<<8);
    require(mem==offset,"state label offset mismatch");
    for(;;){
     auto name=fname();auto target=c.u32();add(4);
     if(ascii_name(m,name)=="None"){require(!name.instance&&target==65535,"label terminator");break;}
     if(!name.instance&&ascii_name(m,name)=="Begin"&&target==0)stats.beginAtZero=true;
     require(stats.labels<1024&&target<f.scriptMemory,"state label target");++stats.labels;targets.insert(target);
    }
    break;}
   case 0x53:require(!depth&&c.p==c.b.size(),"script end");ended=true;break;
   default:
    throw std::invalid_argument("unsupported startup opcode");
  }
 };
 while(c.p<c.b.size())token(token,0);
 require(ended&&mem==f.scriptMemory&&c.p==f.scriptData,"script exact extent");
 for(auto target:targets)require(target<labelTableStart&&boundaries.contains(target),"label target boundary");
 if(kind=="State")require(table,"unqualified state labels");
 stats.storedBytes=uint32_t(c.p);stats.memoryBytes=mem;return stats;
}
}
