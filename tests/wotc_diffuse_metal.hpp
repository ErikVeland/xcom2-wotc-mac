#pragma once
// Offscreen diagnostic renderer of the verified actual static mesh subset.
// Camera and neutral shading are inspection choices, not game UI/shaders.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <chrono>
#include <unordered_map>
#include "wotc_diffuse_resources.hpp"
#include "wotc_authored_camera.hpp"
namespace xcom_native {
inline void render_diffuse_diagnostic(const StaticScene&scene,const StaticMeshArena& meshes,const DiffuseResources&diffuse,const char* destination,const AuthoredCamera* camera=nullptr){
 @autoreleasepool {
  using clock=std::chrono::steady_clock;auto start=clock::now();
  id<MTLDevice> device=MTLCreateSystemDefaultDevice();require(device!=nil,"Metal device unavailable");
  id<MTLCommandQueue> queue=[device newCommandQueue];require(queue!=nil,"Metal queue unavailable");
  NSString* source=@R"MSL(
#include <metal_stdlib>
using namespace metal;
struct Uniforms { float4 matrix[4]; float4 projection[4]; uint uvStride; uint fullPrecision; };
struct VOut{float4 pos [[position]];float3 world;float2 uv;};
vertex VOut vmain(uint id [[vertex_id]],const device packed_float3 *positions [[buffer(0)]],constant Uniforms& u [[buffer(1)]],const device uchar* stream [[buffer(2)]]){
 float3 p=float3(positions[id]);float4 w=p.x*u.matrix[0]+p.y*u.matrix[1]+p.z*u.matrix[2]+u.matrix[3];
 VOut out; uint at=id*u.uvStride+8; if(u.fullPrecision) {out.uv=float2(*(const device float*)(stream+at),*(const device float*)(stream+at+4));} else {ushort a=ushort(stream[at])|(ushort(stream[at+1])<<8),b=ushort(stream[at+2])|(ushort(stream[at+3])<<8);out.uv=float2(float(as_type<half>(a)),float(as_type<half>(b)));} out.world=w.xyz;out.pos=w.x*u.projection[0]+w.y*u.projection[1]+w.z*u.projection[2]+u.projection[3];return out;
}
fragment float4 fneutral(VOut i [[stage_in]]) {
 float3 n=normalize(cross(dfdx(i.world),dfdy(i.world)));
 float light=0.24+0.72*abs(dot(n,normalize(float3(-0.35,-0.55,0.8))));
 return float4(float3(0.34,0.39,0.42)*light,1);
}
fragment float4 ftextured(VOut i [[stage_in]], texture2d<float> diffuse [[texture(0)]]) {
 constexpr sampler s(coord::normalized,address::repeat,filter::linear);
 float3 n=normalize(cross(dfdx(i.world),dfdy(i.world)));
 float light=0.35+0.65*abs(dot(n,normalize(float3(-0.35,-0.55,0.8))));
 return float4(diffuse.sample(s,i.uv).rgb*light,1);
}
)MSL";
  NSError* error=nil;id<MTLLibrary> library=[device newLibraryWithSource:source options:nil error:&error];if(!library)throw std::runtime_error([[error localizedDescription] UTF8String]);
  auto descriptor=[[MTLRenderPipelineDescriptor alloc] init];descriptor.vertexFunction=[library newFunctionWithName:@"vmain"];descriptor.fragmentFunction=[library newFunctionWithName:@"fneutral"];descriptor.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm_sRGB;descriptor.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
  id<MTLRenderPipelineState> pipeline=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];if(!pipeline)throw std::runtime_error([[error localizedDescription] UTF8String]);
  descriptor.fragmentFunction=[library newFunctionWithName:@"ftextured"];id<MTLRenderPipelineState> textured=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];if(!textured)throw std::runtime_error([[error localizedDescription] UTF8String]);
  require(device.supportsBCTextureCompression,"Metal BC compression unavailable");
  NSMutableDictionary<NSNumber*,id<MTLTexture>>* originalTextures=[NSMutableDictionary dictionary];size_t textureUpload=0;
  for(auto&[r,t]:diffuse.textures){
   auto format=t.blockBytes==8?(t.srgb?MTLPixelFormatBC1_RGBA_sRGB:MTLPixelFormatBC1_RGBA):(t.srgb?MTLPixelFormatBC3_RGBA_sRGB:MTLPixelFormatBC3_RGBA);
   auto td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:t.width height:t.height mipmapped:NO];td.usage=MTLTextureUsageShaderRead;td.storageMode=MTLStorageModeShared;
   id<MTLTexture> tex=[device newTextureWithDescriptor:td];require(tex!=nil,"Metal authentic BC texture allocation");[tex replaceRegion:MTLRegionMake2D(0,0,t.width,t.height) mipmapLevel:0 withBytes:t.data.data() bytesPerRow:((t.width+3)/4)*t.blockBytes];originalTextures[@(r)]=tex;textureUpload+=t.data.size();
  }
  std::map<std::pair<int32_t,int32_t>,int32_t> sectionTextures;for(auto b:diffuse.bindings)sectionTextures[{b.component,b.section}]=b.texture;

  auto depthDescriptor=[[MTLDepthStencilDescriptor alloc]init];depthDescriptor.depthCompareFunction=MTLCompareFunctionLess;depthDescriptor.depthWriteEnabled=YES;
  id<MTLDepthStencilState> depth=[device newDepthStencilStateWithDescriptor:depthDescriptor];require(depth!=nil,"Metal depth state");
  constexpr NSUInteger width=1280,height=720;
  auto colorDesc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm_sRGB width:width height:height mipmapped:NO];colorDesc.usage=MTLTextureUsageRenderTarget;colorDesc.storageMode=MTLStorageModeShared;
  auto depthDesc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:width height:height mipmapped:NO];depthDesc.usage=MTLTextureUsageRenderTarget;depthDesc.storageMode=MTLStorageModePrivate;
  id<MTLTexture> color=[device newTextureWithDescriptor:colorDesc],depthTex=[device newTextureWithDescriptor:depthDesc];require(color&&depthTex,"Metal actual render targets");
  NSMutableDictionary<NSNumber*,id<MTLBuffer>>* positions=[NSMutableDictionary dictionary],*indices=[NSMutableDictionary dictionary],*uvs=[NSMutableDictionary dictionary];
  size_t triangles=0,upload=0;
  for(auto& v:scene.instances){
   auto& m=meshes.meshes.at(v.mesh);NSNumber* key=@(v.mesh);
   if(!positions[key]){positions[key]=[device newBufferWithBytes:m.positionBytes.data() length:m.positionBytes.size() options:MTLResourceStorageModeShared];indices[key]=[device newBufferWithBytes:m.indexBytes.data() length:m.indexBytes.size() options:MTLResourceStorageModeShared];uvs[key]=[device newBufferWithBytes:m.tangentUvBytes.data() length:m.tangentUvBytes.size() options:MTLResourceStorageModeShared];require(positions[key]&&indices[key]&&uvs[key],"Metal actual mesh resource buffer");upload+=m.positionBytes.size()+m.indexBytes.size()+m.tangentUvBytes.size();}
  }
  // Inspection camera based on compact instance bounds; huge skyline
  // meshes outside the explicitly diagnostic diameter cap are withheld
  // from this frame (not a game visibility decision).
  auto dot=[](const ModelVector&a,const ModelVector&b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
  auto norm=[&](ModelVector a){float s=std::sqrt(dot(a,a));for(auto&x:a)x/=s;return a;};
  auto cross=[](ModelVector a,ModelVector b){return ModelVector{a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};};
  ModelVector right=norm({1,1,0}),up=norm({-.4f,.4f,1}),front=norm(cross(right,up));
  std::vector<float> diameters;for(auto&v:scene.instances){auto&m=meshes.meshes.at(v.mesh);auto e=m.extent;auto a=scene_point({-e[0],-e[1],-e[2]},v.world),b=scene_point(e,v.world);float d=0;for(size_t j=0;j<3;++j)d+=(a[j]-b[j])*(a[j]-b[j]);diameters.push_back(std::sqrt(d));}
  auto sort=diameters;std::sort(sort.begin(),sort.end());float median=std::max(1.f,sort[sort.size()/2]),cap=median*5,drawCap=median*50;
  float xlo=INFINITY,xhi=-INFINITY,ylo=INFINITY,yhi=-INFINITY,zlo=INFINITY,zhi=-INFINITY;
  for(size_t j=0;j<scene.instances.size();++j){auto&v=scene.instances[j];if(diameters[j]>drawCap)continue;for(auto p:meshes.meshes.at(v.mesh).positions){auto w=scene_point(p,v.world);float x=dot(right,w),y=dot(up,w),z=dot(front,w);zlo=std::min(zlo,z);zhi=std::max(zhi,z);if(diameters[j]<=cap){xlo=std::min(xlo,x);xhi=std::max(xhi,x);ylo=std::min(ylo,y);yhi=std::max(yhi,y);}}}
  require(std::isfinite(xlo)&&xhi>xlo&&yhi>ylo&&zhi>zlo,"Metal diagnostic frame fit");
  float cx=(xlo+xhi)*.5f,cy=(ylo+yhi)*.5f,halfy=std::max((yhi-ylo)*.56f,(xhi-xlo)*.56f/(float(width)/height)),halfx=halfy*float(width)/height,zr=(zhi-zlo)*1.02f;
  SceneMatrix projection{};for(size_t j=0;j<3;++j){projection[4*j]=right[j]/halfx;projection[4*j+1]=up[j]/halfy;projection[4*j+2]=-front[j]/zr;}projection[12]=-cx/halfx;projection[13]=-cy/halfy;projection[14]=(zhi+.01f*zr)/zr;projection[15]=1;
  if(camera){
   SceneTransform t;t.location=camera->position;t.rotation=camera->rotation;auto rot=scene_matrix(t);
   ModelVector f{rot[0],rot[1],rot[2]},r{rot[4],rot[5],rot[6]},u{rot[8],rot[9],rot[10]};
   auto angle=camera->fov*float(std::numbers::pi/360.0);float scale=1/std::tan(angle),aspect=float(width)/height;float near=1.f,far=100000.f,depthScale=far/(far-near);
   projection={};for(size_t j=0;j<3;++j){projection[4*j]=r[j]*scale;projection[4*j+1]=u[j]*scale*aspect;projection[4*j+2]=f[j]*depthScale;projection[4*j+3]=f[j];}
   projection[12]=-dot(r,camera->position)*scale;projection[13]=-dot(u,camera->position)*scale*aspect;projection[14]=-dot(f,camera->position)*depthScale-near*depthScale;projection[15]=-dot(f,camera->position);
  }
  auto pass=[MTLRenderPassDescriptor renderPassDescriptor];pass.colorAttachments[0].texture=color;pass.colorAttachments[0].loadAction=MTLLoadActionClear;pass.colorAttachments[0].storeAction=MTLStoreActionStore;pass.colorAttachments[0].clearColor=MTLClearColorMake(.025,.035,.045,1);pass.depthAttachment.texture=depthTex;pass.depthAttachment.loadAction=MTLLoadActionClear;pass.depthAttachment.storeAction=MTLStoreActionDontCare;pass.depthAttachment.clearDepth=1;
  auto cb=[queue commandBuffer];auto encoder=[cb renderCommandEncoderWithDescriptor:pass];require(encoder!=nil,"Metal actual scene encoder");[encoder setRenderPipelineState:pipeline];[encoder setDepthStencilState:depth];[encoder setCullMode:MTLCullModeNone];
  struct Uniforms{SceneMatrix world,project;uint32_t uvStride,fullPrecision;};
  size_t drawCount=0,texturedCount=0,texturedTriangles=0;for(size_t j=0;j<scene.instances.size();++j){auto&v=scene.instances[j];if(diameters[j]>drawCap)continue;auto&m=meshes.meshes.at(v.mesh);triangles+=m.indices.size()/3;NSNumber* key=@(v.mesh);Uniforms u{v.world,projection,m.uvStride,m.fullPrecision};[encoder setVertexBuffer:positions[key] offset:0 atIndex:0];[encoder setVertexBytes:&u length:sizeof(u) atIndex:1];[encoder setVertexBuffer:uvs[key] offset:0 atIndex:2];
   for(size_t k=0;k<m.sections.size();++k){auto sec=m.sections[k];int32_t t=sectionTextures.at({v.component,int32_t(k)});id<MTLTexture> original=(t>0?originalTextures[@(t)]:nil);
    if(original){[encoder setRenderPipelineState:textured];[encoder setFragmentTexture:original atIndex:0];++texturedCount;texturedTriangles+=sec.triangles;}
    else [encoder setRenderPipelineState:pipeline];
    [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:size_t(sec.triangles)*3 indexType:MTLIndexTypeUInt16 indexBuffer:indices[key] indexBufferOffset:size_t(sec.first)*2];++drawCount;
   }}
  [encoder endEncoding];[cb commit];[cb waitUntilCompleted];require(cb.status==MTLCommandBufferStatusCompleted,"Metal render did not complete");
  std::vector<uint8_t> pixels(width*height*4);[color getBytes:pixels.data() bytesPerRow:width*4 fromRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0];
  size_t changed=0;for(size_t j=0;j<pixels.size();j+=4)if(pixels[j]!=pixels[0]||pixels[j+1]!=pixels[1]||pixels[j+2]!=pixels[2])++changed;require(changed>width*height/100&&texturedCount>0,"Metal frame did not contain actual geometry/texture draws");
  // Convert BGRA to RGBA, retain native rendered bytes only in scratch PNG.
  for(size_t j=0;j<pixels.size();j+=4)std::swap(pixels[j],pixels[j+2]);
  auto provider=CGDataProviderCreateWithData(nullptr,pixels.data(),pixels.size(),nullptr);auto colorSpace=CGColorSpaceCreateDeviceRGB();
  auto image=CGImageCreate(width,height,8,32,width*4,colorSpace,kCGImageAlphaLast,provider,nullptr,false,kCGRenderingIntentDefault);
  auto url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:destination]];auto writer=CGImageDestinationCreateWithURL((__bridge CFURLRef)url,CFSTR("public.png"),1,nullptr);require(image&&writer,"Metal actual PNG writer");CGImageDestinationAddImage(writer,image,nullptr);require(CGImageDestinationFinalize(writer),"Metal actual PNG finalize");
  CFRelease(writer);CGImageRelease(image);CGColorSpaceRelease(colorSpace);CGDataProviderRelease(provider);
  double elapsed=std::chrono::duration<double,std::milli>(clock::now()-start).count();double gpu=(cb.GPUEndTime-cb.GPUStartTime)*1000.;
  require(gpu>=0&&std::isfinite(gpu),"Metal GPU time witness");
  std::cout<<"G "<<(camera?"authored-key ":"overview ")<<[[device name] UTF8String]<<" "<<width<<"x"<<height<<" draws "<<drawCount<<" texturedSections "<<texturedCount<<" texturedTriangles "<<texturedTriangles<<" textureBytes "<<textureUpload<<" triangles "<<triangles<<" uploadedBytes "<<upload<<" pixels "<<changed<<" GPU_ms "<<gpu<<" total_ms "<<elapsed<<'\n';
 }
}
}
