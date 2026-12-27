#pragma once
#include "wotc_floor_fallback.hpp"
namespace xcom_native {
inline std::vector<TextureMip> original_rsm_mips(const PackageMetadata&m,int32_t ref,std::span<const uint8_t>b){
 auto top=selected_diffuse_mip(m,ref,b,true);Cursor c{b,4};uint32_t sx=0,sy=0;
 for(auto a:resource_tags(m,c)){
  if(a.field=="SizeX"||a.field=="SizeY"){Cursor v{a.data};(a.field=="SizeX"?sx:sy)=v.u32();}
  if(a.field=="Filter"||a.field=="AddressX"||a.field=="AddressY"||a.field=="LODGroup"){
   require(a.kind=="ByteProperty"&&a.data.size()==8,"RSM texture sampler property");Cursor v{a.data};auto n=ascii_name(m,resource_name(m,v));
   require((a.field=="Filter"&&n=="TF_Linear")||((a.field=="AddressX"||a.field=="AddressY")&&n=="TA_Wrap")||(a.field=="LODGroup"&&(n=="TEXTUREGROUP_World"||n=="TEXTUREGROUP_WorldNormalMap")),"unqualified RSM sampler override");
  }
 }
 require(c.u32()==0&&c.u32()==0&&c.u32()==0,"RSM cooked source art");auto off=c.u32();require(off==m.object(ref).offset+c.p,"RSM source art extent");
 auto count=c.u32();require(count&&count<=16&&sx&&sy,"RSM source mip count");
 std::vector<TextureMip>out;
 for(uint32_t i=0;i<count;++i){
  TextureMip t;t.ref=ref;t.cache=top.cache;t.format=top.format;t.blockBytes=top.blockBytes;t.srgb=top.srgb;t.index=i;t.flags=c.u32();t.raw=c.u32();t.packed=c.u32();t.offset=c.u32();size_t begin=c.p;
  if(!t.flags){require(t.raw==t.packed&&t.offset==m.object(ref).offset+c.p,"RSM inline mip extent");c.skip(t.raw);}
  else if(t.flags==0x21)require(!t.raw&&t.packed==UINT32_MAX&&t.offset==UINT32_MAX,"RSM unused mip marker");
  else require(t.flags==0x101&&t.raw&&t.packed>24&&t.packed<=16u*1024*1024,"RSM external mip marker");
  t.width=c.u32();t.height=c.u32();require(t.width==std::max(4u,sx>>i)&&t.height==std::max(4u,sy>>i),"RSM mip dimension");
  if(i<top.index)continue;require(t.flags!=0x21,"RSM nonresident gap in selected chain");
  require(uint64_t((t.width+3)/4)*((t.height+3)/4)*t.blockBytes==t.raw,"RSM mip BC extent");if(!t.flags)t.data.assign(b.begin()+begin,b.begin()+begin+t.raw);
  out.push_back(std::move(t));
 }
 require(!out.empty()&&out.front().index==top.index,"RSM selected mip chain");
 return out;
}
}
