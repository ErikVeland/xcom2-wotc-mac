#include "../src/wotc_diffuse_resources.hpp"
#include "../src/wotc_material_graph.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=6)return 1;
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
 auto meshes=load_actual_static_meshes(m,arena,payload);
 std::cout.precision(9);
 auto scene=build_static_scene(m,bindings,arena,meshes,payload);
 std::set<int32_t> master,visited;
 for(auto&v:scene.instances){std::vector<int32_t> overrides;
  for(auto&p:arena.records.at(v.component).properties)if(ascii_name(m,p.name)=="Materials")overrides=p.refs;
  auto& sec=meshes.meshes.at(v.mesh).sections;
  for(size_t j=0;j<sec.size();++j){auto r=j<overrides.size()&&overrides[j]?overrides[j]:sec[j].material;
   while(r>0&&visited.insert(r).second){
    if(resource_kind(m,r)=="Material"){master.insert(r);break;}
    require(resource_kind(m,r)=="MaterialInstanceConstant","material chain class");auto bytes=payload(r);Cursor c{bytes,4};int32_t parent=0;
    for(auto t:resource_tags(m,c))if(t.field=="Parent")parent=object_tag(m,t);
    require(parent!=0,"material chain parent");r=parent;
   }
  }
 }
 for(auto r:master){
  auto g=cooked_material_graph(m,r,payload);
  std::cout<<"M "<<r<<" "<<g.slots.size()<<" "<<g.nodes.size()<<" "<<g.nativeTail.size()<<" "<<fingerprint(g.nativeTail)<<"\n";
  for(auto&o:g.outputs)std::cout<<"O "<<o.field<<" "<<o.hasExpression<<" "<<o.expression<<" "<<o.hasIndex<<" "<<o.outputIndex<<"\n";
  for(auto&n:g.nodes)std::cout<<"E "<<n.ref<<" "<<n.kind<<" "<<(n.parameter.empty()?"-":n.parameter)<<" "<<fingerprint(n.bytes)<<"\n";
 }
 auto path=[&](int32_t r){std::vector<std::string> parts;while(r){require(parts.size()<64,"asset path depth");auto&o=m.object(r);auto n=ascii_name(m,o.name);if(o.name.instance)n+="#"+std::to_string(o.name.instance);parts.push_back(n);r=o.outer;}std::string full;for(auto i=parts.rbegin();i!=parts.rend();++i)full+="/"+*i;return full;};
 std::set<int32_t> sk;
 for(auto&[r,v]:arena.records)for(auto&p:v.properties){
  auto field=ascii_name(m,p.name);if(field!="SkeletalMesh"&&field!="PhysicsAsset"&&field!="AnimTreeTemplate"&&field!="AnimSets")continue;
  for(auto target:p.refs){if(!target)continue;
   std::cout<<"R "<<r<<" "<<field<<" "<<target<<" "<<path(target)<<"\n";
   if(field=="SkeletalMesh"&&target>0){require(resource_kind(m,target)=="SkeletalMesh","skeletal link class");sk.insert(target);}
  }
 }
 for(auto r:sk){auto&o=m.object(r);require(o.size<=8u*1024*1024,"skeletal exact input budget");auto d=payload(r);require(d.size()==o.size,"skeletal source extent");std::cout<<"K "<<r<<" "<<o.size<<" "<<fingerprint(d)<<"\n";}
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
