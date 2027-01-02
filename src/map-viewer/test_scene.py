"""Checks the parts that need no game files."""
import pathlib, struct, tempfile, unittest
import numpy as np
from pack import door, edge_pieces
from scene import matrix
from upk import MAGIC, blocks


class SceneTest(unittest.TestCase):
    def test_quarter_turn_moves_x_to_y(self):
        m = matrix({"rot": (0, 16384, 0), "pos": (10, 20, 30), "scale": 2})
        np.testing.assert_allclose(np.array([1, 0, 0, 1]) @ m, [10, 22, 30, 1], atol=1e-9)

    def test_pivot_is_removed_before_turning(self):
        m = matrix({"rot": (0, 32768, 0), "pivot": (5, 0, 0)})
        np.testing.assert_allclose(np.array([5, 0, 0, 1]) @ m, [0, 0, 0, 1], atol=1e-9)

    def test_chunk_joins_its_blocks(self):
        data = struct.pack("<4I", MAGIC, 4, 6, 6) + struct.pack("<4I", 4, 4, 2, 2) + b"abcdef"
        self.assertEqual(blocks(data, 0, lambda packed, raw: packed), (b"abcdef", len(data)))

    def test_bad_chunk_is_refused(self):
        with self.assertRaises(ValueError):
            blocks(bytes(16), 0, None)

    def test_only_doors_that_open_are_ways_through(self):
        self.assertTrue(door("XComInteractiveLevelActor", "doors.meshes.glass_a"))
        self.assertFalse(door("XComInteractiveLevelActor", "crate.meshes.crate_a"))
        self.assertFalse(door("XComDestructibleActor", "doors.meshes.glass_a"))

    def test_edge_pieces_skips_mission_and_checkpoint_pieces(self):
        row = ('arrAllPCPDefs=(MapName="{}", arrPlotTypes[0]="CityCenter", \\\\\n'
               '\tstrPCPType="Street", strTurnType="T", iWidth=8, iLength=16{})\n')
        with tempfile.TemporaryDirectory() as d:
            f = pathlib.Path(d) / "pcps.ini"
            f.write_text(row.format("Road_A", "") + row.format("Road_B", ", bAdventCheckpoint=true")
                         + row.format("Road_C", ', ObjectiveTags[0]="Rescue"'), "latin1")
            self.assertEqual(dict(edge_pieces(f)), {("Street", "T", 8, 16): ["road_a"]})


if __name__ == "__main__":
    unittest.main()
