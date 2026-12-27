#!/usr/bin/env python3
"""Compute frame distributions from explicitly identified actual frame present events."""
import argparse,csv,json,math,statistics
from pathlib import Path

KEYS=('present_ns','gpu_frame_ns','render_cpu_ns')
def percentile(values,p):
    return sorted(values)[math.ceil(len(values)*p)-1]
def distribution(values):
    if not values:return None
    ms=[x/1_000_000 for x in values]
    return {'samples':len(ms),'mean_ms':statistics.mean(ms),'p50_ms':percentile(ms,.5),
            'p95_ms':percentile(ms,.95),'p99_ms':percentile(ms,.99),'maximum_ms':max(ms)}
def read(rows):
    if not rows.fieldnames or tuple(rows.fieldnames)!=KEYS:raise ValueError('expected exact schema present_ns,gpu_frame_ns,render_cpu_ns')
    out=[]
    for row in rows:
        if set(row)!=set(KEYS) or None in row.values():raise ValueError('malformed row')
        vals=[]
        for k in KEYS:
            raw=row[k]
            if raw=='' and k!='present_ns':vals.append(None);continue
            if not raw.isascii() or not raw.isdigit() or len(raw)>20:raise ValueError('invalid unsigned nanosecond field')
            v=int(raw)
            if v<0 or v>2**63-1:raise ValueError('out-of-range unsigned time')
            if k=='present_ns' and out and v<=out[-1][0]:raise ValueError('duplicate or nonmonotonic actual present timestamps')
            vals.append(v)
        out.append(vals)
    if len(out)<2:raise ValueError('at least two actual presents required')
    intervals=[b[0]-a[0] for a,b in zip(out,out[1:])]
    result={'frames':len(out),'intervals':len(intervals),'duration_seconds':sum(intervals)/1e9,
            'effective_observed_present_fps':len(intervals)*1e9/sum(intervals),'present_interval':distribution(intervals)}
    for index,key in ((1,'gpu_frame_ns'),(2,'render_cpu_ns')):
        values=[v[index] for v in out if v[index] is not None]
        # Missing data aren't zeros; don't report a distribution from partial attribution.
        result[key]=distribution(values) if len(values)==len(out) else None
        result[key+'_coverage']=f'{len(values)}/{len(out)}'
    return result
def main():
    a=argparse.ArgumentParser(description=__doc__)
    a.add_argument('csv',type=Path,help='CSV exported from a controlled trace, one actual present per row. Do not substitute draw or queue submits.')
    a.add_argument('--actual-present-source',required=True,help='Exact trace-event identity; no inferred/synthetic claim.')
    x=a.parse_args()
    if x.csv.is_symlink() or not x.csv.is_file() or x.csv.stat().st_size>32*1024*1024:raise ValueError('invalid CSV')
    with x.csv.open(encoding='utf8',newline='') as f:r=read(csv.DictReader(f))
    r['caller_supplied_present_source']=x.actual_present_source
    r['caveats']=['Source identity and target process must be independently verified from the trace; parser alone cannot establish them.','GPU and render CPU values require complete per-present correlations; unavailable means unknown.','One GPU command buffer or drawable API call is not necessarily an actual presented frame.']
    print(json.dumps(r,indent=2))
if __name__=='__main__':main()
