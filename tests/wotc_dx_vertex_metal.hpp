#pragma once
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <iostream>
#include "wotc_dxbc_vertex.hpp"
#include "wotc_authored_camera.hpp"
namespace xcom_native {
struct alignas(16) VertexSceneUniforms{std::array<ShaderFloat4,56>cb0{};std::array<ShaderFloat4,5>cb1{};};
inline float vertex_determinant(const SceneMatrix&m){
 return m[0]*(m[5]*m[10]-m[6]*m[9])-m[4]*(m[1]*m[10]-m[2]*m[9])+m[8]*(m[1]*m[6]-m[2]*m[5]);
}
inline SceneMatrix vertex_inverse(const SceneMatrix&m){
 auto d=vertex_determinant(m);require(std::fabs(d)>1e-12f,"singular original world transform");SceneMatrix x{};
 x[0]=(m[5]*m[10]-m[6]*m[9])/d;x[1]=(m[2]*m[9]-m[1]*m[10])/d;x[2]=(m[1]*m[6]-m[2]*m[5])/d;
 x[4]=(m[6]*m[8]-m[4]*m[10])/d;x[5]=(m[0]*m[10]-m[2]*m[8])/d;x[6]=(m[2]*m[4]-m[0]*m[6])/d;
 x[8]=(m[4]*m[9]-m[5]*m[8])/d;x[9]=(m[1]*m[8]-m[0]*m[9])/d;x[10]=(m[0]*m[5]-m[1]*m[4])/d;
 x[15]=1;for(size_t j=0;j<3;++j)x[12+j]=-(m[12]*x[j]+m[13]*x[4+j]+m[14]*x[8+j]);
 auto test=scene_product(m,x);for(size_t i=0;i<16;++i)require(std::fabs(test[i]-(i%5==0?1.f:0.f))<.01f,"original matrix inverse check");return x;
}
inline float vertex_half(uint16_t x){
 auto exp=(x>>10)&31,mant=x&1023;require(exp!=31,"nonfinite source UV");float v=exp?std::ldexp(float(1024+mant),int(exp)-25):std::ldexp(float(mant),-24);return (x&0x8000)?-v:v;
}
inline ShaderRegisterFile actual_vertex_inputs(const StaticMeshGeometry&m,size_t i){
 require(i<m.positions.size()&&m.uvCount>=1&&m.uvStride>=12,"vertex source stream");ShaderRegisterFile v{};
 auto p=m.positions[i];v[0]={p[0],p[1],p[2],1};size_t at=i*m.uvStride;require(at+m.uvStride<=m.tangentUvBytes.size(),"vertex source tangent extent");
 auto&b=m.tangentUvBytes;for(size_t j=0;j<4;++j){v[1][j]=b[at+j]/255.f;v[2][j]=b[at+4+j]/255.f;v[3][j]=1.f;}
 if(!m.colorBytes.empty()){require(m.colorBytes.size()==m.positions.size()*4,"vertex source color extent");for(size_t j=0;j<4;++j)v[3][j]=m.colorBytes[i*4+j]/255.f;}
 Cursor q{std::span<const uint8_t>(b),at+8};if(m.fullPrecision){for(size_t j=0;j<2;++j)v[4][j]=std::bit_cast<float>(q.u32());}
 else{for(size_t j=0;j<2;++j){uint16_t h=uint16_t(b[q.p]|uint16_t(b[q.p+1])<<8);q.p+=2;v[4][j]=vertex_half(h);}}
 return v;
}
inline VertexSceneUniforms actual_vertex_uniforms(const SceneMatrix&w,const SceneMatrix&projection,ModelVector camera,const OriginalVertexProgram&p){
 // Exact original used registers, as witnessed by original RDEF and token
 // operands. No material uniform or texture register is read by this VS.
 const std::map<std::pair<uint32_t,uint32_t>,uint32_t>allowed={{{0,0},15},{{0,1},15},{{0,2},15},{{0,3},15},{{0,47},7},{{0,52},1},{{0,53},7},{{0,54},7},{{0,55},7},{{1,0},15},{{1,1},15},{{1,2},15},{{1,3},15},{{1,4},15}};
 require(p.constantReads==allowed,"DXBC actual uniform register profile not qualified");
 VertexSceneUniforms u;auto inverse=vertex_inverse(w);
 for(size_t j=0;j<4;++j){std::copy_n(w.begin()+4*j,4,u.cb0[j].begin());std::copy_n(projection.begin()+4*j,4,u.cb1[j].begin());}
 for(size_t j=0;j<3;++j)std::copy_n(inverse.begin()+4*j,4,u.cb0[53+j].begin());
 u.cb0[52][0]=vertex_determinant(w)<0?-1.f:1.f;
 // Explicit stationary diagnostic view, no pre-view rebasing or temporal
 // jitter. This is not a claim of original per-frame runtime TAA values.
 u.cb0[47]={0,0,0,0};u.cb1[4]={camera[0],camera[1],camera[2],1};return u;
}
struct VertexActualDraw{int32_t component=0,mesh=0;uint32_t first=0,triangles=0;SceneMatrix world{};};
inline void render_original_floor_vertex(const OriginalVertexProgram&p,const std::vector<VertexActualDraw>&draws,const StaticMeshArena&meshes,const AuthoredCamera&camera,const char*destination){
 @autoreleasepool{
  require(!draws.empty()&&p.temps==6&&p.outputs[7]==15&&p.buffers[0]==56&&p.buffers[1]==5,"original floor VS interface");
  id<MTLDevice> device=MTLCreateSystemDefaultDevice();require(device!=nil,"Metal device unavailable");id<MTLCommandQueue>queue=[device newCommandQueue];require(queue!=nil,"Metal queue");
  std::string code="#include <metal_stdlib>\nusing namespace metal;\n"+metal_vertex_function(p)+R"MSL(
struct InputRegisters{float4 v[16];};
struct OutputRegisters{float4 o[16];};
struct Uniforms{float4 cb0[56];float4 cb1[5];};
kernel void test_original(const device InputRegisters *inputs [[buffer(0)]],constant Uniforms& u [[buffer(1)]],device OutputRegisters* outputs [[buffer(2)]],uint id [[thread_position_in_grid]]){
 float4 v[16],o[16]={};for(uint i=0;i<16;++i)v[i]=inputs[id].v[i];original_vertex(v,u.cb0,u.cb1,o);for(uint i=0;i<16;++i)outputs[id].o[i]=o[i];
}
struct VSOut{float4 position [[position]];float2 uv;};
vertex VSOut scene_vertex(uint id [[vertex_id]],const device InputRegisters *inputs [[buffer(0)]],constant Uniforms& u [[buffer(1)]]){
 float4 v[16],o[16]={};for(uint i=0;i<16;++i)v[i]=inputs[id].v[i];original_vertex(v,u.cb0,u.cb1,o);return {o[7],o[3].xy};
}
fragment float4 show_uv(VSOut i [[stage_in]]){
 // Explicit diagnostic visualization of real vertex-produced UV, NOT the
 // original material pixel program, and no fabricated material uniforms.
 return float4(0.25+0.60*fract(i.uv.x),0.34+0.50*fract(i.uv.y),0.78,1);
}
)MSL";
  NSError*error=nil;MTLCompileOptions*options=[MTLCompileOptions new];options.mathMode=MTLMathModeSafe;options.mathFloatingPointFunctions=MTLMathFloatingPointFunctionsPrecise;
  NSString*msl=[NSString stringWithUTF8String:code.c_str()];id<MTLLibrary>lib=[device newLibraryWithSource:msl options:options error:&error];if(!lib)throw std::runtime_error([[error localizedDescription] UTF8String]);
  id<MTLComputePipelineState>cp=[device newComputePipelineStateWithFunction:[lib newFunctionWithName:@"test_original"] error:&error];if(!cp)throw std::runtime_error([[error localizedDescription] UTF8String]);
  auto desc=[MTLRenderPipelineDescriptor new];desc.vertexFunction=[lib newFunctionWithName:@"scene_vertex"];desc.fragmentFunction=[lib newFunctionWithName:@"show_uv"];desc.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm_sRGB;desc.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
  id<MTLRenderPipelineState>rp=[device newRenderPipelineStateWithDescriptor:desc error:&error];if(!rp)throw std::runtime_error([[error localizedDescription] UTF8String]);
  auto dd=[MTLDepthStencilDescriptor new];dd.depthCompareFunction=MTLCompareFunctionLess;dd.depthWriteEnabled=YES;id<MTLDepthStencilState>ds=[device newDepthStencilStateWithDescriptor:dd];
  constexpr size_t width=1280,height=720;auto td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm_sRGB width:width height:height mipmapped:NO];td.usage=MTLTextureUsageRenderTarget;td.storageMode=MTLStorageModeShared;auto color=[device newTextureWithDescriptor:td];
  auto dt=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:width height:height mipmapped:NO];dt.usage=MTLTextureUsageRenderTarget;dt.storageMode=MTLStorageModePrivate;auto depth=[device newTextureWithDescriptor:dt];require(color&&depth&&ds,"Metal original VS draw targets");
  auto dot=[](const ModelVector&a,const ModelVector&b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
  SceneTransform t;t.location=camera.position;t.rotation=camera.rotation;auto rot=scene_matrix(t);
  ModelVector f{rot[0],rot[1],rot[2]},r{rot[4],rot[5],rot[6]},u{rot[8],rot[9],rot[10]};
  float scale=1/std::tan(camera.fov*float(std::numbers::pi/360.0)),aspect=float(width)/height,near=1.f,far=100000.f,dz=far/(far-near);SceneMatrix authored{};
  for(size_t j=0;j<3;++j){authored[j*4]=r[j]*scale;authored[j*4+1]=u[j]*scale*aspect;authored[j*4+2]=f[j]*dz;authored[j*4+3]=f[j];}
  authored[12]=-dot(r,camera.position)*scale;authored[13]=-dot(u,camera.position)*scale*aspect;authored[14]=-dot(f,camera.position)*dz-near*dz;authored[15]=-dot(f,camera.position);
  // Second camera is explicitly an orthographic inspection fit to actual
  // source instances, with same authored orientation, not original game view.
  ModelVector lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};for(auto&d:draws)for(auto p0:meshes.meshes.at(d.mesh).positions){auto w=scene_point(p0,d.world);ModelVector a{dot(r,w),dot(u,w),dot(f,w)};for(size_t j=0;j<3;++j){lo[j]=std::min(lo[j],a[j]);hi[j]=std::max(hi[j],a[j]);}}
  float halfY=std::max(1.f,std::max((hi[1]-lo[1])*.58f,(hi[0]-lo[0])*.58f/aspect)),halfX=halfY*aspect,range=std::max(1.f,(hi[2]-lo[2])*1.1f);
  SceneMatrix inspection{};for(size_t j=0;j<3;++j){inspection[j*4]=r[j]/halfX;inspection[j*4+1]=u[j]/halfY;inspection[j*4+2]=f[j]/range;}inspection[12]=-(lo[0]+hi[0])/(2*halfX);inspection[13]=-(lo[1]+hi[1])/(2*halfY);inspection[14]=-(lo[2]-.04f*range)/range;inspection[15]=1;
  size_t totalVertices=0,totalTriangles=0;float worst=0;
  NSMutableDictionary<NSNumber*,id<MTLBuffer>>*inputs=[NSMutableDictionary dictionary],*indices=[NSMutableDictionary dictionary];std::map<int32_t,std::vector<ShaderRegisterFile>> cpu;
  for(auto&d:draws)if(!inputs[@(d.mesh)]){auto&m=meshes.meshes.at(d.mesh);auto&v=cpu[d.mesh];for(size_t i=0;i<m.positions.size();++i)v.push_back(actual_vertex_inputs(m,i));inputs[@(d.mesh)]=[device newBufferWithBytes:v.data() length:v.size()*sizeof(ShaderRegisterFile) options:MTLResourceStorageModeShared];indices[@(d.mesh)]=[device newBufferWithBytes:m.indexBytes.data() length:m.indexBytes.size() options:MTLResourceStorageModeShared];}
  std::cout.precision(9);
  for(auto&d:draws){auto&v=cpu.at(d.mesh);auto uniform=actual_vertex_uniforms(d.world,authored,camera.position,p);auto output=[device newBufferWithLength:v.size()*sizeof(ShaderRegisterFile) options:MTLResourceStorageModeShared];require(output!=nil,"Metal original vertex output buffer");
   auto cb=[queue commandBuffer];auto e=[cb computeCommandEncoder];[e setComputePipelineState:cp];[e setBuffer:inputs[@(d.mesh)] offset:0 atIndex:0];[e setBytes:&uniform length:sizeof(uniform) atIndex:1];[e setBuffer:output offset:0 atIndex:2];[e dispatchThreads:MTLSizeMake(v.size(),1,1) threadsPerThreadgroup:MTLSizeMake(std::min<size_t>(cp.maxTotalThreadsPerThreadgroup,v.size()),1,1)];[e endEncoding];[cb commit];[cb waitUntilCompleted];require(cb.status==MTLCommandBufferStatusCompleted,"Metal original vertex dispatch");
   auto gpu=reinterpret_cast<const ShaderRegisterFile*>(output.contents);std::vector<ShaderFloat4>a(uniform.cb0.begin(),uniform.cb0.end()),b(uniform.cb1.begin(),uniform.cb1.end());
   for(size_t j=0;j<v.size();++j){auto expected=execute_vertex_cpu(p,v[j],a,b);std::cout<<"V "<<d.component<<" "<<d.mesh<<" "<<j;
    for(size_t reg=0;reg<8;++reg)for(size_t lane=0;lane<4;++lane){float x=gpu[j][reg][lane],y=expected[reg][lane];require(std::isfinite(x)&&std::isfinite(y)&&std::abs(x-y)<=.001f+std::abs(y)*.00002f,"Metal vs original-token CPU register mismatch");worst=std::max(worst,std::abs(x-y));std::cout<<" "<<x;}std::cout<<"\n";
   }totalVertices+=v.size();totalTriangles+=d.triangles;
  }
  for(bool fit:{false,true}){
   auto pass=[MTLRenderPassDescriptor renderPassDescriptor];pass.colorAttachments[0].texture=color;pass.colorAttachments[0].loadAction=MTLLoadActionClear;pass.colorAttachments[0].storeAction=MTLStoreActionStore;pass.colorAttachments[0].clearColor=MTLClearColorMake(.025,.035,.045,1);pass.depthAttachment.texture=depth;pass.depthAttachment.loadAction=MTLLoadActionClear;pass.depthAttachment.storeAction=MTLStoreActionDontCare;pass.depthAttachment.clearDepth=1;
   auto cb=[queue commandBuffer];auto e=[cb renderCommandEncoderWithDescriptor:pass];[e setRenderPipelineState:rp];[e setDepthStencilState:ds];[e setCullMode:MTLCullModeNone];
   for(auto&d:draws){auto uniform=actual_vertex_uniforms(d.world,fit?inspection:authored,camera.position,p);[e setVertexBuffer:inputs[@(d.mesh)] offset:0 atIndex:0];[e setVertexBytes:&uniform length:sizeof(uniform) atIndex:1];[e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:size_t(d.triangles)*3 indexType:MTLIndexTypeUInt16 indexBuffer:indices[@(d.mesh)] indexBufferOffset:size_t(d.first)*2];}
   [e endEncoding];[cb commit];[cb waitUntilCompleted];require(cb.status==MTLCommandBufferStatusCompleted,"Metal original VS draw");
   std::vector<uint8_t>pixels(width*height*4);[color getBytes:pixels.data() bytesPerRow:width*4 fromRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0];size_t changed=0;for(size_t j=0;j<pixels.size();j+=4)if(pixels[j]!=pixels[0]||pixels[j+1]!=pixels[1]||pixels[j+2]!=pixels[2])++changed;
   for(size_t j=0;j<pixels.size();j+=4)std::swap(pixels[j],pixels[j+2]);auto provider=CGDataProviderCreateWithData(nullptr,pixels.data(),pixels.size(),nullptr);auto cs=CGColorSpaceCreateDeviceRGB();auto img=CGImageCreate(width,height,8,32,width*4,cs,kCGImageAlphaLast,provider,nullptr,false,kCGRenderingIntentDefault);
   auto path=std::string(destination)+(fit?"-inspection.png":"-authored.png");auto writer=CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]],CFSTR("public.png"),1,nullptr);require(img&&writer,"original vertex PNG writer");CGImageDestinationAddImage(writer,img,nullptr);require(CGImageDestinationFinalize(writer),"original vertex PNG finalize");CFRelease(writer);CGImageRelease(img);CGColorSpaceRelease(cs);CGDataProviderRelease(provider);
   require(fit?changed>0:true,"original vertex inspection output empty");
   std::cout<<"G "<<(fit?"inspection":"authored")<<" "<<[[device name]UTF8String]<<" draws "<<draws.size()<<" triangles "<<totalTriangles<<" vertices "<<totalVertices<<" pixels "<<changed<<" GPU_ms "<<(cb.GPUEndTime-cb.GPUStartTime)*1000<<" max_CPU_GPU_abs "<<worst<<"\n";
  }
 }
}
}
