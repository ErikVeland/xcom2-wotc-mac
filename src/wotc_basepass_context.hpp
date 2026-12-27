#pragma once
#include "wotc_rsm_texture.hpp"
#include "wotc_dxbc_vertex.hpp"
namespace xcom_native {
using ShowFlagPair=std::array<uint64_t,2>;
inline ShowFlagPair original_default_viewport_flags(bool masked){
 // Exact original appInitShowFlags constants, UGameViewportClient
 // constructor and Draw's optional mask; declared normal game view.
 ShowFlagPair a{0x1bfffff000000fc,0x53480000000000},b{0x201200000144,0x1d80000009c038},c{0x201200000044,0x11000000000000},mask{0xff7fffffffffffdb,0xffacffffffffffff};
 ShowFlagPair out{};for(int i=0;i<2;++i){out[i]=(a[i]&~b[i])|c[i];if(masked)out[i]&=mask[i];}return out;
}
inline ShaderFloat4 original_opaque_ambient_sky(const ShowFlagPair&flags){
 // Original exact selected no-lightmap/no-sky/no-translucent-FOW
 // setter: opaque blend mode skips translucent lighting queries.
 bool ambient=!(flags[0]&4ull)&&!(flags[1]&0x11000000000000ull);
 return ambient?ShaderFloat4{1,1,1,0}:ShaderFloat4{0,0,0,1};
}
inline bool exact_declared_opaque_material(const PackageMetadata&m,int32_t ref,std::span<const uint8_t>b){
 require(resource_kind(m,ref)=="Material"&&b.size()==m.object(ref).size,"original material identity");Cursor c{b,4};
 for(auto t:resource_tags(m,c))if(t.field=="BlendMode"){Cursor x{t.data};require(t.kind=="ByteProperty"&&t.data.size()==8,"material blend mode tag");if(ascii_name(m,resource_name(m,x))!="BLEND_Opaque")return false;}
 return true; // absence qualified by original Material declared CDO and enum zero.
}
}
