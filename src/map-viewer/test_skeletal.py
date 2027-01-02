"""Checks skeletal meshes and animations with made-up data. Needs no game files."""
import struct, types, unittest
import numpy as np
import skeletal
from figures import Palette, stay
from skeletal import Bone, clip, pose, rest, skin, turned

HALF = 0.5 ** 0.5
ARM = [Bone("root", -1, [0, 0, 0, 1], [0, 0, 0]), Bone("upper", 0, [0, 0, 0, 1], [0, 0, 10]), Bone("lower", 1, [0, 0, 0, 1], [5, 0, 0])]


class PoseTest(unittest.TestCase):
    def test_a_turn_follows_the_engine_and_keeps_lengths(self):
        self.assertTrue(np.allclose(turned([0, 0, HALF, HALF]), [[0, 1, 0], [-1, 0, 0], [0, 0, 1]]))
        m = turned([.1, .5, -.3, np.sqrt(1 - .35)])
        self.assertTrue(np.allclose(m @ m.T, np.identity(3)))

    def test_children_follow_their_parents(self):
        turns, moves = rest(ARM, 2)
        turns[1, 1] = [0, 0, HALF, HALF]  # a quarter turn in the second frame only
        p = pose(ARM, turns, moves)
        self.assertTrue(np.allclose(p[:, 2, 3, :3], [[5, 0, 10], [0, 5, 10]]))

    def test_travel_is_taken_out(self):
        moves = np.zeros((5, 2, 3))
        moves[:, 0, 0], moves[:, 1, 2] = np.arange(5) * 3, 7
        self.assertEqual(stay(None, moves), 3)
        self.assertTrue((moves[:, 0] == 0).all() and (moves[:, 1, 2] == 7).all())

    def test_palette_shares_equal_bones_and_has_a_limit(self):
        p, one = Palette(), np.repeat(np.identity(4)[None], 2, 0)
        other = one.copy()
        other[:, 3, 0] = 4
        self.assertEqual([p.add(one), p.add(other), p.add(one.copy())], [0, 1, 0])
        self.assertEqual(p.bake().shape, (2, 2, 3, 4))
        self.assertEqual(p.bake()[0, 1, 0].tolist(), [1, 0, 0, 4])  # the move is in the last column
        with self.assertRaises(ValueError):
            for i in range(300):
                p.add(one * (i + 2))


def made(rows, offsets, frames, kind="ACF_Float96NoW"):
    """A library with one animation set that holds one sequence called Walk."""
    names = ["Walk", "root", "upper", "ghost", kind]
    data = bytearray()

    def put(b):
        data.extend(b)
        return len(data) - len(b)
    where = {"SequenceName": put(struct.pack("<2i", 0, 0)), "NumFrames": put(struct.pack("<i", frames)), "SequenceLength": put(struct.pack("<f", 2)),
             "RotationCompressionFormat": put(struct.pack("<2i", 4, 0)),
             "CompressedTrackOffsets": put(struct.pack(f"<i{len(offsets)}i", len(offsets), *offsets)),
             "TrackBoneNames": put(struct.pack("<i", 3) + b"".join(struct.pack("<2i", i, 0) for i in (1, 2, 3))), "Sequences": 0}
    stream = np.array(rows, "<f4").tobytes()
    native = put(struct.pack("<2i", 0, len(stream)) + stream)
    p = types.SimpleNamespace(b=bytes(data), exports={2: types.SimpleNamespace(offset=0, size=len(data))}, start=lambda r: (0, [], native),
                              refs=lambda t: [2], i32=lambda t: struct.unpack_from("<i", data, t.data[0])[0],
                              f32=lambda t: struct.unpack_from("<f", data, t.data[0])[0], fname=lambda at: names[struct.unpack_from("<i", data, at)[0]])
    tags = {k: (p, types.SimpleNamespace(data=(at, 0))) for k, at in where.items()}
    one, two = {k: tags[k] for k in ("TrackBoneNames", "Sequences")}, {k: v for k, v in tags.items() if k not in ("TrackBoneNames", "Sequences")}
    return types.SimpleNamespace(values=lambda p, r: one if r == 1 else two), p


class ClipTest(unittest.TestCase):
    #       root moves twice          root holds one turn    upper turns twice         upper holds its place
    ROWS = [[0, 0, 0], [9, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, HALF], [1, 2, 3]]
    AT = [0, 2, 24, 1, 60, 1, 36, 2, 0, 1, 0, 1]

    def test_keys_reach_the_right_bones(self):
        turns, moves, seconds = clip(*made(self.ROWS, self.AT, 2), 1, "Walk", ARM)
        self.assertEqual((moves[:, 0].tolist(), moves[:, 1].tolist(), seconds), ([[0, 0, 0], [9, 0, 0]], [[1, 2, 3]] * 2, 2))
        self.assertTrue(np.allclose(turns[:, 1], [[0, 0, 0, -1], [0, 0, HALF, -HALF]]))
        self.assertEqual(moves[:, 2].tolist(), [[5, 0, 0]] * 2)  # no track, so it stays at rest

    def test_the_root_turns_the_other_way(self):
        # Step out of cover: one tile forward and a quarter turn. Step back in: one tile to the left, and the turn back.
        # In the game's own clips the two end where they began, and only this sign does that.
        def step(move, a, b):
            rows = [[0, 0, 0], move, [0, 0, a], [0, 0, b], [0, 0, 0], [0, 0, 0]]
            turns, moves, _ = clip(*made(rows, [0, 2, 24, 2, 48, 1, 60, 1, 48, 1, 60, 1], 2), 1, "Walk", ARM)
            return pose(ARM, turns, moves)[-1, 0]
        out, back = step([96, 0, 0], 0, -HALF), step([0, -96, 0], 0, HALF)
        self.assertTrue(np.allclose(back @ out, np.identity(4), atol=1e-4))

    def test_what_it_cannot_read_is_refused(self):
        for args in ((self.ROWS, self.AT, 3), (self.ROWS[:3], self.AT, 2), (self.ROWS, self.AT, 2, "ACF_Fixed48NoW")):
            with self.assertRaises(ValueError):
                clip(*made(*args), 1, "Walk", ARM)
        with self.assertRaises(ValueError):
            clip(*made(self.ROWS, self.AT, 2), 1, "Run", ARM)


class SkinTest(unittest.TestCase):
    def data(self, parent=0):
        i, f = (lambda *v: struct.pack(f"<{len(v)}i", *v)), (lambda *v: struct.pack(f"<{len(v)}f", *v))
        bone = lambda name, up: i(name, 0, 0) + f(0, 0, 0, 1, 0, 0, 2) + i(0, up, 0)
        corner = lambda x, b: bytes(8) + bytes([b, 0, 0, 0, 255, 0, 0, 0]) + f(x, 0, 0, .5, .25)
        return (bytes(28) + i(1, -7) + bytes(24) + i(2) + bone(0, 0) + bone(1, parent) + i(2, 1)         # bounds to levels
                + i(1) + struct.pack("<2H2IB", 0, 0, 0, 1, 0)                                            # one section
                + bytes([0]) + i(2) + i(2, 3) + struct.pack("<3H", 0, 1, 2) + i(0)                       # indices, bones in use
                + i(1) + i(0, 0, 0) + i(1) + struct.pack("<H", 1) + i(3, 0, 1)                           # one chunk, which uses bone 1
                + i(0, 3) + i(0) + i(0, 0, 0, 0)
                + self.tail(i, f, corner))

    def tail(self, i, f, corner):
        return i(1) + i(1, 1, 1) + f(*[0] * 6) + i(36, 3) + b"".join(corner(x, 0) for x in range(3)) + i(0) * 8

    def test_bones_must_be_in_order(self):
        b = self.data(parent=5)
        p = types.SimpleNamespace(b=b, exports={1: types.SimpleNamespace(offset=0, size=len(b))}, start=lambda r: (0, [], 0), fname=lambda at: "b")
        with self.assertRaises(ValueError):
            skin(p, 1)

    def test_a_small_mesh(self):
        b = self.data()
        p = types.SimpleNamespace(b=b, exports={1: types.SimpleNamespace(offset=0, size=len(b))}, start=lambda r: (0, [], 0),
                                  fname=lambda at: ["root", "hand"][struct.unpack_from("<i", b, at)[0]])
        s = skin(p, 1)
        self.assertEqual(([x.name for x in s.bones], s.materials, s.indices.tolist(), s.sections), (["root", "hand"], [-7], [0, 1, 2], [(0, 0, 1)]))
        self.assertEqual((s.vertices["pos"][:, 0].tolist(), s.vertices["bones"][:, 0].tolist(), s.vertices["uv"][0].tolist()), ([0, 1, 2], [1, 1, 1], [.5, .25]))


if __name__ == "__main__":
    unittest.main()
