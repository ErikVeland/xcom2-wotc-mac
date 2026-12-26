import sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from mod_census import inventory

class CensusTest(unittest.TestCase):
    def test_ambiguity_order_and_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            b=Path(tmp); workshop=b/"workshop";workshop.mkdir()
            config=b/"active.ini";config.write_text("ActiveMods=First\nActiveMods=second\nActiveMods=Missing\n")
            mirror=b/"mirror";mirror.mkdir()
            for i,name in [(100,"First"),(200,"Second"),(300,"Disabled")]:
                d=workshop/str(i);d.mkdir()
                (d/(name+".XComMod")).write_text("[mod]\nTitle=Fixture\n")
                (d/"Common.upk").write_bytes(b"test")
                (d/"fixture.ini").write_text('+ModClassOverrides=(BaseGameClass="Fixture",ModClass="NewFixture")\n')
            m=mirror/"100";m.mkdir();(m/"okay").symlink_to(workshop/"100"/"Common.upk");(m/"broken").symlink_to(b/"missing")
            r=inventory(workshop,config,mirror)
            self.assertEqual(r["active_order"],["First","second","Missing"])
            self.assertEqual(r["matched_enabled"]["mods"],2)
            self.assertEqual(r["unresolved_active"],["Missing"])
            self.assertEqual(len(r["duplicate_enabled_package_names"]["common"]),2)
            self.assertEqual(len(r["overlapping_class_override_candidates"]["fixture"]),2)
            self.assertEqual(r["mirror"]["broken"],1)

if __name__=="__main__":unittest.main()
