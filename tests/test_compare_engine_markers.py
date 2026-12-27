import unittest
from tools.compare_engine_markers import parse,compare
BASE='''[0010.00] Log: Log file open, 12/27/26 14:00:00
[0010.00] Log: Checking DLC installation for first ...
[0011.00] Log: Checking DLC installation for second ...
[0030.00] Log: ###### OnlineEventMgr waited 0.00 seconds for saves to complete
[0100.00] XCom_Maps: , Plot_x, , 8.00
[0110.00] Log: --- LOADING MOVIE TIME: 35.1 sec ---
[0120.00] Log: Log file closed, 12/27/26 14:02:00'''
class Markers(unittest.TestCase):
    def p(self,s=BASE):return parse(s.splitlines())
    def test_exact(self):
        r=self.p();self.assertEqual(r['dlc_discovery_span'],1);self.assertEqual(r['after_dlc_to_first_save_event'],19);self.assertEqual(r['map_reported_seconds'],8)
    def test_order(self):
        a=self.p();b=self.p(BASE.replace('first','other'));self.assertFalse(compare({'a':a,'b':b})['same_ordered_DLC_checks_and_map'])
        self.assertTrue(compare({'a':a,'b':a})['same_ordered_DLC_checks_and_map'])
    def test_no_early_or_duplicate(self):
        for s in (BASE.replace('[0011.00]','[0009.00]'),BASE+'\n[0130.00] Log: --- LOADING MOVIE TIME: 35.1 sec ---',BASE.rsplit('\n',1)[0],BASE.replace('[0030.00]','[0101.00]')):
            with self.assertRaises(ValueError):self.p(s)
if __name__=='__main__':unittest.main()
