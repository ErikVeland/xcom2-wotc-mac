import unittest
import numpy as np
from tiles import TILE, build


def quad(a, b, c, d):
    return [[a, b, c], [a, c, d]]


def box(x0, y0, z0, x1, y1, z1):
    p = [(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
    faces = [(0, 1, 2, 3), (4, 5, 6, 7)] + [(i, (i + 1) % 4, (i + 1) % 4 + 4, i + 4) for i in range(4)]
    return [t for f in faces for t in quad(*(p[i] for i in f))]


class TilesTest(unittest.TestCase):
    def grid(self, *extra, size=4):
        edge = size * TILE
        tris = quad((0, 0, 0), (edge, 0, 0), (edge, edge, 0), (0, edge, 0)) + [t for e in extra for t in e]
        at, z, cover, step = build(np.array(tris, float), (0, 0), (size, size))
        return {(*a, round(h)): (c.tolist(), s.tolist()) for a, h, c, s in zip(at.tolist(), z, cover, step)}, at, z

    def test_open_floor(self):
        places, _, _ = self.grid()
        self.assertEqual(len(places), 16)
        cover, step = places[1, 1, 0]
        self.assertEqual(cover, [0, 0, 0, 0])
        self.assertNotIn(-1, step)
        self.assertEqual(sum(s == -1 for _, st in places.values() for s in st), 16)

    def test_low_and_tall_walls(self):
        for height, kind in ((70, 1), (200, 2)):
            places, _, _ = self.grid(box(188, 0, 0, 196, 4 * TILE, height))
            cover, step = places[1, 2, 0]
            self.assertEqual((cover[0], step[0]), (kind, -1))
            self.assertEqual(places[2, 2, 0][0][2], kind)
            self.assertEqual(places[0, 2, 0][0], [0, 0, 0, 0])

    def test_two_storeys_are_separate(self):
        places, _, _ = self.grid(box(0, 0, 180, 2 * TILE, 4 * TILE, 192))
        self.assertIn((0, 0, 0), places)
        self.assertIn((0, 0, 192), places)
        self.assertEqual(places[1, 1, 192][1][0], -1)

    def test_low_ceiling_is_not_a_place(self):
        places, _, _ = self.grid(box(0, 0, 90, TILE, TILE, 100))
        self.assertNotIn((0, 0, 0), places)
        self.assertIn((0, 0, 100), places)

    def test_sheet_under_the_ground_is_not_a_place(self):
        places, _, _ = self.grid(quad((0, 0, -140), (400, 0, -140), (400, 400, -140), (0, 400, -140)))
        self.assertEqual({z for _, _, z in places}, {0})

    def test_kerb_is_a_step(self):
        places, at, z = self.grid(box(2 * TILE, 0, 0, 4 * TILE, 4 * TILE, 16))
        to = places[1, 1, 0][1][0]
        self.assertEqual((at[to].tolist(), round(z[to])), ([2, 1], 16))


if __name__ == "__main__":
    unittest.main()
