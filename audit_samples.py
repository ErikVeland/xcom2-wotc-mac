#!/usr/bin/env python3
"""Read-only Apple sample call-tree attribution; never reports FPS or CPU utilisation."""
from dataclasses import dataclass, field
from pathlib import Path
import argparse, collections, hashlib, json, re

LINE=re.compile(r'^([ +!|:]+)(\d+) (.*)$')
MARKERS={
 'gl_bridge': re.compile(r'\(in AppleMetalOpenGLRenderer\)'),
 'gl_api': re.compile(r'\(in (?:GLEngine|AppleMetalOpenGLRenderer|libGL\.dylib)\)'),
 'draw': re.compile(r'\b(?:glDraw\w*|gleDoDrawDispatch\w*)\b'),
 'pipeline': re.compile(r'buildPipelineState|getRenderPipelineStateFromKey|newRenderPipelineStateWithDescriptor|createRenderPipeline_impl'),
 'shader_compile': re.compile(r'compileFunction_Impl|compileFunctionRequest|AGX::Compiler::compileProgram|MTLCompilerScheduler::buildRequest'),
 'texture_upload': re.compile(r'gldModifyTexSubImage|GLDTextureRec::uploadTextureLevel|\bglTex(?:Sub)?Image\w*\b'),
 'present_api': re.compile(r'\b(?:glSwap_\w*|CGLFlushDrawable|presentDrawable\w*)\b'),
 'wait_like': re.compile(r'__DISPATCH_WAIT_FOR_QUEUE__|_dispatch_sync_f_slow|_dispatch_kq_poll|semaphore_wait|_dispatch_sema4_wait|mach_msg|pthread_cond_wait|__ulock_wait|nanosleep|usleep'),
}
@dataclass
class Node:
    depth:int
    count:int
    label:str
    children:list=field(default_factory=list)

def parse(text):
    lines=text.splitlines()
    anchors=[i for i,l in enumerate(lines) if l=='Call graph:']
    if len(anchors)!=1: raise ValueError('missing or ambiguous call graph')
    roots=[]; stack=[]; ended=False
    for line in lines[anchors[0]+1:]:
        if line.startswith(('Total number','Sort by','Binary Images:')):
            ended=True; break
        if not line.strip():continue
        m=LINE.fullmatch(line)
        if not m:raise ValueError('unrecognized call-tree line')
        n=Node(len(m[1]),int(m[2]),m[3])
        if n.count<=0:raise ValueError('invalid sample count')
        while stack and stack[-1].depth>=n.depth:stack.pop()
        if stack:stack[-1].children.append(n)
        elif n.depth!=4 or not n.label.startswith('Thread_'):raise ValueError('non-thread root')
        else:roots.append(n)
        stack.append(n)
    if not ended or not roots:raise ValueError('empty or unterminated call graph')
    return roots

def kind(root):
    if 'DispatchQueue_' in root.label and 'OpenGLMT' in root.label:return 'OpenGLMT'
    if root.label.endswith(': WinMain'):return 'WinMain'
    if root.label.endswith(': Feral3DWarmer'):return 'Feral3DWarmer'
    if 'com.apple.main-thread' in root.label:return 'AppKitMain'
    return 'Other'

def analyze(roots):
    by=collections.defaultdict(collections.Counter)
    def visit(n,flags,bucket):
        children=sum(x.count for x in n.children)
        if children>n.count:raise ValueError('overcount in call tree')
        flags=flags|{k for k,p in MARKERS.items() if p.search(n.label)}
        # Node-exclusive count: each weighted stack observation is assigned exactly once,
        # regardless of how many matching ancestors there are.
        own=n.count-children
        if own:
            bucket['stack_samples']+=own
            bucket.update({k:own for k in flags})
            if 'shader_compile' in flags and 'wait_like' in flags:bucket['compile_wait_like']+=own
            if 'pipeline' in flags and 'gl_bridge' in flags:bucket['gl_bridge_pipeline']+=own
        for child in n.children:visit(child,flags,bucket)
    for root in roots:
        k=kind(root); visit(root,set(),by[k])
    expect=sum(root.count for root in roots)
    if sum(x['stack_samples'] for x in by.values())!=expect:raise ValueError('count conservation failed')
    total=collections.Counter()
    for bucket in by.values():total.update(bucket)
    return {'total':dict(total),'by_thread_label':{k:dict(v) for k,v in sorted(by.items())}}

def actual(root):
    result={}
    if root.is_symlink() or not root.is_dir():raise ValueError('not a saved profile root')
    for d in sorted(root.iterdir()):
        if d.is_symlink() or not d.is_dir():continue
        manifest=d/'profiles.jsonl'
        if manifest.is_symlink() or not manifest.is_file():continue
        runs=[]
        for line in manifest.read_text(encoding='utf8').splitlines():
            row=json.loads(line)
            if row.get('state')!='captured':continue
            name=row.get('report')
            if not isinstance(name,str) or re.fullmatch(r'sample-\d+s\.txt',name) is None:raise ValueError('bad report basename')
            file=d/name
            if file.is_symlink() or not file.is_file() or file.stat().st_size>32*1024*1024:raise ValueError('invalid saved report')
            data=file.read_bytes()
            if b'X86-64 (translated)' not in data or b'Process:         XCOM 2 WotC' not in data:raise ValueError('not exact translated game report')
            a=analyze(parse(data.decode('utf8',errors='strict')))
            a.update({'observed_seconds':row.get('observedSeconds'),'requested_seconds':row.get('at'),'report_sha256':hashlib.sha256(data).hexdigest()})
            runs.append(a)
        if runs:result[d.name]=runs
    return {'profiles':result,'caveats':['Counts are weighted stack observations, not actual elapsed time, GPU utilisation, FPS, or unique frames.','Categories can overlap, but no single category double-counts ancestors or recursion.','Fixed-time snapshots are not phase-locked, and later screenshots/logs were not bound to precise interactive state.','Render pipeline/compile wait observations are concrete CPU stack evidence only; a representative Metal/System trace and actual present timestamps remain necessary.']}
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('profiles',type=Path);a=ap.parse_args()
    print(json.dumps(actual(a.profiles),indent=2,sort_keys=True))
if __name__=='__main__':main()
