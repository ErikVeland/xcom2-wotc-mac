import csv,io,unittest,hashlib,tempfile
from pathlib import Path
from plan_capture import plan
from audit_samples import parse,analyze
from config_candidates import transform,Refuse
from frame_metrics import read
class Stack(unittest.TestCase):
    sample="""Header
Call graph:
    10 Thread_1: WinMain
    + 10 main
    +   4 glDrawArrays (in GLEngine)
    +     4 buildPipelineState (in AppleMetalOpenGLRenderer)
    +       4 compileFunctionRequest (in Metal)
    +         4 compileFunctionRequestInternal (in Metal)
    +           3 __DISPATCH_WAIT_FOR_QUEUE__ (in libdispatch)
    +   3 gldModifyTexSubImage (in AppleMetalOpenGLRenderer)
    2 Thread_<multiple> DispatchQueue_2: OpenGLMT (serial)
    + 2 glSwap_UnpackThread (in GLEngine)
Total number in stack (recursive counted multiple, when >=5):
"""
    def test_counts(self):
        r=analyze(parse(self.sample))
        self.assertEqual(r['total']['stack_samples'],12)
        self.assertEqual(r['total']['shader_compile'],4)
        self.assertEqual(r['total']['compile_wait_like'],3)
        self.assertEqual(r['total']['gl_bridge'],7)
        self.assertEqual(r['total']['draw'],4)
        self.assertEqual(r['total']['present_api'],2)
        self.assertEqual(r['by_thread_label']['WinMain']['stack_samples'],10)
    def test_malformed(self):
        with self.assertRaises(ValueError):analyze(parse(self.sample.replace('    +   3 gld','    +   7 gld')))
        with self.assertRaises(ValueError):parse(self.sample.replace('Total number','No conclusion'))
class Config(unittest.TestCase):
    ini=b'[SystemSettings]\r\nAmbientOcclusion=True\r\nSSAO=True\r\n[b]\r\nScreenPercentage=100.000000\r\n[FullScreenMovie]\r\nUnskippableMovies=XC2_LegalScreen\r\nStartupMovies=X2_2KFXS_Logos\r\nStartupMovies=XP_WotC_LOGO\r\nStartupMovies=UE3TechLogo_XC2\r\nStartupMovies=XC2_LegalScreen\r\nStartupMovies=Black\n'
    def test_candidates_exact(self):
        a,r=transform(self.ini,'optional-logos')
        self.assertEqual(a,self.ini.replace(b'StartupMovies=X2_2KFXS_Logos\r\nStartupMovies=XP_WotC_LOGO\r\nStartupMovies=UE3TechLogo_XC2\r\n',b''))
        self.assertEqual(len(r['changes']),3)
        b,r=transform(self.ini,'ao-off')
        self.assertEqual(b,self.ini.replace(b'AmbientOcclusion=True',b'AmbientOcclusion=False').replace(b'SSAO=True',b'SSAO=False'))
        self.assertEqual(len(r['changes']),2)
    def test_fail_closed(self):
        for b in (self.ini.replace(b'StartupMovies=XC2_LegalScreen\r\n',b''),self.ini.replace(b'UnskippableMovies=XC2_LegalScreen',b'UnskippableMovies=other'), self.ini.replace(b'StartupMovies=Black',b'StartupMovies=Black\nStartupMovies=Other')):
            with self.assertRaises(Refuse):transform(b,'optional-logos')
        with self.assertRaises(Refuse):transform(self.ini.replace(b'SSAO=True',b'SSAO=True\nSSAO=True'),'ao-off')
class Frame(unittest.TestCase):
    def read(self,s):return read(csv.DictReader(io.StringIO('present_ns,gpu_frame_ns,render_cpu_ns\n'+s)))
    def test_frame_intervals(self):
        a=self.read('0,10000000,3000000\n16000000,11000000,4000000\n50000000,12000000,5000000\n')
        self.assertEqual(a['present_interval']['p50_ms'],16)
        self.assertEqual(a['present_interval']['p99_ms'],34)
        self.assertEqual(a['effective_observed_present_fps'],40)
        self.assertEqual(a['gpu_frame_ns']['p95_ms'],12)
    def test_missing_and_invalid(self):
        a=self.read('0,,\n16000000,1000000,3000000\n')
        self.assertIsNone(a['gpu_frame_ns']);self.assertEqual(a['gpu_frame_ns_coverage'],'1/2')
        with self.assertRaises(ValueError):self.read('0,,\n0,,\n')
        with self.assertRaises(ValueError):self.read('0,,\n-4,,\n')
class Capture(unittest.TestCase):
    def test_plan_guard_no_execution(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp).resolve(); f=root/'executable'; f.write_bytes(b'original synthetic fixture')
            sha=hashlib.sha256(f.read_bytes()).hexdigest()
            args=dict(expected=f,sha=sha,out=root,pid_lookup=lambda pid:f)
            argv=plan(12,'Game Performance Overview',30,'fixed-camera',1,**args)
            self.assertIn('--attach',argv);self.assertNotIn('--launch',argv);self.assertNotIn('--all-processes',argv);self.assertFalse(Path(argv[-1]).exists())
            with self.assertRaises(ValueError):plan(12,'Game Performance Overview',30,'fixed-camera',1,expected=f,sha=sha,out=root,pid_lookup=lambda pid:root/'different')
            with self.assertRaises(ValueError):plan(12,'Game Performance Overview',30,'fixed-camera',1,expected=f,sha='bad',out=root,pid_lookup=lambda pid:f)
            with self.assertRaises(ValueError):plan(12,'Game Performance Overview',300,'fixed-camera',1,**args)
            Path(argv[-1]).mkdir()
            with self.assertRaises(ValueError):plan(12,'Game Performance Overview',30,'fixed-camera',1,**args)
if __name__=='__main__':unittest.main()
