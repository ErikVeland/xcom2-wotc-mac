"""Checks that the battle's numbers and decision trees are read correctly, on settings made up for this test."""
import pathlib
import tempfile
import unittest

import rules

AI = r"""
[XComGame.XGAIBehavior]
LINGER=0.75;  a note
Behaviors=(BehaviorName=Root, NodeType=Selector, Child[0]=Think, \\
    Child[1]="::Fight") ; the top
Behaviors=(BehaviorName=Think, NodeType=RandSelector, Child[1]=B, Child[0]=A, Param[0]="25", Param[1]="75")
Behaviors=(BehaviorName=AdventTrooper::Fight, NodeType=StatCondition, Param[0]=ActionPoints, Param[1]=">", Param[2]="1")
Behaviors=(BehaviorName=Unused, NodeType=Action)
;Behaviors=(BehaviorName=A, NodeType=Action)
m_arrMoveWeightProfile=(Profile=MWP_Plain, fCoverWeight=1.8f, fDistanceWeight=4.0f)
"""
JOBS = r"""
[XComGame.X2AIJobManager]
JobListings=( JobName=Leader, bRequiresEngagement=TRUE, \\
ValidChar[1]=AdvTrooperM1, \\
ValidChar[0]=AdvCaptainM1, \\
ValidChar[2]=Sectoid \\
)
MissionJobs=( MissionType=Plain, Job[0]=Leader, Job[1]=Leader)
"""
CORE = """
[First]
BONUS=1
[Second]
BONUS[0]=5
BONUS[1]=6.5f
LIST=10
LIST=11
LIST=12
LIST=13
[XComGame.X2EventListener_DefaultWillEvents]
SawEnemyUnitWillRollData=(WillLossChance=0.5, WillLossStatMultiplier=0.05, MaxWillPercentageLostPerMission=0.33)
SquadmateWoundedWillRollData=(WillLossStatMultiplier=9)
WoundedWillRollData=(WillLossChance=1, \\\\
\tWillLossStatMultiplier=5)
"""


class Rules(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        for name, text in {"ai": AI, "aijobs": JOBS, "gamecore": CORE}.items():
            (pathlib.Path(folder.name) / f"default{name}.ini").write_text(text)
        self.settings = rules.Settings(pathlib.Path(folder.name))

    def test_values(self):
        s = self.settings
        self.assertEqual(s.value("ai", "LINGER"), "0.75")
        self.assertEqual(s.value("gamecore", "BONUS", "First"), "1")
        self.assertEqual(rules.number(s.value("gamecore", "BONUS", "Second")), 6.5)  # numbered by difficulty
        self.assertEqual(s.value("gamecore", "LIST"), "11")  # listed by difficulty
        with self.assertRaises(ValueError):
            s.value("gamecore", "MISSING")

    def test_nerve(self):
        self.assertEqual(rules.nerve(self.settings), {"willSight": 0.05, "willChance": 0.5, "willMost": 0.33, "willHurt": 5})

    def test_trees(self):
        found = rules.trees(self.settings, ["Root"])
        self.assertEqual(set(found), {"root", "think", "adventtrooper::fight"})
        self.assertEqual(found["root"]["children"], ["Think", "::Fight"])
        self.assertEqual(found["think"], {"type": "RandSelector", "children": ["A", "B"], "values": ["25", "75"]})
        self.assertEqual(found["adventtrooper::fight"]["values"], ["ActionPoints", ">", "1"])

    def test_tastes_and_jobs(self):
        taste = rules.tastes(self.settings)["mwp_plain"]
        self.assertEqual((taste["cover"], taste["distance"], taste["flank"], taste["near"]), (1.8, 4, 0, 1))
        self.assertEqual(rules.jobs(self.settings, "Plain"), [{"name": "Leader", "engaged": True, "takers": ["AdvCaptainM1", "AdvTrooperM1"]}] * 2)


if __name__ == "__main__":
    unittest.main()
