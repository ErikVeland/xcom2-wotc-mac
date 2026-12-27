#!/usr/bin/env python3
"""Validate bounded synthetic stat diagnostic logs; no paths or raw file metadata."""
from pathlib import Path
import sys
from collections import defaultdict

FIELDS = ['first','same_ok','changed_ok','same_error','changed_error','transition','dropped','unkeyed']
def read(path):
    text = path.read_text()
    rows = []
    for line in text.splitlines():
        if not line.startswith('XCOM_STAT_PATH '): continue
        f = dict(s.split('=',1) for s in line.split()[1:] if '=' in s)
        rows.append(f)
    return text,rows

def num(row,key): return int(row[key])
def verify(path,name):
    text,rows=read(path)
    assert 'PASS exact stat outcomes' in text and 'target_calls=8032' in text
    if name=='inactive':
        assert 'XCOM_STAT_PATH inactive ' in text and 'XCOM_STAT_PATH complete calls=0 cache=disabled' in text
        assert not any('root'in r or 'phase'in r or 'witness'in r for r in rows)
        return {'calls':0,'inactive':True}
    assert 'XCOM_STAT_PATH active ' in text and 'XCOM_STAT_PATH complete calls=8032 cache=disabled' in text
    roots={(r['root'],r['kind']):r for r in rows if 'root'in r}
    phases=[r for r in rows if 'phase'in r]
    witness={r['witness']:r for r in rows if 'witness'in r}
    for table in [list(roots.values()),phases]:
        assert sum(num(r,'calls') for r in table)==8032
        for r in table:
            assert num(r,'calls')==sum(num(r,f) for f in FIELDS)
            assert num(r,'calls')==sum(num(r,f) for f in ['ok','enoent','enotdir','other_error'])
            assert num(r,'ok')==sum(num(r,f) for f in ['regular','directory','other_type'])
    g=roots['game_data','asset_extension']
    assert [num(g,f) for f in ['calls','ok','enoent','first','same_ok','changed_ok','same_error','transition','changed_identity','changed_time','changed_attr','changed_size']]==[10,8,2,1,2,4,1,2,1,4,1,2]
    assert num(roots['unkeyed','other'],'unkeyed')==2
    assert num(roots['profile_mod_alias','asset_extension'],'calls')==8002
    if name=='bounded':
        assert sum(num(r,'dropped') for r in roots.values())>7900
        assert sum(num(r,'first') for r in roots.values())==3
    else:
        # All keys forced to the same hash in collision build yet exact string identity holds.
        assert num(roots['profile_mod_alias','asset_extension'],'first')==1
        assert [num(roots['local_mutable','ini_extension'],f) for f in ['calls','same_ok','changed_ok','same_error','transition']]==[7,1,1,1,2]
        assert [num(roots['relative_spelling_only','asset_extension'],f) for f in ['calls','same_ok','changed_ok','changed_identity']]==[3,1,1,1]
        assert num(roots['ambiguous_spelling_only','asset_extension'],'calls')==1
        assert num(roots['install_other','asset_extension'],'calls')==1
        assert witness['profile_data_alias']['canonical_game_data']=='1' and witness['profile_data_alias']['canonical_local_mutable']=='1'
        assert witness['profile_data_alias']['outside']=='1' and witness['profile_data_alias']['equal']=='1'
        assert witness['profile_mod_alias']['canonical_workshop']=='1' and witness['profile_mod_alias']['equal']=='1'
    return {'calls':8032,'exact_first':sum(num(r,'first') for r in roots.values()),'same_success':sum(num(r,'same_ok') for r in roots.values()),'changed_success':sum(num(r,'changed_ok') for r in roots.values()),'outcome_transitions':sum(num(r,'transition') for r in roots.values()),'drops':sum(num(r,'dropped') for r in roots.values()),'unkeyed':sum(num(r,'unkeyed') for r in roots.values())}
if __name__=='__main__':
    root=Path(sys.argv[1])
    for name in ('normal','collision','bounded','inactive'):
        print(name,verify(root/f'final-{name}.log',name))
