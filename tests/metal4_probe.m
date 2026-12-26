// Original, offscreen capability/functional smoke test. No game assets or binary modifications.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static void require(BOOL ok, const char *what) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}
int main(void) {
 @autoreleasepool {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    require(device != nil, "Metal device");
    printf("device=%s unified=%d recommended_working_set=%llu\n",
           device.name.UTF8String, device.hasUnifiedMemory, device.recommendedMaxWorkingSetSize);
    printf("metal4=%d spatial=%d temporal=%d interpolation=%d temporal_metal4=%d interpolation_metal4=%d ray_tracing=%d\n",
           [device supportsFamily:MTLGPUFamilyMetal4],
           [MTLFXSpatialScalerDescriptor supportsDevice:device],
           [MTLFXTemporalScalerDescriptor supportsDevice:device],
           [MTLFXFrameInterpolatorDescriptor supportsDevice:device],
           [MTLFXTemporalScalerDescriptor supportsMetal4FX:device],
           [MTLFXFrameInterpolatorDescriptor supportsMetal4FX:device], device.supportsRaytracing);
    if (![device supportsFamily:MTLGPUFamilyMetal4] || ![MTLFXSpatialScalerDescriptor supportsMetal4FX:device]) {
        puts("SKIP Metal4 spatial smoke; unsupported hardware"); return 0;
    }
    const NSUInteger w=320,h=180,W=640,H=360;
    id<MTL4Compiler> compiler = [device newCompilerWithDescriptor:[MTL4CompilerDescriptor new] error:NULL];
    id<MTL4CommandQueue> queue = [device newMTL4CommandQueue];
    id<MTL4CommandAllocator> allocator = [device newCommandAllocator];
    id<MTL4CommandBuffer> command = [device newCommandBuffer];
    require(compiler && queue && allocator && command, "Metal4 compiler/queue/allocator/command buffer");
    MTLFXSpatialScalerDescriptor *desc=[MTLFXSpatialScalerDescriptor new];
    desc.inputWidth=w; desc.inputHeight=h; desc.outputWidth=W; desc.outputHeight=H;
    desc.colorTextureFormat=MTLPixelFormatRGBA8Unorm; desc.outputTextureFormat=MTLPixelFormatRGBA8Unorm;
    desc.colorProcessingMode=MTLFXSpatialScalerColorProcessingModeLinear;
    id<MTL4FXSpatialScaler> scaler=[desc newSpatialScalerWithDevice:device compiler:compiler];
    require(scaler != nil, "Metal4 spatial scaler");
    MTLTextureDescriptor *inputDesc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:desc.colorTextureFormat width:w height:h mipmapped:NO];
    inputDesc.storageMode=MTLStorageModeShared; inputDesc.usage=scaler.colorTextureUsage | MTLTextureUsageShaderRead;
    MTLTextureDescriptor *outDesc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:desc.outputTextureFormat width:W height:H mipmapped:NO];
    outDesc.storageMode=MTLStorageModePrivate; outDesc.usage=scaler.outputTextureUsage;
    id<MTLTexture> input=[device newTextureWithDescriptor:inputDesc], output=[device newTextureWithDescriptor:outDesc];
    require(input && output, "spatial textures");
    unsigned char *pixels=calloc(w*h,4); require(pixels!=NULL,"pixel storage");
    for (NSUInteger i=0;i<w*h;i++){pixels[i*4]=48;pixels[i*4+1]=112;pixels[i*4+2]=192;pixels[i*4+3]=255;}
    [input replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:pixels bytesPerRow:w*4]; free(pixels);
    NSError *err=nil;
    id<MTLResidencySet> residency=[device newResidencySetWithDescriptor:[MTLResidencySetDescriptor new] error:&err];
    require(residency != nil, "residency set");
    [residency addAllocation:input]; [residency addAllocation:output]; [residency commit];
    [queue addResidencySet:residency];
    scaler.inputContentWidth=w; scaler.inputContentHeight=h; scaler.colorTexture=input; scaler.outputTexture=output;
    id<MTLSharedEvent> event=[device newSharedEvent]; require(event != nil,"shared event");
    [command beginCommandBufferWithAllocator:allocator]; [scaler encodeToCommandBuffer:command]; [command endCommandBuffer];
    id<MTL4CommandBuffer> list[]={command}; [queue commit:list count:1]; [queue signalEvent:event value:1];
    require([event waitUntilSignaledValue:1 timeoutMS:20000],"Metal4 GPU completion");
    // Readback on a conventional queue, after the Metal4 shared event is complete.
    id<MTLCommandQueue> readQueue=[device newCommandQueue]; id<MTLCommandBuffer> rb=[readQueue commandBuffer];
    id<MTLBuffer> readback=[device newBufferWithLength:W*H*4 options:MTLResourceStorageModeShared];
    id<MTLBlitCommandEncoder> blit=[rb blitCommandEncoder];
    [blit copyFromTexture:output sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
               sourceSize:MTLSizeMake(W,H,1) toBuffer:readback destinationOffset:0
    destinationBytesPerRow:W*4 destinationBytesPerImage:W*H*4];
    [blit endEncoding]; [rb commit]; [rb waitUntilCompleted];
    require(rb.status==MTLCommandBufferStatusCompleted, "GPU readback");
    unsigned char *p=readback.contents; NSUInteger failures=0;
    for(NSUInteger i=0;i<W*H;i++) if(abs(p[4*i]-48)>3 || abs(p[4*i+1]-112)>3 || abs(p[4*i+2]-192)>3 || abs(p[4*i+3]-255)>3)failures++;
    printf("Metal4 spatial %lux%lu -> %lux%lu; %lu mismatched pixels / %lu\n",(unsigned long)w,(unsigned long)h,(unsigned long)W,(unsigned long)H,(unsigned long)failures,(unsigned long)(W*H));
    require(failures==0,"constant colour fidelity");
    // Create descriptors for real temporal rendering; no false motion vectors or fake game integration.
    MTLFXTemporalScalerDescriptor *td=[MTLFXTemporalScalerDescriptor new];
    td.inputWidth=w;td.inputHeight=h;td.outputWidth=W;td.outputHeight=H;
    td.colorTextureFormat=MTLPixelFormatRGBA16Float;td.outputTextureFormat=MTLPixelFormatRGBA16Float;
    td.depthTextureFormat=MTLPixelFormatDepth32Float;td.motionTextureFormat=MTLPixelFormatRG16Float;
    td.inputContentPropertiesEnabled=YES;td.inputContentMinScale=1;td.inputContentMaxScale=2;
    if([MTLFXTemporalScalerDescriptor supportsMetal4FX:device]) {
        id<MTL4FXTemporalScaler> ts=[td newTemporalScalerWithDevice:device compiler:compiler];
        require(ts != nil,"Metal4 temporal descriptor allocation");
        puts("Metal4 temporal scaler created; actual scene vectors/depth not yet tested");
    }
    puts("PASS"); return 0;
 }
}
