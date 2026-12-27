#!/usr/bin/env python3
"""Read existing private XCOM engine logs; report only qualified event markers, not user timing."""
import argparse,hashlib,json,re
from decimal import Decimal
from pathlib import Path
LINE=re.compile(r'^\[(\d+\.\d{2})\] (.*)$')
DLC=re.compile(r'^Log: Checking DLC installation for (.+) \.\.\.$')
SAVE=re.compile(r'^Log: ###### OnlineEventMgr waited (\d+\.\d+) seconds for saves to complete$')
MAP=re.compile(r'^XCom_Maps: , ([^,]+), , (\d+\.\d+)$')
MOVIE=re.compile(r'^Log: --- LOADING MOVIE TIME: (\d+\.\d+) sec ---$')
def parse(lines):
    opened=[];closed=[];dlc=[];saves=[];maps=[];movies=[];prev=None
    for line in lines:
        m=LINE.fullmatch(line.rstrip('\r\n'))
        if not m:continue
        t=Decimal(m[1]);msg=m[2]
        if prev is not None and t<prev:raise ValueError('Non-monotonic timestamps or concatenated logs')
        prev=t
        if msg.startswith('Log: Log file open, '):opened.append(t)
        elif msg.startswith('Log: Log file closed, '):closed.append(t)
        elif (m:=DLC.fullmatch(msg)):dlc.append((t,m[1]))
        elif (m:=SAVE.fullmatch(msg)):saves.append((t,Decimal(m[1])))
        elif (m:=MAP.fullmatch(msg)):maps.append((t,m[1],Decimal(m[2])))
        elif (m:=MOVIE.fullmatch(msg)):movies.append((t,Decimal(m[1])))
    if len(opened)!=1 or len(closed)!=1 or opened[0]>=closed[0] or not dlc or not saves or len(maps)!=1 or len(movies)!=1:
        raise ValueError('Missing/ambiguous run markers; no comparison')
    if not opened[0]<=dlc[0][0]<=dlc[-1][0]<=saves[0][0]<maps[0][0]<movies[0][0]<=closed[0]:
        raise ValueError('Unexpected marker sequence, no comparison')
    # Hash exact ordered discovered keys, including duplicates and spelling. Never print names.
    h=hashlib.sha256()
    for _,name in dlc:
        raw=name.encode('utf-8');h.update(len(raw).to_bytes(4,'little'));h.update(raw)
    return {'log_open_engine_timestamp':float(opened[0]),'dlc_checks':len(dlc),'ordered_dlc_sha256':h.hexdigest(),
            'dlc_first_engine_timestamp':float(dlc[0][0]),'dlc_last_engine_timestamp':float(dlc[-1][0]),
            'dlc_discovery_span':float(dlc[-1][0]-dlc[0][0]),'first_save_event_timestamp':float(saves[0][0]),
            'first_save_wait_seconds':float(saves[0][1]),'after_dlc_to_first_save_event':float(saves[0][0]-dlc[-1][0]),
            'map_name':maps[0][1],'map_reported_seconds':float(maps[0][2]),'movie_reported_seconds':float(movies[0][1]),
            'log_closure_seen':True}
def compare(results):
    keys={(v['dlc_checks'],v['ordered_dlc_sha256'],v['map_name']) for v in results.values()}
    return {'same_ordered_DLC_checks_and_map':len(keys)==1,'runs':results,
            'caveats':['Log timestamps are engine stamps, not process launch time or user-controllable menu time.','DLC span is time between first and last discovery records, not all startup work.','First save event is not a verified menu-ready marker. Do not compare gap from first save event to map/movie (includes unknown user dwell).','Map/movie durations are engine-reported subphases, not click-to-control timings.','Log closure is not an OS process exit status. Diagnostic/profiled and unprofiled runs should not be treated as equivalent A/B.','Verify exact copied save, process exit, binary identity and caching/order separately.']}
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('log',nargs='+',help='LABEL=/exact/path/to/Launch.log');a=ap.parse_args()
    results={}
    for spec in a.log:
        label,sep,path=spec.partition('=')
        if not sep or not label or label in results:raise ValueError('Use unique LABEL=PATH')
        p=Path(path)
        if p.is_symlink() or not p.is_file() or p.stat().st_size>32*1024*1024:raise ValueError('Unsafe or oversized log')
        with p.open(encoding='utf-8',errors='strict') as f:results[label]=parse(f)
    print(json.dumps(compare(results),indent=2))
if __name__=='__main__':main()
