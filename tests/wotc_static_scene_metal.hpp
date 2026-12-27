#pragma once
// Offscreen diagnostic renderer of the verified actual static mesh subset.
// Camera and neutral shading are inspection choices, not game UI/shaders.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <chrono>
#include <unordered_map>
#include "wotc_static_scene.hpp"
namespace xcom_native {
inline void render_static_diagnostic(const StaticScene&scene,const StaticMeshArena& meshes,const char* destination){
 @autoreleasepool {
  using clock=std::chrono::steady_clock;auto start=clock::now();
  id<MTLDevice> device=MTLCreateSystemDefaultDevice();require(device!=nil,"Metal device unavailable");
  id<MTLCommandQueue> queue=[device newCommandQueue];require(queue!=nil,"Metal queue unavailable");
  NSString* source=@R"MSL(
#include <metal_stdlib>
using namespace metal;
struct Uniforms { float4 matrix[4]; float4 projection[4]; };
struct VOut{float4 pos [[position]];float3 world;};
vertex VOut vmain(uint id [[vertex_id]],const device packed_float3 *positions [[buffer(0)]],constant Uniforms& u [[buffer(1)]]){
 float3 p=float3(positions[id]);float4 w=p.x*u.matrix[0]+p.y*u.matrix[1]+p.z*u.matrix[2]+u.matrix[3];
 VOut out;out.world=w.xyz;out.pos=w.x*u.projection[0]+w.y*u.projection[1]+w.z*u.projection[2]+u.projection[3];return out;
}
fragment float4 fmain(VOut i [[stage_in]]) {
 float3 n=normalize(cross(dfdx(i.world),dfdy(i.world)));
 float light=0.24+0.72*abs(dot(n,normalize(float3(-0.35,-0.55,0.8))));
 return float4(float3(0.70,0.76,0.79)*light,1);
}
)MSL";
  NSError* error=nil;id<MTLLibrary> library=[device newLibraryWithSource:source options:nil error:&error];if(!library)throw std::runtime_error([[error localizedDescription] UTF8String]);
  auto descriptor=[[MTLRenderPipelineDescriptor alloc] init];descriptor.vertexFunction=[library newFunctionWithName:@"vmain"];descriptor.fragmentFunction=[library newFunctionWithName:@"fmain"];descriptor.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;descriptor.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
  id<MTLRenderPipelineState> pipeline=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];if(!pipeline)throw std::runtime_error([[error localizedDescription] UTF8String]);
  auto depthDescriptor=[[MTLDepthStencilDescriptor alloc]init];depthDescriptor.depthCompareFunction=MTLCompareFunctionLess;depthDescriptor.depthWriteEnabled=YES;
  id<MTLDepthStencilState> depth=[device newDepthStencilStateWithDescriptor:depthDescriptor];require(depth!=nil,"Metal depth state");
  constexpr NSUInteger width=1280,height=720;
  auto colorDesc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];colorDesc.usage=MTLTextureUsageRenderTarget;colorDesc.storageMode=MTLStorageModeShared;
  auto depthDesc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:width height:height mipmapped:NO];depthDesc.usage=MTLTextureUsageRenderTarget;depthDesc.storageMode=MTLStorageModePrivate;
  id<MTLTexture> color=[device newTextureWithDescriptor:colorDesc],depthTex=[device newTextureWithDescriptor:depthDesc];require(color&&depthTex,"Metal actual render targets");
  NSMutableDictionary<NSNumber*,id<MTLBuffer>>* positions=[NSMutableDictionary dictionary],*indices=[NSMutableDictionary dictionary];
  size_t triangles=0,upload=0;
  for(auto& v:scene.instances){
   auto& m=meshes.meshes.at(v.mesh);NSNumber* key=@(v.mesh);
   if(!positions[key]){positions[key]=[device newBufferWithBytes:m.positionBytes.data() length:m.positionBytes.size() options:MTLResourceStorageModeShared];indices[key]=[device newBufferWithBytes:m.indexBytes.data() length:m.indexBytes.size() options:MTLResourceStorageModeShared];require(positions[key]&&indices[key],"Metal actual mesh resource buffer");upload+=m.positionBytes.size()+m.indexBytes.size();}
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
  auto pass=[MTLRenderPassDescriptor renderPassDescriptor];pass.colorAttachments[0].texture=color;pass.colorAttachments[0].loadAction=MTLLoadActionClear;pass.colorAttachments[0].storeAction=MTLStoreActionStore;pass.colorAttachments[0].clearColor=MTLClearColorMake(.025,.035,.045,1);pass.depthAttachment.texture=depthTex;pass.depthAttachment.loadAction=MTLLoadActionClear;pass.depthAttachment.storeAction=MTLStoreActionDontCare;pass.depthAttachment.clearDepth=1;
  auto cb=[queue commandBuffer];auto encoder=[cb renderCommandEncoderWithDescriptor:pass];require(encoder!=nil,"Metal actual scene encoder");[encoder setRenderPipelineState:pipeline];[encoder setDepthStencilState:depth];[encoder setCullMode:MTLCullModeNone];
  struct Uniforms{SceneMatrix world,project;};
  size_t drawCount=0;for(size_t j=0;j<scene.instances.size();++j){auto&v=scene.instances[j];if(diameters[j]>drawCap)continue;auto&m=meshes.meshes.at(v.mesh);++drawCount;triangles+=m.indices.size()/3;NSNumber* key=@(v.mesh);Uniforms u{v.world,projection};[encoder setVertexBuffer:positions[key] offset:0 atIndex:0];[encoder setVertexBytes:&u length:sizeof(u) atIndex:1];[encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:m.indices.size() indexType:MTLIndexTypeUInt16 indexBuffer:indices[key] indexBufferOffset:0];}
  [encoder endEncoding];[cb commit];[cb waitUntilCompleted];require(cb.status==MTLCommandBufferStatusCompleted,"Metal render did not complete");
  std::vector<uint8_t> pixels(width*height*4);[color getBytes:pixels.data() bytesPerRow:width*4 fromRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0];
  size_t changed=0;for(size_t j=0;j<pixels.size();j+=4)if(pixels[j]>20||pixels[j+1]>20||pixels[j+2]>20)++changed;require(changed>width*height/100,"Metal frame did not contain actual geometry");
  // Convert BGRA to RGBA, retain native rendered bytes only in scratch PNG.
  for(size_t j=0;j<pixels.size();j+=4)std::swap(pixels[j],pixels[j+2]);
  auto provider=CGDataProviderCreateWithData(nullptr,pixels.data(),pixels.size(),nullptr);auto colorSpace=CGColorSpaceCreateDeviceRGB();
  auto image=CGImageCreate(width,height,8,32,width*4,colorSpace,kCGImageAlphaLast,provider,nullptr,false,kCGRenderingIntentDefault);
  auto url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:destination]];auto writer=CGImageDestinationCreateWithURL((__bridge CFURLRef)url,CFSTR("public.png"),1,nullptr);require(image&&writer,"Metal actual PNG writer");CGImageDestinationAddImage(writer,image,nullptr);require(CGImageDestinationFinalize(writer),"Metal actual PNG finalize");
  CFRelease(writer);CGImageRelease(image);CGColorSpaceRelease(colorSpace);CGDataProviderRelease(provider);
  double elapsed=std::chrono::duration<double,std::milli>(clock::now()-start).count();double gpu=(cb.GPUEndTime-cb.GPUStartTime)*1000.;
  require(gpu>=0&&std::isfinite(gpu),"Metal GPU time witness");
  std::cout<<"G "<<[[device name] UTF8String]<<" "<<width<<"x"<<height<<" draws "<<drawCount<<" inspectionExcluded "<<(scene.instances.size()-drawCount)<<" triangles "<<triangles<<" uploadedBytes "<<upload<<" pixels "<<changed<<" GPU_ms "<<gpu<<" total_ms "<<elapsed<<'\n';
 }
}
}
