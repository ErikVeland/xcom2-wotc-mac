import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from profile_test_launch import matches_child

class ChildIdentityTests(unittest.TestCase):
    def test_only_exact_direct_test_child(self):
        exe=Path('/Volumes/Games/Test/Patched/XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC')
        self.assertTrue(matches_child(f' 123   {exe}\n',123,exe))
        self.assertFalse(matches_child(f' 124   {exe}\n',123,exe))
        self.assertFalse(matches_child(f' 123   {str(exe).replace("Patched","Baseline")}\n',123,exe))
        self.assertFalse(matches_child(f' 123   {exe}.old\n',123,exe))
        self.assertFalse(matches_child(f' 123   XCOM 2 WotC\n',123,exe))
        self.assertFalse(matches_child('',123,exe))

if __name__=='__main__': unittest.main()
