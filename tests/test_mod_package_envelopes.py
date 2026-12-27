import io,struct,unittest,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from probe_mod_package_envelopes import classify,MAGIC,internal_chunks
class ModEnvelopeTests(unittest.TestCase):
    def test_profiles_and_bounds(self):
        plain=struct.pack("<4I",MAGIC,845|120<<16,32,0)+bytes(16)
        self.assertEqual(classify(io.BytesIO(plain),len(plain)),("plain-845/120",0,0))
        block=2*1024*1024
        blob=b"\x8c\x06"+b"payload"
        wrapped=struct.pack("<4I",MAGIC,block,len(blob),16)+struct.pack("<II",len(blob),16)+blob
        self.assertEqual(classify(io.BytesIO(wrapped),len(wrapped)),("wrapper-2097152:type6-hint",1,16))
        self.assertEqual(classify(io.BytesIO(wrapped[:-1]),len(wrapped)-1)[0],"invalid-wrapper-2097152")
        self.assertEqual(classify(io.BytesIO(b"x"),1)[0],"truncated")
        self.assertEqual(classify(io.BytesIO(bytes(16)),16)[0],"non-UE3-magic")
        bad=bytearray(wrapped);struct.pack_into("<I",bad,20,17)
        self.assertEqual(classify(io.BytesIO(bad),len(bad))[0],"invalid-wrapper-2097152")

    def test_internal_chunk_range_and_rejections(self):
        # Native summary with one generation-free compression chunk.
        prefix=struct.pack("<IIIi",MAGIC,845|120<<16,128,2)+b"P\0"
        summary=prefix+bytes(48)+bytes(16)+struct.pack("<iII",0,0,0)
        off=len(summary)+8+16
        data=b"\x8c\x06abc"
        wrapper=struct.pack("<4I",MAGIC,2*1024*1024,len(data),100)+struct.pack("<2I",len(data),100)+data
        source=summary+struct.pack("<Ii4i",8,1,off,100,off,len(wrapper))+wrapper
        full=internal_chunks(io.BytesIO(source),len(source))
        self.assertEqual(full[:3],(8,1,False))
        self.assertEqual(full[3],{"2097152":1})
        self.assertEqual(full[4],{"type6-hint":1})
        for changed in (source[:-1],source[:off]+b"xxxx"+source[off+4:]):
            with self.assertRaises(ValueError):internal_chunks(io.BytesIO(changed),len(changed))
        bad=bytearray(source);struct.pack_into("<i",bad,len(summary)+8+8,1)
        with self.assertRaises(ValueError):internal_chunks(io.BytesIO(bad),len(bad))
if __name__=="__main__":unittest.main()
