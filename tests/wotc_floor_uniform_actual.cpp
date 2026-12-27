#include "../src/wotc_floor_uniform.hpp"
#include <iostream>
using namespace xcom_native;
int main(int argc,char**argv){if(argc!=3)return 1;try{
 auto decoder=[](int i){return [i](uint32_t f,const ChunkBlock&b,std::span<const uint8_t>in,std::span<uint8_t>out){
 std::cout<<"D "<<i<<" "<<f<<" "<<b.logical<<" "<<b.physical<<" "<<b.raw<<" "<<b.packed<<"\n";std::cout.write((const char*)in.data(),in.size()).flush();std::string s;std::getline(std::cin,s);require(s=="OK","decoder refused");std::cin.read((char*)out.data(),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};};};
 LogicalReader cache(argv[1],decoder(0),4*1024*1024);auto cm=read_wotc_header(cache.metadata_header(),cache.map().logicalEnd);
 auto read=[&](uint64_t a,size_t n){return cache.read(a,n);};auto dir=index_actual_shader_directory(cm,1,read);ShaderKeyMatcher matcher(cm,dir);
 LogicalReader source(argv[2],decoder(1),4*1024*1024,PackageLayout::internalChunks);auto m=read_wotc_header(source.metadata_header(),source.map().logicalEnd);
 int ref=0;for(size_t i=0;i<m.exports.size();++i){auto&r=m.exports[i];if(ascii_name(m,r.name)=="AdventFloorDetailsA"&&r.cls<0&&ascii_name(m,m.object(r.cls).name)=="MaterialInstanceConstant"){require(!ref,"ambiguous floor");ref=int(i+1);}}
 require(ref,"floor material absent");auto&o=m.object(ref);auto bytes=source.read(o.offset,o.size);auto binding=bind_actual_material_variant(m,ref,bytes,matcher);require(binding.compiled,"floor compiled map absent");auto&map=*binding.compiled;
 auto tail=read(map.tail,map.end-map.tail);auto rows=floor_uniform_expressions(cm,map,tail);auto overrides=floor_material_overrides(m,ref,bytes);
 std::cout<<"H "<<ref<<" "<<map.offset<<" "<<map.tail<<" "<<map.end<<"\n";
 for(auto&v:rows){std::cout<<"U "<<v.kind<<" "<<v.index<<" "<<v.name;for(auto w:v.words)std::cout<<" "<<w;std::cout<<"\n";}
 for(auto&v:overrides){std::cout<<"O "<<v.kind<<" "<<v.name;for(auto w:v.words)std::cout<<" "<<w;std::cout<<"\n";}
 for(auto&f:map.factories)if(ascii_name(cm,f.factory)=="FLocalVertexFactory")for(auto&x:f.shaders){auto&h=dir.headers.at(x.shader);if(h.frequency!=3)continue;auto p=original_shader_program(h,read,true);auto name=ascii_name(cm,x.type);for(auto&b:p.bindings)std::cout<<"R "<<name<<" "<<b.name<<" "<<b.type<<" "<<b.slot<<" "<<b.count<<"\n";for(auto&v:p.variables)if(v.flags&2)std::cout<<"V "<<name<<" "<<v.buffer<<" "<<v.bufferSlot<<" "<<v.name<<" "<<v.offset<<" "<<v.size<<" "<<v.flags<<"\n";for(auto&x:floor_texture_slots(p,rows,overrides))std::cout<<"T "<<name<<" "<<x.slot<<" "<<x.expression<<" "<<x.name<<" "<<x.directOverride<<"\n";}
 tail.back()^=1;bool refused=false;try{(void)floor_uniform_expressions(cm,map,tail);}catch(const std::invalid_argument&){refused=true;}require(refused,"bad uniform tail accepted");
 std::cout<<"P\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 2;}}
