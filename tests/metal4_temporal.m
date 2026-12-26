// Original synthetic scene, no game data. Tests actual native rasterisation,
// depth, analytically known motion vectors, temporal upscale and cut reset.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static void require(BOOL ok, const char *what) {
    if (!ok) { fprintf(stderr,"FAIL: %s\n",what); exit(1); }
}
typedef struct { float size[2], center[2], previous[2], jitter[2], halfSize[2], cut, pad; } Frame;
static NSString *shader = @"#include <metal_stdlib>\n"
"using namespace metal;\n"
"struct Frame { float2 size, center, previous, jitter, halfSize; float cut, pad; };\n"
"struct V { float4 position [[position]]; float2 local; float2 motion [[flat]]; uint foreground [[flat]]; float cut [[flat]]; };\n"
"vertex V sceneVertex(uint v [[vertex_id]], uint i [[instance_id]], constant Frame &f [[buffer(0)]]) {\n"
" const float2 corners[6]={float2(-1,-1),float2(1,-1),float2(-1,1),float2(-1,1),float2(1,-1),float2(1,1)};\n"
" float2 c=corners[v]; float2 p=i ? f.center+c*f.halfSize : (c+1)*f.size*.5;\n"
" float2 pixel=p+f.jitter; V o; o.position=float4(pixel.x/f.size.x*2-1,1-pixel.y/f.size.y*2,i?.2:.8,1);\n"
" o.local=p; o.motion=i?f.previous-f.center:float2(0); o.foreground=i; o.cut=f.cut; return o; }\n"
"struct Outputs { half4 color [[color(0)]]; half2 motion [[color(1)]]; };\n"
"fragment Outputs sceneFragment(V in [[stage_in]]) { Outputs o;\n"
" float t=fmod(floor(in.local.x/16)+floor(in.local.y/16),2.0);\n"
" o.color=in.foreground?(in.cut>0?half4(.05,.85,.10,1):half4(.85,.05,.10,1)):half4(.08+.06*t,.13+.06*t,.34+.08*t,1);\n"
" o.motion=half2(in.motion); return o; }\n";

static id<MTLTexture> texture(id<MTLDevice>d, MTLPixelFormat format, NSUInteger w,NSUInteger h, MTLTextureUsage usage) {
    MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:NO];
    td.storageMode=MTLStorageModePrivate; td.usage=usage;
    return [d newTextureWithDescriptor:td];
}
static void submit(id<MTL4CommandQueue> q,id<MTL4CommandBuffer> command,id<MTLSharedEvent> event,uint64_t *value) {
    [command endCommandBuffer]; id<MTL4CommandBuffer> list[]={command}; [q commit:list count:1];
    [q signalEvent:event value:++*value];
    require([event waitUntilSignaledValue:*value timeoutMS:10000],"Metal4 completion");
}
static void copy(id<MTLBlitCommandEncoder>b,id<MTLTexture>t,id<MTLBuffer> dst,NSUInteger bpp) {
    NSUInteger row=t.width*bpp;
    [b copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
          sourceSize:MTLSizeMake(t.width,t.height,1) toBuffer:dst destinationOffset:0
          destinationBytesPerRow:row destinationBytesPerImage:row*t.height];
}
static void near(float actual,float expected,float tolerance,const char*name) {
    if(!isfinite(actual)||fabsf(actual-expected)>tolerance) {
        fprintf(stderr,"FAIL: %s actual %.4f expected %.4f\n",name,actual,expected);exit(1);
    }
}
int main(void) { @autoreleasepool {
    const NSUInteger w=320,h=180,W=640,H=360;
    id<MTLDevice>d=MTLCreateSystemDefaultDevice();
    require(d && [d supportsFamily:MTLGPUFamilyMetal4] && [MTLFXTemporalScalerDescriptor supportsMetal4FX:d],"Metal4 temporal hardware");
    NSError *error=nil;
    id<MTL4Compiler> compiler=[d newCompilerWithDescriptor:[MTL4CompilerDescriptor new] error:&error];
    id<MTLLibrary>lib=[d newLibraryWithSource:shader options:nil error:&error];
    if(!lib)fprintf(stderr,"%s\n",error.localizedDescription.UTF8String);
    require(compiler&&lib,"compile original scene");
    MTL4LibraryFunctionDescriptor *vs=[MTL4LibraryFunctionDescriptor new], *fs=[MTL4LibraryFunctionDescriptor new];
    vs.library=fs.library=lib;vs.name=@"sceneVertex";fs.name=@"sceneFragment";
    MTL4RenderPipelineDescriptor *pd=[MTL4RenderPipelineDescriptor new];
    pd.vertexFunctionDescriptor=vs; pd.fragmentFunctionDescriptor=fs; pd.rasterSampleCount=1;
    pd.colorAttachments[0].pixelFormat=MTLPixelFormatRGBA16Float; pd.colorAttachments[1].pixelFormat=MTLPixelFormatRG16Float;
    id<MTLRenderPipelineState>pso=[compiler newRenderPipelineStateWithDescriptor:pd compilerTaskOptions:nil error:&error];
    if(!pso)fprintf(stderr,"%s\n",error.localizedDescription.UTF8String);
    require(pso,"Metal4 scene pipeline");
    MTLDepthStencilDescriptor *ds=[MTLDepthStencilDescriptor new];ds.depthCompareFunction=MTLCompareFunctionLess;ds.depthWriteEnabled=YES;
    id<MTLDepthStencilState>depthState=[d newDepthStencilStateWithDescriptor:ds];
    MTLFXTemporalScalerDescriptor *td=[MTLFXTemporalScalerDescriptor new];
    td.inputWidth=w;td.inputHeight=h;td.outputWidth=W;td.outputHeight=H;
    td.colorTextureFormat=MTLPixelFormatRGBA16Float;td.outputTextureFormat=MTLPixelFormatRGBA16Float;
    td.depthTextureFormat=MTLPixelFormatDepth32Float;td.motionTextureFormat=MTLPixelFormatRG16Float;
    td.requiresSynchronousInitialization=YES;
    id<MTL4FXTemporalScaler>s=[td newTemporalScalerWithDevice:d compiler:compiler];require(s,"temporal scaler");
    id<MTLTexture>color=texture(d,td.colorTextureFormat,w,h,s.colorTextureUsage|MTLTextureUsageRenderTarget);
    id<MTLTexture>motion=texture(d,td.motionTextureFormat,w,h,s.motionTextureUsage|MTLTextureUsageRenderTarget);
    id<MTLTexture>depth=texture(d,td.depthTextureFormat,w,h,s.depthTextureUsage|MTLTextureUsageRenderTarget);
    id<MTLTexture>output=texture(d,td.outputTextureFormat,W,H,s.outputTextureUsage);
    id<MTLBuffer> uniform=[d newBufferWithLength:sizeof(Frame) options:MTLResourceStorageModeShared];
    id<MTLBuffer> rbMotion=[d newBufferWithLength:w*h*4 options:MTLResourceStorageModeShared];
    id<MTLBuffer> rbDepth=[d newBufferWithLength:w*h*4 options:MTLResourceStorageModeShared];
    id<MTLBuffer> rbOutput=[d newBufferWithLength:W*H*8 options:MTLResourceStorageModeShared];
    require(color&&depth&&motion&&output&&uniform&&rbMotion&&rbDepth&&rbOutput,"textures and buffers");
    id<MTL4CommandQueue>q=[d newMTL4CommandQueue];id<MTL4CommandBuffer>command=[d newCommandBuffer];id<MTL4CommandAllocator>a=[d newCommandAllocator];
    id<MTLSharedEvent>event=[d newSharedEvent];id<MTLCommandQueue>rq=[d newCommandQueue];
    id<MTLResidencySet>resident=[d newResidencySetWithDescriptor:[MTLResidencySetDescriptor new] error:&error];
    require(q&&command&&a&&event&&rq&&resident&&depthState,"queues, allocator, residency and depth state");
    for(id<MTLAllocation>item in @[color,motion,depth,output,uniform]) [resident addAllocation:item];
    [resident commit];[q addResidencySet:resident];
    MTL4ArgumentTableDescriptor *atd=[MTL4ArgumentTableDescriptor new];atd.maxBufferBindCount=1;
    id<MTL4ArgumentTable>at=[d newArgumentTableWithDescriptor:atd error:&error];require(at,"argument table");
    [at setAddress:uniform.gpuAddress atIndex:0];
    s.colorTexture=color;s.depthTexture=depth;s.motionTexture=motion;s.outputTexture=output;
    s.inputContentWidth=w;s.inputContentHeight=h;s.motionVectorScaleX=1;s.motionVectorScaleY=1;s.depthReversed=NO;s.preExposure=1;
    uint64_t value=0;double timings[12]={0};float prevx=64,prevy=65;
    for(int i=0;i<12;i++) {
        BOOL cut=i==10, afterCut=i>=10;
        float x=afterCut?240+5*(i-10):64+5*i,y=afterCut?125+2*(i-10):65+2*i;
        float jx=(i%2?-.25:.25),jy=(i%3-1)/3.0;
        Frame f={{w,h},{x,y},{i==0||cut?x:prevx,i==0||cut?y:prevy},{jx,jy},{28,20},afterCut,0};
        memcpy(uniform.contents,&f,sizeof(f));
        MTL4RenderPassDescriptor *pass=[MTL4RenderPassDescriptor new];
        pass.colorAttachments[0].texture=color;pass.colorAttachments[1].texture=motion;
        for(int j=0;j<2;j++){pass.colorAttachments[j].loadAction=MTLLoadActionClear;pass.colorAttachments[j].storeAction=MTLStoreActionStore;}
        pass.depthAttachment.texture=depth;pass.depthAttachment.clearDepth=1;pass.depthAttachment.loadAction=MTLLoadActionClear;pass.depthAttachment.storeAction=MTLStoreActionStore;
        CFAbsoluteTime start=CFAbsoluteTimeGetCurrent();
        [command beginCommandBufferWithAllocator:a];
        id<MTL4RenderCommandEncoder> r=[command renderCommandEncoderWithDescriptor:pass]; require(r,"render encoder");
        [r setRenderPipelineState:pso];[r setDepthStencilState:depthState];[r setArgumentTable:at atStages:MTLRenderStageVertex];
        [r drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6 instanceCount:2];[r endEncoding];
        submit(q,command,event,&value);[a reset];
        s.jitterOffsetX=jx;s.jitterOffsetY=jy;s.reset=i==0||cut;
        [command beginCommandBufferWithAllocator:a];[s encodeToCommandBuffer:command];submit(q,command,event,&value);[a reset];
        timings[i]=(CFAbsoluteTimeGetCurrent()-start)*1000;
        id<MTLCommandBuffer>rb=[rq commandBuffer];id<MTLBlitCommandEncoder>b=[rb blitCommandEncoder];
        copy(b,motion,rbMotion,4);copy(b,depth,rbDepth,4);copy(b,output,rbOutput,8);
        [b endEncoding];[rb commit];[rb waitUntilCompleted];require(rb.status==MTLCommandBufferStatusCompleted,"readback");
        _Float16 *m=rbMotion.contents,*o=rbOutput.contents;float *z=rbDepth.contents;
        NSUInteger k=(NSUInteger)y*w+(NSUInteger)x;
        near(m[2*k],f.previous[0]-x,.01,"object motion x");near(m[2*k+1],f.previous[1]-y,.01,"object motion y");
        near(z[k],.2,.001,"foreground depth");near(z[10*w+10],.8,.001,"background depth");
        near(m[2*(10*w+10)],0,.01,"background stationary");
        NSUInteger p=4*((NSUInteger)(2*y)*W+(NSUInteger)(2*x));
        near(o[p],afterCut?.05:.85,.13,"temporal foreground red");
        near(o[p+1],afterCut?.85:.05,.13,"temporal foreground green");
        NSUInteger bg=4*(20*W+20);near(o[bg+2],.34,.14,"temporal background blue");
        if(cut){
            NSUInteger old=4*((NSUInteger)(2*prevy)*W+(NSUInteger)(2*prevx));
            require(o[old]<.28&&o[old+1]<.32&&o[old+2]>.22,"cut reset removes old object");
        }
        // Full output must be finite, not only the reference samples.
        for(NSUInteger j=0;j<W*H*4;j++)require(isfinite((float)o[j]),"finite temporal output");
        printf("frame=%d center=(%.0f,%.0f) motion=(%.0f,%.0f) depth=%.2f reset_requested=%d serial_render+scale_wait_ms=%.3f\n",i,x,y,(float)m[2*k],(float)m[2*k+1],z[k],i==0||cut,timings[i]);
        prevx=x;prevy=y;
    }
    puts("PASS 12 Metal4 geometry/depth/motion/temporal frames incl. reset; real GPU output, no game benchmark");
    return 0;
} }
