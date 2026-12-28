"""Offline test with made-up records: python3 -B -m unittest tests/test_feral_metal_inventory.py"""
import sqlite3
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))
import feral_metal_inventory as inventory


def shader(model):
    """A DXBC container that declares one texture and one buffer with a used and an unused field."""
    field = 40 if model == 5 else 24
    resources, buffers, fields = 28, 28 + 32, 28 + 32 + 24
    names = fields + 2 * field
    blob = struct.pack('<4I4B2I', 1, buffers, 1, resources, 0, model, 0xff, 0xff, 0, 0)
    blob += struct.pack('<8I', names, 2, 5, 4, 0, 3, 1, 0)
    blob += struct.pack('<6I', names + 6, 2, fields, 32, 0, 0)
    blob += struct.pack('<4I', names + 11, 0, 16, 2).ljust(field, b'\0') + struct.pack('<4I', names + 16, 16, 16, 0).ljust(field, b'\0')
    blob += b'Depth\0Data\0Used\0Idle\0'
    body = b'RDEF' + struct.pack('<I', len(blob)) + blob
    return b'DXBC' + bytes(range(16)) + struct.pack('<4I', 1, 36 + len(body), 1, 36) + body


def pipeline():
    record = bytearray(inventory.PIPELINE_SIZE)
    inventory.TARGET.pack_into(record, inventory.TARGETS, 115, 0, 1, 0, 0, 1, 0, 0, 15)
    inventory.TARGET.pack_into(record, inventory.TARGETS + inventory.TARGET.size, 70, 1, 4, 5, 0, 1, 5, 0, 15)
    struct.pack_into('<I', record, inventory.DEPTH, 260)
    return bytes(record)


def packed(data):
    return b'nzlb' + struct.pack('>Q', len(data)) + zlib.compress(data)


class InventoryTest(unittest.TestCase):
    def test_reads_shaders_and_pipelines(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'warmer.db'
            key = lambda n: bytes([n]) * 16
            db = sqlite3.connect(path)
            db.execute('CREATE TABLE state (id BLOB, state BLOB)')
            db.execute('CREATE TABLE objects (id BLOB, class TEXT, name TEXT, dependencies BLOB, state BLOB)')
            db.executemany('INSERT INTO state VALUES (?, ?)', [(key(1), packed(shader(5))), (key(2), pipeline())])
            db.executemany('INSERT INTO objects VALUES (?, ?, ?, ?, ?)', [
                (key(3), 'd3d.ps', 'TThing_BasePassPixelShader', None, key(1)), (key(4), 'mtl.rp', None, key(3), key(2))])
            db.commit()
            db.close()
            found = inventory.Database(path)
            self.assertEqual([(k, n) for k, n, _ in found.shaders()], [('d3d.ps', 'TThing_BasePassPixelShader')])
            (vertex, pixel, record), = found.pipelines()
            self.assertIsNone(vertex)
            self.assertEqual(inventory.pass_name(pixel), 'BasePassPixelShader')
            self.assertEqual(inventory.layout(record), (('RGBA16Float', 'RGBA8Unorm blended'), 'Depth32Float_Stencil8'))

    def test_reflection_for_both_shader_models(self):
        for model in (4, 5):
            self.assertEqual(inventory.reflection(shader(model)), ([('Depth', 'texture', 3)], [('Data', 32, [('Used', 0, 16)])]))

    def test_key_matches_the_translated_function_name(self):
        self.assertEqual(inventory.msl_key(shader(5)), '03020100_07060504_0b0a0908_0f0e0d0c')

    def test_rejects_a_damaged_record(self):
        with self.assertRaises(ValueError):
            inventory.unpack(b'nzlb' + struct.pack('>Q', 5) + zlib.compress(b'four'))


if __name__ == '__main__':
    unittest.main()
