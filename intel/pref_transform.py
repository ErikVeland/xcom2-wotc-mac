"""Exact edits to Feral's registry-style `Preferences Data`; every other byte is preserved."""
import struct
import xml.etree.ElementTree as ET
from hashlib import sha256

PREF_SHA = '590667d72a524994337488a5d9cdadba6e8eadebcb8d2ff83c561c4317e0f621'
D3D = ('HKEY_CURRENT_USER', 'Software', 'IndirectX', 'Direct3D', 'Config')
SETUP = ('HKEY_CURRENT_USER', 'Software', 'Feral Interactive', 'XCOM 2 WotC', 'Setup')

# name -> [(key path, value name, old (type, text) or None when absent, new (type, text))]
VARIANTS = {
    'control': [],
    # The executable carries a complete Metal device (CMetalDevice, DXBC to MSL translator,
    # mtl.rp pipeline cache) selected by this value. Feral never enabled it for this game.
    'metal': [(D3D, 'UseMetal', None, ('integer', '1'))],
    # Records Metal commands on two extra threads. Off unless this value exists (0x185f350).
    'metal-threaded': [(D3D, 'UseMetal', None, ('integer', '1')), (D3D, 'MetalUseThreadedEncoding', None, ('integer', '1'))],
    # Feral's own default is 1. Its online specification forces 0 for AMD Navi/Vega only;
    # these preferences carry that AMD workaround on an Apple GPU.
    'pinned-map': [(D3D, 'EnableScaryPinnedMap', ('integer', '0'), ('integer', '1'))],
    # Turns off Apple's multithreaded OpenGL engine, which the render thread keeps waiting on.
    'single-thread-gl': [(D3D, 'UseMTGL', ('integer', '1'), ('integer', '0'))],
    'shader-filter': [
        (SETUP, 'XCOM2MinCreateTimeFilter', ('integer', '0'), ('binary', struct.pack('<d', .02).hex())),
        (SETUP, 'XCOM2OnlyWarmSlowShadersOnLoadingScreen', ('integer', '0'), ('integer', '1')),
    ],
}


def find(root, path):
    node = root
    for name in path:
        matches = [k for k in node.findall('key') if k.get('name') == name]
        if len(matches) != 1:
            raise ValueError(f'Key {name!r} is missing or ambiguous')
        node = matches[0]
    return node


def values(data, path):
    return {v.get('name'): (v.get('type'), v.text or '') for v in find(ET.fromstring(data), path).findall('value')}


def line(name, item):
    return f'<value name="{name}" type="{item[0]}">{item[1]}</value>'.encode()


def transform(data, variant, expected_sha=PREF_SHA):
    if sha256(data).hexdigest() != expected_sha:
        raise ValueError('Preferences are not the verified control snapshot')
    out, edits = data, []
    for path, name, old, new in VARIANTS[variant]:
        before = values(out, path)
        if before.get(name) != old:
            raise ValueError(f'{name} is {before.get(name)}, expected {old}')
        if old is None:
            # Insert next to a value that is known to sit in the same key.
            anchor = line('UseMTGL', before['UseMTGL'])
            if out.count(anchor) != 1:
                raise ValueError('Ambiguous insertion point')
            start = out.index(anchor)
            indent = out[out.rindex(b'\n', 0, start) + 1:start]
            newline = b'\r\n' if out[out.index(b'\n', start) - 1:][:1] == b'\r' else b'\n'
            out = out.replace(anchor, line(name, new) + newline + indent + anchor, 1)
        else:
            if out.count(line(name, old)) != 1:
                raise ValueError(f'Ambiguous bytes for {name}')
            out = out.replace(line(name, old), line(name, new), 1)
        if values(out, path) != {**before, name: new}:
            raise ValueError(f'Unexpected change beyond {name}')
        edits.append({'key': '\\'.join(path), 'name': name, 'old': old, 'new': new})
    return out, edits
