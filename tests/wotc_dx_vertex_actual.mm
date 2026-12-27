#include "../src/wotc_diffuse_resources.hpp"
#include "wotc_dx_vertex_metal.hpp"
#include "../src/wotc_logical_reader.hpp"
#include <iostream>
using namespace xcom_native;
static uint64_t fingerprint(std::span<const uint8_t> bytes){uint64_t h=14695981039346656037ull;for(auto v:bytes){h^=v;h*=1099511628211ull;}return h;}
int main(int argc,char**argv){
 if(argc!=7)return 1;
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
 auto meshes=load_actual_static_meshes(m,arena,payload);auto scene=build_static_scene(m,bindings,arena,meshes,payload);
 LogicalReader cache(argv[5],decoder(4),4u*1024*1024);auto cm=read_wotc_header(cache.metadata_header(),cache.map().logicalEnd);
 auto read=[&](uint64_t a,size_t n){return cache.read(a,n);};auto directory=index_actual_shader_directory(cm,1,read);ShaderKeyMatcher match(cm,directory);
 std::vector<VertexActualDraw>draws;std::optional<OriginalVertexProgram>program;std::optional<ShaderGuid>shader;
 for(auto&v:scene.instances){auto&mesh=meshes.meshes.at(v.mesh);std::vector<int32_t>overrides;
  for(auto&p:arena.records.at(v.component).properties)if(ascii_name(m,p.name)=="Materials")overrides=p.refs;
  for(size_t j=0;j<mesh.sections.size();++j){auto&s=mesh.sections[j];int32_t mat=j<overrides.size()&&overrides[j]?overrides[j]:s.material;
   if(mat<=0||ascii_name(m,m.object(mat).name)!="AdventFloorDetailsA")continue;
   auto b=payload(mat);auto bound=bind_actual_material_variant(m,mat,b,match);require(bound.compiled,"floor original variant unresolved");
   int n=0;for(auto&f:bound.compiled->factories)if(ascii_name(cm,f.factory)=="FLocalVertexFactory")for(auto&r:f.shaders)if(ascii_name(cm,r.type)=="TBasePassVertexShaderFNoLightMapPolicyFNoDensityPolicy"){
    ++n;auto&h=directory.headers.at(r.shader);if(shader)require(*shader==r.shader,"floor variant vertex GUID differs");else{
     shader=r.shader;auto originalCode=read(h.bytecode,h.size);auto original=decode_dxbc(originalCode);program=translate_vertex_tokens(original);std::cout<<"S "<<mat<<" "<<bound.compiled->offset<<" "<<h.bytecode<<" "<<h.size<<" "<<fingerprint(originalCode)<<" "<<program->instructions.size()<<"\n";
     for(auto[k,mask]:program->constantReads)std::cout<<"C "<<k.first<<" "<<k.second<<" "<<mask<<"\n";
     auto mutated=original;mutated.tokens[51]=(mutated.tokens[51]&~0x7ffu)|0x7ffu;bool refused=false;try{(void)translate_vertex_tokens(mutated);}catch(const std::invalid_argument&){refused=true;}require(refused,"unsupported original shader opcode accepted");
    }
   }
   require(n==1,"floor original shader ambiguity");draws.push_back({v.component,v.mesh,s.first,s.triangles,v.world});
  }
 }
 auto camera=authored_intro_camera(m,roots,bindings,payload);require(camera&&program,"original authored floor scene unavailable");
 render_original_floor_vertex(*program,draws,meshes,*camera,argv[6]);
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
}
