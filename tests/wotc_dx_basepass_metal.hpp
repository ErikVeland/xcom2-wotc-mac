#pragma once
#include "wotc_dx_vertex_metal.hpp"
#include "wotc_dxbc_rsm.hpp"
#include "wotc_basepass_context.hpp"
namespace xcom_native {
struct BasePassUniforms{std::array<ShaderFloat4,75>cb0{};std::array<ShaderFloat4,5>cb2{};};
inline void render_original_basepass(const OriginalVertexProgram&vs,const RSMProgram&ps,const std::vector<std::vector<TextureMip>>&textures,const std::vector<VertexActualDraw>&draws,const StaticMeshArena&meshes,const AuthoredCamera&camera,const BasePassUniforms&pu,const char*destination){
 @autoreleasepool{
 require(textures.size()==5&&ps.buffers[0]==75&&ps.buffers[2]==5&&ps.outputs[0]==15&&ps.outputs[4]==15&&ps.inputs[0]==7&&ps.inputs[1]==15&&ps.inputs[2]==8&&ps.inputs[3]==3,"RSM declared interface");
 auto device=MTLCreateSystemDefaultDevice();require(device!=nil,"RSM Metal device unavailable");auto queue=[device newCommandQueue];require(queue!=nil,"RSM Metal queue unavailable");
 NSMutableArray<id<MTLTexture>>*gpuTextures=[NSMutableArray array];
 for(auto&mips:textures){require(!mips.empty(),"empty RSM texture chain");auto&top=mips.front();MTLPixelFormat format=MTLPixelFormatInvalid;
  if(top.format=="PF_BC5")format=MTLPixelFormatBC5_RGUnorm;else if(top.format=="PF_DXT1")format=top.srgb?MTLPixelFormatBC1_RGBA_sRGB:MTLPixelFormatBC1_RGBA;else if(top.format=="PF_DXT5")format=top.srgb?MTLPixelFormatBC3_RGBA_sRGB:MTLPixelFormatBC3_RGBA;
  require(format!=MTLPixelFormatInvalid,"unqualified RSM Metal format");
  auto td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:top.width height:top.height mipmapped:YES];require(mips.size()<=td.mipmapLevelCount&&!mips.empty(),"basepass source mip chain length");td.mipmapLevelCount=mips.size();td.storageMode=MTLStorageModeShared;td.usage=MTLTextureUsageShaderRead;
  auto tex=[device newTextureWithDescriptor:td];require(tex!=nil,"RSM compressed texture unavailable");
  for(size_t i=0;i<mips.size();++i){auto&t=mips[i];auto w=std::max(1u,top.width>>i),h=std::max(1u,top.height>>i);require(t.width==std::max(4u,w)&&t.height==std::max(4u,h)&&t.data.size()==t.raw,"RSM mip data extent");[tex replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:i withBytes:t.data.data() bytesPerRow:((w+3)/4)*t.blockBytes];}
  [gpuTextures addObject:tex];
 }
 // Declared installed desktop SystemSettings (not observed live profile):
 // linear min/mag, anisotropic limit four, nearest mip, default TA_Wrap.
 auto sd=[MTLSamplerDescriptor new];sd.minFilter=MTLSamplerMinMagFilterLinear;sd.magFilter=MTLSamplerMinMagFilterLinear;sd.mipFilter=MTLSamplerMipFilterNearest;sd.sAddressMode=MTLSamplerAddressModeRepeat;sd.tAddressMode=MTLSamplerAddressModeRepeat;sd.maxAnisotropy=4;auto sampler=[device newSamplerStateWithDescriptor:sd];require(sampler!=nil,"RSM sampler unavailable");
 std::string code="#include <metal_stdlib>\nusing namespace metal;\n"+metal_vertex_function(vs)+basepass_metal_function(ps,false)+basepass_metal_function(ps,true)+R"MSL(
 struct VertexInput{float4 v[16];};struct VertexUniform{float4 cb0[56];float4 cb1[5];};
 struct PixelUniform{float4 cb0[75];float4 cb2[5];};
 struct PixelProbe{float4 v[4];};struct PixelResult{float4 samples[5];float4 coords[5];float4 result[5];};
 kernel void probe_pixel(const device PixelProbe* input [[buffer(0)]],constant PixelUniform& u [[buffer(1)]],device PixelResult* out [[buffer(2)]],texture2d<float> t0 [[texture(0)]],texture2d<float> t1 [[texture(1)]],texture2d<float> t2 [[texture(2)]],texture2d<float> t3 [[texture(3)]],texture2d<float> t4 [[texture(4)]],sampler s [[sampler(0)]],uint id [[thread_position_in_grid]]){
  float4 v[16]={},o[5]={},samples[5]={},coords[5]={};for(uint j=0;j<4;++j)v[j]=input[id].v[j];
  basepass_compute(v,u.cb0,u.cb2,t0,t1,t2,t3,t4,s,o,samples,coords);for(uint j=0;j<5;++j){out[id].samples[j]=samples[j];out[id].coords[j]=coords[j];out[id].result[j]=o[j];}
 }
 struct BaseOut{float4 position [[position]];float4 normal0 [[centroid_perspective]];float4 normal1 [[centroid_perspective]];float4 color;float2 uv;};
 vertex BaseOut scene_vertex(uint id [[vertex_id]],const device VertexInput* input [[buffer(0)]],constant VertexUniform& u [[buffer(1)]]){
  float4 v[16],o[16]={};for(uint i=0;i<16;++i)v[i]=input[id].v[i];original_vertex(v,u.cb0,u.cb1,o);return {o[7],o[0],o[1],o[2],o[3].xy};
 }
 struct Targets{float4 c0 [[color(0)]];float4 c1 [[color(1)]];float4 c2 [[color(2)]];float4 c3 [[color(3)]];float4 c4 [[color(4)]];};
 fragment Targets scene_pixel(BaseOut i [[stage_in]],constant PixelUniform& u [[buffer(0)]],texture2d<float> t0 [[texture(0)]],texture2d<float> t1 [[texture(1)]],texture2d<float> t2 [[texture(2)]],texture2d<float> t3 [[texture(3)]],texture2d<float> t4 [[texture(4)]],sampler s [[sampler(0)]]){
  float4 v[16]={},o[5]={},samples[5]={},coords[5]={};v[0]=i.normal0;v[1]=i.normal1;v[2]=i.color;v[3]=float4(i.uv,0,0);basepass_fragment(v,u.cb0,u.cb2,t0,t1,t2,t3,t4,s,o,samples,coords);return {o[0],o[1],o[2],o[3],o[4]};
 }
 )MSL";
 NSError*error=nil;auto options=[MTLCompileOptions new];options.mathMode=MTLMathModeSafe;options.mathFloatingPointFunctions=MTLMathFloatingPointFunctionsPrecise;
 auto lib=[device newLibraryWithSource:[NSString stringWithUTF8String:code.c_str()] options:options error:&error];if(!lib)throw std::runtime_error([[error localizedDescription]UTF8String]);
 auto cp=[device newComputePipelineStateWithFunction:[lib newFunctionWithName:@"probe_pixel"] error:&error];if(!cp)throw std::runtime_error([[error localizedDescription]UTF8String]);
 auto desc=[MTLRenderPipelineDescriptor new];desc.vertexFunction=[lib newFunctionWithName:@"scene_vertex"];desc.fragmentFunction=[lib newFunctionWithName:@"scene_pixel"];for(int i=0;i<5;++i)desc.colorAttachments[i].pixelFormat=MTLPixelFormatRGBA32Float;desc.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
 auto rp=[device newRenderPipelineStateWithDescriptor:desc error:&error];if(!rp)throw std::runtime_error([[error localizedDescription]UTF8String]);
 auto dd=[MTLDepthStencilDescriptor new];dd.depthCompareFunction=MTLCompareFunctionLess;dd.depthWriteEnabled=YES;auto ds=[device newDepthStencilStateWithDescriptor:dd];
 constexpr size_t width=1280,height=720;auto td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float width:width height:height mipmapped:NO];td.usage=MTLTextureUsageRenderTarget;td.storageMode=MTLStorageModeShared;NSMutableArray<id<MTLTexture>>*colors=[NSMutableArray array];for(int i=0;i<5;++i){auto tex=[device newTextureWithDescriptor:td];require(tex!=nil,"basepass float target");[colors addObject:tex];}
 auto dt=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:width height:height mipmapped:NO];dt.usage=MTLTextureUsageRenderTarget;dt.storageMode=MTLStorageModePrivate;auto depth=[device newTextureWithDescriptor:dt];require(colors.count==5&&depth&&ds,"RSM draw targets");
 auto dot=[](const ModelVector&a,const ModelVector&b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
 SceneTransform t;t.location=camera.position;t.rotation=camera.rotation;auto rot=scene_matrix(t);ModelVector f{rot[0],rot[1],rot[2]},r{rot[4],rot[5],rot[6]},u{rot[8],rot[9],rot[10]};
 float scale=1/std::tan(camera.fov*float(std::numbers::pi/360.0)),aspect=float(width)/height,near=1.f,far=100000.f,dz=far/(far-near);SceneMatrix authored{};
 for(size_t j=0;j<3;++j){authored[j*4]=r[j]*scale;authored[j*4+1]=u[j]*scale*aspect;authored[j*4+2]=f[j]*dz;authored[j*4+3]=f[j];}
 authored[12]=-dot(r,camera.position)*scale;authored[13]=-dot(u,camera.position)*scale*aspect;authored[14]=-dot(f,camera.position)*dz-near*dz;authored[15]=-dot(f,camera.position);
 ModelVector lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};for(auto&d:draws)for(auto p:meshes.meshes.at(d.mesh).positions){auto w=scene_point(p,d.world);ModelVector a{dot(r,w),dot(u,w),dot(f,w)};for(size_t j=0;j<3;++j){lo[j]=std::min(lo[j],a[j]);hi[j]=std::max(hi[j],a[j]);}}
 float halfY=std::max(1.f,std::max((hi[1]-lo[1])*.58f,(hi[0]-lo[0])*.58f/aspect)),halfX=halfY*aspect,range=std::max(1.f,(hi[2]-lo[2])*1.1f);
 SceneMatrix inspection{};for(size_t j=0;j<3;++j){inspection[j*4]=r[j]/halfX;inspection[j*4+1]=u[j]/halfY;inspection[j*4+2]=f[j]/range;}inspection[12]=-(lo[0]+hi[0])/(2*halfX);inspection[13]=-(lo[1]+hi[1])/(2*halfY);inspection[14]=-(lo[2]-.04f*range)/range;inspection[15]=1;
 NSMutableDictionary<NSNumber*,id<MTLBuffer>>*inputs=[NSMutableDictionary dictionary],*indices=[NSMutableDictionary dictionary];std::vector<std::array<ShaderFloat4,4>> probes;size_t triangles=0;
 for(auto&d:draws){auto&m=meshes.meshes.at(d.mesh);auto uniform=actual_vertex_uniforms(d.world,authored,camera.position,vs);std::vector<ShaderRegisterFile> v;
  for(size_t i=0;i<m.positions.size();++i){auto input=actual_vertex_inputs(m,i);v.push_back(input);auto o=execute_vertex_cpu(vs,input,{uniform.cb0.begin(),uniform.cb0.end()},{uniform.cb1.begin(),uniform.cb1.end()});probes.push_back({o[0],o[1],o[2],o[3]});}
  if(!inputs[@(d.mesh)]){inputs[@(d.mesh)]=[device newBufferWithBytes:v.data() length:v.size()*sizeof(ShaderRegisterFile) options:MTLResourceStorageModeShared];indices[@(d.mesh)]=[device newBufferWithBytes:m.indexBytes.data() length:m.indexBytes.size() options:MTLResourceStorageModeShared];}triangles+=d.triangles;}
 require(!probes.empty(),"RSM source probe input");
 auto pb=[device newBufferWithBytes:probes.data() length:probes.size()*sizeof(probes[0]) options:MTLResourceStorageModeShared];auto output=[device newBufferWithLength:probes.size()*sizeof(std::array<ShaderFloat4,15>) options:MTLResourceStorageModeShared];
 auto cb=[queue commandBuffer];auto ce=[cb computeCommandEncoder];[ce setComputePipelineState:cp];[ce setBuffer:pb offset:0 atIndex:0];[ce setBytes:&pu length:sizeof(pu) atIndex:1];[ce setBuffer:output offset:0 atIndex:2];for(int i=0;i<5;++i)[ce setTexture:gpuTextures[i] atIndex:i];[ce setSamplerState:sampler atIndex:0];[ce dispatchThreads:MTLSizeMake(probes.size(),1,1) threadsPerThreadgroup:MTLSizeMake(std::min<size_t>(cp.maxTotalThreadsPerThreadgroup,probes.size()),1,1)];[ce endEncoding];[cb commit];[cb waitUntilCompleted];require(cb.status==MTLCommandBufferStatusCompleted,"RSM pixel compute execution");
 auto o=(const std::array<ShaderFloat4,15>*)output.contents;std::cout.precision(9);
 for(size_t j=0;j<probes.size();++j){std::cout<<"C "<<j;for(auto&v:probes[j])for(auto x:v)std::cout<<" "<<x;for(auto&v:o[j])for(auto x:v){require(std::isfinite(x),"RSM nonfinite output");std::cout<<" "<<x;}std::cout<<"\n";}
 for(bool fit:{false,true}){
  auto pass=[MTLRenderPassDescriptor renderPassDescriptor];for(int i=0;i<5;++i){pass.colorAttachments[i].texture=colors[i];pass.colorAttachments[i].loadAction=MTLLoadActionClear;pass.colorAttachments[i].storeAction=MTLStoreActionStore;pass.colorAttachments[i].clearColor=MTLClearColorMake(-10,-10,-10,-10);}pass.depthAttachment.texture=depth;pass.depthAttachment.loadAction=MTLLoadActionClear;pass.depthAttachment.storeAction=MTLStoreActionDontCare;pass.depthAttachment.clearDepth=1;
  auto command=[queue commandBuffer];auto e=[command renderCommandEncoderWithDescriptor:pass];[e setRenderPipelineState:rp];[e setDepthStencilState:ds];[e setCullMode:MTLCullModeNone];[e setFragmentBytes:&pu length:sizeof(pu) atIndex:0];for(int i=0;i<5;++i)[e setFragmentTexture:gpuTextures[i] atIndex:i];[e setFragmentSamplerState:sampler atIndex:0];
  for(auto&d:draws){auto uniform=actual_vertex_uniforms(d.world,fit?inspection:authored,camera.position,vs);[e setVertexBuffer:inputs[@(d.mesh)] offset:0 atIndex:0];[e setVertexBytes:&uniform length:sizeof(uniform) atIndex:1];[e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:size_t(d.triangles)*3 indexType:MTLIndexTypeUInt16 indexBuffer:indices[@(d.mesh)] indexBufferOffset:size_t(d.first)*2];}
  [e endEncoding];[command commit];[command waitUntilCompleted];require(command.status==MTLCommandBufferStatusCompleted,"RSM fragment execution");
  size_t changed=0;for(int rt=0;rt<5;++rt){
   std::vector<float>raw(width*height*4);[colors[rt] getBytes:raw.data() bytesPerRow:width*16 fromRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0];size_t count=0;std::vector<uint8_t>pixels(width*height*4);
   for(size_t j=0;j<raw.size();j+=4){bool filled=raw[j+3]!=-10.f||raw[j]!=-10.f;if(filled)++count;for(size_t k=0;k<3;++k){require(std::isfinite(raw[j+k]),"base-pass nonfinite target");pixels[j+k]=filled?uint8_t(std::round(std::clamp(raw[j+k],0.f,1.f)*255)):35;}pixels[j+3]=255;}
   if(!rt)changed=count;else require(count==changed,"base-pass target coverage mismatch");
   auto provider=CGDataProviderCreateWithData(nullptr,pixels.data(),pixels.size(),nullptr);auto cs=CGColorSpaceCreateDeviceRGB();auto img=CGImageCreate(width,height,8,32,width*4,cs,kCGImageAlphaLast,provider,nullptr,false,kCGRenderingIntentDefault);auto path=std::string(destination)+(fit?"-inspection":"-authored")+"-rt"+std::to_string(rt)+".png";auto writer=CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]],CFSTR("public.png"),1,nullptr);require(img&&writer,"base-pass raw target PNG");CGImageDestinationAddImage(writer,img,nullptr);require(CGImageDestinationFinalize(writer),"base-pass PNG finalize");CFRelease(writer);CGImageRelease(img);CGColorSpaceRelease(cs);CGDataProviderRelease(provider);
  }
  require(changed>0,"RSM diagnostic no rendered pixels");std::cout<<"G "<<(fit?"inspection":"authored")<<" "<<[[device name]UTF8String]<<" draws "<<draws.size()<<" triangles "<<triangles<<" pixels "<<changed<<" GPU_ms "<<(command.GPUEndTime-command.GPUStartTime)*1000<<"\n";
 }
 }
}
}
