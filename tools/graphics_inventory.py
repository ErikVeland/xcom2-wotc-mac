#!/usr/bin/env python3
"""Read-only graphics API inventory of Erik's installed executable.

Only report recognised public API symbol names, not proprietary code or strings.
Static evidence does not establish the active runtime path.
"""
import argparse, hashlib, json, re, subprocess
from pathlib import Path

GROUPS={
 "device_queue":r"^(?:MTLCreateSystemDefaultDevice|newCommandQueue|newCommandQueueWithMaxCommandBufferCount:|commandBuffer|commandBufferWithUnretainedReferences|commit|waitUntilCompleted|waitUntilScheduled|presentDrawable:.*)$",
 "pipeline_shader":r"^(?:newLibraryWith(?:Source|Data|File|URL):.*|newDefaultLibrary.*|newFunctionWithName:.*|newRenderPipelineStateWithDescriptor:.*|newComputePipelineStateWith(?:Function|Descriptor):.*|setRenderPipelineState:|setComputePipelineState:)$",
 "resources_upload":r"^(?:newBufferWith(?:Length|Bytes|BytesNoCopy):.*|newTextureWithDescriptor:.*|replaceRegion:.*|copyFrom(?:Texture|Buffer):.*|synchronizeResource:|generateMipmapsForTexture:|newHeapWithDescriptor:|newSamplerStateWithDescriptor:)$",
 "render_compute":r"^(?:renderCommandEncoderWithDescriptor:|parallelRenderCommandEncoderWithDescriptor:|computeCommandEncoder.*|blitCommandEncoder|draw(?:Indexed)?Primitives:.*|dispatch(?:Threadgroups|Threads):.*|set(?:Vertex|Fragment|Compute)(?:Buffer|Texture|SamplerState|Bytes):.*|set(?:Viewport|ScissorRect|CullMode|DepthStencilState):.*|endEncoding)$",
 "interop":r"^(?:CGL[A-Z][A-Za-z0-9_]+|gl(?:Bind|Draw|Buffer|Tex|Create|Compile|Link|Use|Delete|Map|Get|Framebuffer|Renderbuffer)[A-Z][A-Za-z0-9_]+|D3D11CreateDevice|D3DCompile.*|CAMetalLayer|nextDrawable|CVMetalTextureCacheCreate.*)$",
 "modern_metal":r"^(?:newMTL4CommandQueue.*|newCommandAllocator.*|beginCommandBufferWithAllocator:.*|newCompilerWithDescriptor:.*|setArgumentTable:.*|addResidencySet:|useResidencySet:|MTLFX(?:TemporalScalerDescriptor|SpatialScalerDescriptor|FrameInterpolatorDescriptor)|new(?:TemporalScaler|SpatialScaler|FrameInterpolator)WithDevice:.*)$",
}
def inventory(path:Path):
    raw=path.read_bytes()
    strings={m.group().decode("ascii") for m in re.finditer(rb"[ -~]{3,220}",raw)}
    groups={k:sorted(s for s in strings if re.fullmatch(expr,s)) for k,expr in GROUPS.items()}
    deps=subprocess.run(["otool","-L",str(path)],check=True,capture_output=True,text=True).stdout
    frameworks=sorted(set(re.findall(r"/System/Library/Frameworks/([^/]+)",deps)) & {"Metal.framework","MetalFX.framework","OpenGL.framework","QuartzCore.framework","CoreVideo.framework","IOSurface.framework","GLKit.framework"})
    return {"sha256":hashlib.sha256(raw).hexdigest(),"frameworks":frameworks,"selector_groups":groups,
            "counts":{k:len(v) for k,v in groups.items()},"caveat":"Static public API strings only: no active path or runtime call counts inferred."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("binary",type=Path);p.add_argument("--json",type=Path);a=p.parse_args()
    result=inventory(a.binary); print(json.dumps(result["counts"],indent=2));print("Frameworks:",", ".join(result["frameworks"]))
    if a.json:a.json.write_text(json.dumps(result,indent=2))
