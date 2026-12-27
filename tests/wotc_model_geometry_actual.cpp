#include "../src/wotc_model_geometry.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=5)return 1;
 try{
 std::vector<std::unique_ptr<LogicalReader>> readers;std::vector<ScriptPackage> sources;
 auto decoder=[](size_t i){return [i](uint32_t flag,const ChunkBlock& b,std::span<const uint8_t> in,std::span<uint8_t> out){
  std::cout<<"D "<<i<<' '<<flag<<' '<<b.logical<<' '<<b.physical<<' '<<b.raw<<' '<<b.packed<<'\n';
  std::cout.write(reinterpret_cast<const char*>(in.data()),in.size()).flush();std::string status;std::getline(std::cin,status);
  if(status!="OK")throw std::runtime_error("decoder refusal");std::cin.read(reinterpret_cast<char*>(out.data()),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};
 };};
 const char*aliases[]={"Core","Engine","XComGame"};
 for(size_t i=0;i<3;++i){
  auto r=std::make_unique<LogicalReader>(argv[i+1],decoder(i),4u*1024*1024,PackageLayout::outerWrapper);
  auto h=r->metadata_header();auto m=read_wotc_header(h,r->map().logicalEnd);
  std::vector<std::pair<uint32_t,uint32_t>> extents;for(auto&o:m.exports)extents.push_back({o.offset,o.size});auto ptr=r.get();
  sources.push_back({aliases[i],std::move(m),[ptr,extents=std::move(extents)](int32_t r){auto [off,size]=extents.at(size_t(r-1));return ptr->read(off,size);}});readers.push_back(std::move(r));
 }
 ScriptBindings bindings(std::move(sources));
 LogicalReader map(argv[4],decoder(3),8u*1024*1024,PackageLayout::internalChunks);
 auto m=read_wotc_header(map.metadata_header(),map.map().logicalEnd);
 auto payload=[&](int32_t r){auto&o=m.object(r);return map.read(o.offset,o.size);};
 auto roots=world_map_roots(m,payload);
 auto arena=preload_world_components(m,roots,bindings,payload);
 auto models=load_actual_models(m,roots,payload);
 std::map<int32_t,int32_t> refs;
 for(auto&[r,v]:arena.records)for(auto&p:v.properties)if(ascii_name(m,p.name)=="Brush"&&p.kind=="ObjectProperty"){
  require(p.refs.size()==1&&models.contains(p.refs[0])&&models.at(p.refs[0]).owner==v.owner,"Brush component model link");
  require(refs.emplace(p.refs[0],r).second,"duplicate brush component model binding");
 }
 for(auto&[r,g]:models){
  require(g.owner==roots.level||refs.contains(r),"unbound actor-owned UModel");
  std::cout<<"M "<<r<<' '<<g.owner<<' '<<g.vectors.size()<<' '<<g.points.size()<<' '<<g.polygons.size()<<' '<<g.surfaceCount<<' '<<g.vertexCount<<' '<<g.triangles.size()<<' '<<g.nativeTail.size()<<' '<<fingerprint(g.nativeTail)<<' '<<(refs.contains(r)?refs.at(r):0)<<'\n';
  std::cout<<"DIMS";for(auto v:g.origin)std::cout<<' '<<std::bit_cast<uint32_t>(v);for(auto v:g.extent)std::cout<<' '<<std::bit_cast<uint32_t>(v);std::cout<<' '<<std::bit_cast<uint32_t>(g.radius)<<'\n';
  for(auto p:g.vectors){std::cout<<"F";for(auto x:p)std::cout<<' '<<std::bit_cast<uint32_t>(x);std::cout<<'\n';}
  for(auto p:g.points){std::cout<<"Q";for(auto x:p)std::cout<<' '<<std::bit_cast<uint32_t>(x);std::cout<<'\n';}
  for(auto&poly:g.polygons){
   std::cout<<"B";for(auto x:poly.lower)std::cout<<' '<<std::bit_cast<uint32_t>(x);for(auto x:poly.upper)std::cout<<' '<<std::bit_cast<uint32_t>(x);
   for(auto i:poly.indices)std::cout<<' '<<i;std::cout<<'\n';
  }
  for(auto t:g.triangles)std::cout<<"T "<<t[0]<<' '<<t[1]<<' '<<t[2]<<'\n';
 }
 require(!models.empty(),"actual model roster");
 auto r=models.begin()->first;bool rejected=false;
 try{auto bytes=payload(r);bytes.at(40)=0;(void)decode_actual_model(m,r,bytes);}
 catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"invalid native width accepted");std::cout<<"N invalid model width refused\n";
 auto actual=std::find_if(models.begin(),models.end(),[](auto& q){return q.second.vertexCount>0;});require(actual!=models.end(),"missing actual BSP model");
 rejected=false;
 try{
  auto bytes=payload(actual->first);Cursor c{bytes,40};
  for(auto width:{12u,12u,64u}){require(c.u32()==width,"mutation layout");auto n=c.u32();c.skip(n*width);}
  c.skip(4);auto n=c.u32();c.skip(n*60);require(c.u32()==24&&c.u32()>0,"mutation verts");
  for(size_t i=0;i<4;++i)bytes.at(c.p+i)=0xff;
  (void)decode_actual_model(m,actual->first,bytes);
 }catch(const std::invalid_argument&){rejected=true;}
 require(rejected,"invalid native point index accepted");std::cout<<"N invalid model point reference refused\n";
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
