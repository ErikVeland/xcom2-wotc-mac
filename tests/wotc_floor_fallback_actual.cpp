#include "../src/wotc_floor_fallback.hpp"
#include <iostream>
#include <filesystem>
using namespace xcom_native;
int main(int argc,char**argv){if(argc!=3)return 1;try{
 auto decoder=[](int i){return [i](uint32_t f,const ChunkBlock&b,std::span<const uint8_t>in,std::span<uint8_t>out){
 std::cout<<"D "<<i<<" "<<f<<" "<<b.logical<<" "<<b.physical<<" "<<b.raw<<" "<<b.packed<<"\n";std::cout.write((const char*)in.data(),in.size()).flush();std::string s;std::getline(std::cin,s);require(s=="OK","decoder refused");std::cin.read((char*)out.data(),out.size());return BlockDecodeResult{in.size(),size_t(std::cin.gcount())};};};
 LogicalReader src(argv[1],decoder(0),4*1024*1024,PackageLayout::internalChunks),target(argv[2],decoder(1),4*1024*1024,PackageLayout::outerWrapper);auto m=read_wotc_header(src.metadata_header(),src.map().logicalEnd),t=read_wotc_header(target.metadata_header(),target.map().logicalEnd);
 int ref=0;for(size_t i=0;i<m.exports.size();++i){auto&r=m.exports[i];if(ascii_name(m,r.name)=="AdventFloorDetailsA"&&r.cls<0&&ascii_name(m,m.object(r.cls).name)=="MaterialInstanceConstant"){require(!ref,"ambiguous floor");ref=int(i+1);}}
 require(ref,"floor material absent");auto&o=m.object(ref);auto b=src.read(o.offset,o.size);auto refs=floor_material_resource_refs(m,ref,b);int32_t parent=0;Cursor c{b,4};for(auto z:resource_tags(m,c))if(z.field=="Parent")parent=object_tag(m,z);
 require(parent<0,"floor absent imported parent");auto parentRef=floor_resolve_import(m,parent,t,"Material");std::cout<<"PARENT "<<ref<<" "<<parent<<" "<<parentRef<<"\n";
 auto&po=t.object(parentRef);auto pb=target.read(po.offset,po.size);Cursor p{pb,4};std::set<std::string>seen;
 for(auto a:resource_tags(t,p))if(a.field=="Expressions"){Cursor x{a.data};auto n=x.u32();require(n<=1024&&a.data.size()==4+4*n,"parent expression list");for(uint32_t i=0;i<n;++i){int32_t r=x.i32();if(r<=0)continue;auto&node=t.object(r);require(node.outer==parentRef,"parent expression owner");if(node.cls>=0)continue;auto k=ascii_name(t,t.object(node.cls).name);if(k!="MaterialExpressionTextureSampleParameter2D"&&k!="MaterialExpressionTextureSampleParameterNormal")continue;
 auto nb=target.read(node.offset,node.size);Cursor nc{nb,4};std::string name;int32_t tex=0;for(auto q:resource_tags(t,nc)){if(q.field=="ParameterName"){Cursor d{q.data};name=ascii_name(t,resource_name(t,d));}else if(q.field=="Texture")tex=object_tag(t,q);}if(name=="Damage_Normal"||name=="Damage_Diffuse"){require(tex>0&&resource_kind(t,tex)=="Texture2D"&&seen.insert(name).second,"parent damage parameter");std::cout<<"EDITOR "<<name<<" "<<r<<" "<<tex<<"\n";}
 }}require(seen.size()==2,"missing editor damage node");
 for(size_t i=0;i<refs.size();++i){int r=refs[i],out=r;bool cross=r<0;if(cross)out=floor_resolve_import(m,r,t,"Texture2D");std::cout<<"F "<<i<<" "<<r<<" "<<cross<<" "<<out<<"\n";}
 // Qualify exactly the two missing resource-index fallbacks independently of
 // the parent editor expression values, which are a different query path.
 std::map<std::string,std::unique_ptr<OpenedPackage>> files; auto folder=std::filesystem::path(argv[1]).parent_path().string();
 auto decode=[](const std::string&cache,uint64_t off,std::span<const uint8_t>packed,size_t raw){std::cout<<"T "<<cache<<" "<<off<<" "<<packed.size()<<" "<<raw<<"\n";std::cout.write((const char*)packed.data(),packed.size()).flush();std::string status;std::getline(std::cin,status);require(status=="OK","fallback texture decoder refused");std::vector<uint8_t>out(raw);std::cin.read((char*)out.data(),out.size());require(size_t(std::cin.gcount())==raw,"fallback texture decode extent");return out;};
 for(auto i:{0,2}){auto r=floor_resolve_import(m,refs.at(i),t,"Texture2D");auto&q=t.object(r);auto bytes=target.read(q.offset,q.size);auto mip=selected_diffuse_mip(t,r,bytes,true);std::cout<<"M "<<i<<" "<<r<<" "<<mip.width<<" "<<mip.height<<" "<<mip.format<<" "<<mip.srgb<<" "<<mip.flags<<" "<<mip.raw<<" "<<mip.cache<<"\n";decode_diffuse_cache(mip,folder,files,decode);uint64_t hash=14695981039346656037ull;shader_fingerprint(hash,mip.data);std::cout<<"MIP "<<i<<" "<<hash<<"\n";}
 std::cout<<"DONE\n"<<std::flush;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 2;}}
