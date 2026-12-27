#!/usr/bin/env python3
"""Byte-preserving isolated profile config experiments. Dry-run receipt only by default."""
import argparse,hashlib,json,re
from pathlib import Path
LOGOS=(b'X2_2KFXS_Logos',b'XP_WotC_LOGO',b'UE3TechLogo_XC2')
RETAIN=(b'XC2_LegalScreen',b'Black')
class Refuse(ValueError):pass

def sections(data):
    # Exact byte-level parse preserving line endings including CRLF, spacing, comments.
    if b'\x00' in data:raise Refuse('unsupported binary/UTF16 data')
    lines=data.splitlines(keepends=True); names={}; current=None
    for i,line in enumerate(lines):
        match=re.fullmatch(rb'\s*\[([^\]\r\n]+)\]\s*',line.rstrip(b'\r\n'))
        if match:
            current=match[1].lower()
            if current in names:raise Refuse('ambiguous repeated section')
            names[current]=[]
        elif current is not None:names[current].append(i)
    return lines,names

def assignment(line):
    return re.fullmatch(rb'([ \t]*)([A-Za-z][A-Za-z0-9_]*)([ \t]*=[ \t]*)([^\r\n]*)(\r\n|\r|\n|)',line)
def field(lines,idxs,key):
    rows=[]
    for i in idxs:
        m=assignment(lines[i])
        if m and m[2].lower()==key.lower():rows.append((i,m))
    return rows

def transform(data,kind):
    lines,s=sections(data)
    changes=[]
    if kind=='optional-logos':
        selected=s.get(b'fullscreenmovie')
        if selected is None:raise Refuse('missing movie section')
        entries=field(lines,selected,b'StartupMovies')
        if tuple(m[4].strip() for _,m in entries)!=LOGOS+RETAIN:raise Refuse('startup list differs from tested exact profile')
        legal=[m[4].strip() for _,m in field(lines,selected,b'UnskippableMovies')]
        if legal.count(RETAIN[0])!=1:raise Refuse('legal screen not uniquely unskippable')
        for i,m in entries[:3]:
            changes.append({'line':i+1,'key':'StartupMovies','old':m[4].decode('ascii'),'new':None})
            lines[i]=b''
        output=b''.join(lines)
        # Re-parse independently: legal and black stay ordered; no other startup entries.
        post,ps=sections(output)
        if tuple(m[4].strip() for _,m in field(post,ps[b'fullscreenmovie'],b'StartupMovies'))!=RETAIN:raise Refuse('postcondition failed')
    elif kind=='ao-off':
        selected=s.get(b'systemsettings')
        if selected is None:raise Refuse('missing SystemSettings')
        # Disable only the same named effect through both master and SSAO switch.
        # No shadow, blur, quality, resolution or menu changes.
        for key in (b'AmbientOcclusion',b'SSAO'):
            entries=field(lines,selected,key)
            if len(entries)!=1 or entries[0][1][4]!=b'True':raise Refuse('AO fields not uniquely known True in tested profile')
            i,m=entries[0]
            changes.append({'line':i+1,'key':key.decode('ascii'),'old':'True','new':'False'})
            lines[i]=b''.join((m[1],m[2],m[3],b'False',m[5]))
        output=b''.join(lines)
    else:raise Refuse('unknown candidate')
    return output,{'candidate':kind,'before_sha256':hashlib.sha256(data).hexdigest(),'after_sha256':hashlib.sha256(output).hexdigest(),'changes':changes,'runtime_effect':'UNTESTED'}

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('ini',type=Path,help='Explicit isolated copy only; original install forbidden')
    ap.add_argument('candidate',choices=('optional-logos','ao-off'))
    a=ap.parse_args()
    p=a.ini
    # This tool is deliberately receipt-only: it never writes a file or profile, even if
    # a future caller points to a protected path. No raw config bytes printed.
    if p.is_symlink() or not p.is_file() or p.stat().st_size>2*1024*1024:raise Refuse('invalid sample')
    _,r=transform(p.read_bytes(),a.candidate)
    print(json.dumps(r,indent=2))
if __name__=='__main__':main()
