#!/usr/bin/env python3
"""List what Feral's Metal renderer drew with, from the shader database (F3DWarmer.db) a Metal run leaves behind.

  feral_metal_inventory.py DB                    passes, render targets and blending
  feral_metal_inventory.py DB --shader NAME      inputs of the shaders whose name contains NAME
  feral_metal_inventory.py DB --msl DIR          name the shaders the add-on saved (part `shaders`)

Reads the database only. It prints names and layouts, never shader code.
"""
import argparse
import re
import sqlite3
import struct
import zlib
from collections import Counter
from pathlib import Path

PIPELINE_SIZE = 1280
TARGETS, TARGET = 832, struct.Struct('<IB7I')  # eight targets: format, blending on, colour and alpha blend, write mask
DEPTH = TARGETS + 8 * TARGET.size
FORMATS = {10: 'R8Unorm', 13: 'R8Uint', 25: 'R16Float', 30: 'RG8Unorm', 55: 'R32Float', 65: 'RG16Float', 70: 'RGBA8Unorm',
           71: 'RGBA8Unorm_sRGB', 80: 'BGRA8Unorm', 81: 'BGRA8Unorm_sRGB', 90: 'RGB10A2Unorm', 92: 'RG11B10Float',
           110: 'RGBA16Unorm', 115: 'RGBA16Float', 125: 'RGBA32Float', 250: 'Depth16Unorm', 252: 'Depth32Float',
           260: 'Depth32Float_Stencil8'}
KINDS = {0: 'constants', 2: 'texture', 3: 'sampler', 4: 'read-write', 5: 'structured'}


def unpack(blob):
    """The database compresses larger records: a tag, the size, then zlib data."""
    if blob[:4] != b'nzlb':
        return blob
    data = zlib.decompress(blob[12:])
    if len(data) != struct.unpack_from('>Q', blob, 4)[0]:
        raise ValueError('A compressed record has the wrong size')
    return data


class Database:
    def __init__(self, path):
        with sqlite3.connect(f'file:{Path(path).resolve()}?mode=ro', uri=True) as db:
            self.states = dict(db.execute('SELECT id, state FROM state'))
            self.objects = {row[0]: row[1:] for row in db.execute('SELECT id, class, name, dependencies, state FROM objects')}

    def records(self, keys):
        ids = [keys[i:i + 16] for i in range(0, len(keys or b''), 16)]
        return [unpack(self.states[i]) for i in ids if i in self.states]

    def shaders(self):
        """(kind, engine name, DXBC) for every Direct3D shader."""
        for kind, name, _, keys in self.objects.values():
            if kind.startswith('d3d.'):
                for data in self.records(keys):
                    if data[:4] == b'DXBC':
                        yield kind, name, data

    def pipelines(self):
        """(vertex shader, pixel shader, pipeline record) for every Metal draw pipeline."""
        for kind, _, needs, keys in self.objects.values():
            if kind != 'mtl.rp':
                continue
            used = [self.objects[i] for i in (needs[k:k + 16] for k in range(0, len(needs or b''), 16)) if i in self.objects]
            stage = {k: n for k, n, *_ in used}
            for data in self.records(keys):
                if len(data) == PIPELINE_SIZE:
                    yield stage.get('d3d.vs'), stage.get('d3d.ps'), data


def pass_name(shader):
    return re.sub(r'^.*_', '', shader) if shader else '(depth only)'


def layout(record):
    """Render targets and depth format of one pipeline record."""
    colours = []
    for i in range(8):
        pixel, blended, *_ = TARGET.unpack_from(record, TARGETS + i * TARGET.size)
        if pixel:
            colours.append(FORMATS.get(pixel, str(pixel)) + (' blended' if blended else ''))
    depth = struct.unpack_from('<I', record, DEPTH)[0]
    return tuple(colours), FORMATS.get(depth, str(depth)) if depth else None


def reflection(dxbc):
    """(resources, constant buffers) that a shader declares: [(name, kind, slot)], [(name, bytes, [(field, offset, bytes)])].

    Only the fields the shader uses are returned."""
    for start in struct.unpack_from(f'<{struct.unpack_from("<I", dxbc, 28)[0]}I', dxbc, 32):
        if dxbc[start:start + 4] == b'RDEF':
            break
    else:
        return [], []
    base = start + 8
    text = lambda at: dxbc[base + at:dxbc.index(b'\0', base + at)].decode()
    buffers, buffers_at, count, at = struct.unpack_from('<4I', dxbc, base)
    size = 40 if dxbc[base + 17] == 5 else 24  # shader model 5 describes each field at greater length
    resources = []
    for i in range(count):
        name, kind, _, _, _, slot = struct.unpack_from('<6I', dxbc, base + at + 32 * i)
        resources.append((text(name), KINDS.get(kind, str(kind)), slot))
    constants = []
    for i in range(buffers):
        name, fields, fields_at, length = struct.unpack_from('<4I', dxbc, base + buffers_at + 24 * i)
        found = [struct.unpack_from('<4I', dxbc, base + fields_at + size * k) for k in range(fields)]
        constants.append((text(name), length, [(text(n), offset, wide) for n, offset, wide, flags in found if flags & 2]))
    return resources, constants


def msl_key(dxbc):
    """Feral names each translated function after the checksum in the DXBC header."""
    return '_'.join(f'{word:08x}' for word in struct.unpack_from('<4I', dxbc, 4))


def show_passes(db):
    counts = Counter((pass_name(pixel), *layout(record)) for _, pixel, record in db.pipelines())
    for (name, colours, depth), n in sorted(counts.items(), key=lambda x: (-x[1], x[0][0])):
        print(f'{n:5}  {name:40} {", ".join(colours) or "no colour"} | depth {depth or "none"}')
    print(f'{sum(counts.values())} Metal draw pipelines')


def show_shader(db, wanted):
    seen = set()
    for kind, name, dxbc in db.shaders():
        key = msl_key(dxbc)
        if wanted not in name or key in seen:
            continue
        seen.add(key)
        resources, constants = reflection(dxbc)
        print(f'{kind} {name} {key}')
        for resource, sort, slot in resources:
            print(f'  {sort} {slot}: {resource}')
        for buffer, length, fields in constants:
            print(f'  {buffer}, {length} bytes')
            for field, offset, wide in fields:
                print(f'    {offset:5} {field} ({wide})')
    if not seen:
        raise SystemExit(f'No shader name contains {wanted}.')


def show_msl(db, folder):
    names = {msl_key(dxbc): name for _, name, dxbc in db.shaders()}
    files = sorted(folder.glob('msl-*.txt'))
    unknown = 0
    for path in files:
        match = re.search(r'\b(\w+?)_main_((?:[0-9a-f]{8}_){3}[0-9a-f]{8})', path.read_text(errors='replace'))
        name = match and names.get(match[2])
        unknown += not name
        print(f'{path.name}  {match[1] if match else "?":9} {name or "(not in the database)"}')
    print(f'{len(files)} saved shaders, {unknown} without a name')


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('db', type=Path)
    p.add_argument('--shader')
    p.add_argument('--msl', type=Path)
    a = p.parse_args()
    db = Database(a.db)
    if a.shader:
        show_shader(db, a.shader)
    elif a.msl:
        show_msl(db, a.msl)
    else:
        show_passes(db)


if __name__ == '__main__':
    main()
