import importlib.util
import tempfile
import unittest
import struct
from pathlib import Path
source = Path(__file__).resolve().parents[1] / "tools" / "inspect_package_envelope.py"
spec = importlib.util.spec_from_file_location("envelope", source)
envelope = importlib.util.module_from_spec(spec)
spec.loader.exec_module(envelope)

class PackageEnvelopeTests(unittest.TestCase):
    def test_framing_and_detection_only(self):
        # Synthetic payloads: these are signatures, not valid compressed audio or game data.
        blocks = [(b"\x8c\x06abc", 8), (b"xyz", 3)]
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "synthetic.upk"
            header = struct.pack("<4I", envelope.MAGIC, 8, sum(len(c) for c, _ in blocks), 11)
            body = b"".join(struct.pack("<II", len(c), u) for c,u in blocks) + b"".join(c for c,_ in blocks)
            p.write_bytes(header + body)
            result = envelope.inspect(p)
            self.assertEqual(result["codecHints"], {"possible Oodle Kraken": 1, "stored": 1})
            self.assertEqual(result["declaredUncompressedBytes"], 11)
            p.write_bytes(header + body + b"extra")
            with self.assertRaises(ValueError): envelope.inspect(p)
            p.write_bytes(header + body[:-1])
            with self.assertRaises(ValueError): envelope.inspect(p)
            p.write_bytes(struct.pack("<4I", envelope.MAGIC, 0, 8, 11) + body)
            with self.assertRaises(ValueError): envelope.inspect(p)

if __name__ == "__main__":
    unittest.main()
