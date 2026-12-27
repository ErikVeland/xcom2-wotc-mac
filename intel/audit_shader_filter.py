"""Read-only audit of actual paired stable Feral shader warmer caches and setting evidence."""
import hashlib,json,sqlite3,struct,xml.etree.ElementTree as ET
from pathlib import Path
from rollback_shader_filter import SRC,TRIAL,EXPECTED,EXE,PREF
from stage_trials import sha
DIRECTORY=PREF.parent
DB=DIRECTORY/'F3DWarmer.db'
FILTER=.02
def read_db(p):
    if p.is_symlink() or not p.is_file():raise ValueError('Not exact copied regular cache')
    c=sqlite3.connect(p.as_uri()+'?mode=ro&immutable=1',uri=True)
    if c.execute('pragma quick_check').fetchall()!=[('ok',)]:raise ValueError('Cache integrity failure')
    tables={t:c.execute(f'pragma table_info({t})').fetchall() for t in ('state','objects','replacements')}
    objects={t:{r[0]:r[1:] for r in c.execute(f'select * from {t}')} for t in tables}
    stats=c.execute('select class,count(*),sum(create_time),sum(case when create_time>=? then 1 else 0 end),sum(case when create_time>=? then create_time else 0 end) from objects group by class',(FILTER,FILTER)).fetchall()
    return tables,objects,stats,c.execute('select version from config').fetchall()
def main():
    if sha(SRC/EXE)!=EXPECTED:raise ValueError('Executable identity')
    binary=(SRC/EXE).read_bytes()
    if struct.unpack_from('<d',binary,0x27d4f78)[0]!=FILTER:raise ValueError('Embedded double changed')
    literals={k:binary.index(k.encode()) for k in ('XCOM2OnlyWarmSlowShadersOnLoadingScreen','XCOM2MinCreateTimeFilter',' AND (create_time >= :filterTime)','SELECT id, name, dependencies, date_used, create_time FROM objects WHERE class=:class%@;')}
    # The exact known x86-64 RIP-relative LEA operand must still target each pinned literal.
    refs={'XCOM2OnlyWarmSlowShadersOnLoadingScreen':[0x3fbca5,0x717c4d],'XCOM2MinCreateTimeFilter':[0x3fbce0,0x3fbd1b,0x717c91]}
    for key,sites in refs.items():
        for pc in sites:
            if binary[pc:pc+3]!=bytes.fromhex('488d35') or pc+7+struct.unpack_from('<i',binary,pc+3)[0]!=literals[key]:raise ValueError('RIP reference changed')
    pre=SRC/DB;post=TRIAL/'RollbackControl'/DB;trial=TRIAL/'RollbackShaderFilter20ms'/DB
    if sha(pre)!=sha(trial):raise ValueError('Staged shader cache differs from prelaunch snapshot')
    ta,a,stats,va=read_db(pre);tb,b,_,vb=read_db(post)
    if ta!=tb or va!=vb:raise ValueError('Schema differs')
    delta={}
    for table in ta:
        names=[r[1] for r in ta[table]]
        x,y=a[table],b[table]
        delta[table]={'count_before':len(x),'count_after':len(y),'added':len(y.keys()-x.keys()),'removed':len(x.keys()-y.keys()),'changed_fields':{names[i+1]:sum(x[k][i]!=y[k][i] for k in x.keys()&y.keys()) for i in range(len(names)-1)}}
    prefs=ET.fromstring((SRC/PREF).read_bytes())
    keys={x.get('name'):x.text for x in prefs.iter('value') if x.get('name') in ('ExtraCommandLine','ExtraCommandLineEnabled','XCOM2MinCreateTimeJSONList','XCOM2MinCreateTimeFilter','XCOM2OnlyWarmSlowShadersOnLoadingScreen','EnableF3DWarmer','EnableShaderDeduplicator')}
    report={'state':'READ_ONLY_EVIDENCE_UNTESTED_RUNTIME','stable_executable_sha256':EXPECTED,'native_threshold_double':FILTER,'native_threshold_offset':hex(0x27d4f78),'binary_literal_offsets':{k:hex(v) for k,v in literals.items()},'literal_xrefs':{k:[hex(pc) for pc in v] for k,v in refs.items()},'original_preferences':keys,'prelaunch_cache_sha256':sha(pre),'post_success_cache_sha256':sha(post),'staged_cache_sha256':sha(trial),'cache_sqlite_integrity':'ok','cache_versions':va,'cache_deltas':delta,'object_statistics':[{'class':k,'count':n,'nominal_create_time_sum_seconds':s,'count_at_least_20ms':f,'nominal_filtered_sum_seconds':fs} for k,n,s,f,fs in stats],'note':'SQL threshold subset is not actual request count, total wall time, FPS or measured benefit. On-demand shader compile could increase first-scene hitching.'}
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
