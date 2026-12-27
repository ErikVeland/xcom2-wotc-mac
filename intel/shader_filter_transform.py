"""Exact Feral documented-in-install preference filter: preserve all other bytes."""
from hashlib import sha256
import struct,xml.etree.ElementTree as ET
PREF_SHA='590667d72a524994337488a5d9cdadba6e8eadebcb8d2ff83c561c4317e0f621'
KEYS={'XCOM2MinCreateTimeFilter':('integer','0','binary',struct.pack('<d',.02).hex()),'XCOM2OnlyWarmSlowShadersOnLoadingScreen':('integer','0','integer','1')}
def transform(data):
    if sha256(data).hexdigest()!=PREF_SHA:raise ValueError('Not exact successful rollback preference snapshot')
    tree=ET.fromstring(data)
    edits=[]
    out=data
    for key,(old_type,old,new_type,new) in KEYS.items():
        matches=[e for e in tree.iter('value') if e.get('name')==key]
        if len(matches)!=1 or matches[0].get('type')!=old_type or matches[0].text!=old:raise ValueError('Ambiguous original key')
        a=f'<value name="{key}" type="{old_type}">{old}</value>'.encode()
        b=f'<value name="{key}" type="{new_type}">{new}</value>'.encode()
        if out.count(a)!=1:raise ValueError('Ambiguous original bytes')
        out=out.replace(a,b,1)
        edits.append({'key':key,'old_type':old_type,'old':old,'new_type':new_type,'new':new})
    post=ET.fromstring(out)
    for key,(_,_,typ,val) in KEYS.items():
        entries=[e for e in post.iter('value') if e.get('name')==key]
        if len(entries)!=1 or entries[0].get('type')!=typ or entries[0].text!=val:raise ValueError('Postcondition')
    # Reverse exact replacements prove every other byte identical.
    rev=out
    for e in edits:
        a=f'<value name="{e["key"]}" type="{e["new_type"]}">{e["new"]}</value>'.encode()
        b=f'<value name="{e["key"]}" type="{e["old_type"]}">{e["old"]}</value>'.encode()
        rev=rev.replace(a,b,1)
    if rev!=data:raise ValueError('Unexpected byte changes')
    return out,{'threshold_seconds':.02,'edits':edits,'before_sha256':sha256(data).hexdigest(),'after_sha256':sha256(out).hexdigest(),'runtime_effect':'UNTESTED'}
