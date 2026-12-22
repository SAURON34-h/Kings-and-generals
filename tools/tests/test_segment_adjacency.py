import math
import random
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parent))
from segment_adjacency import shared_border_pairs


class SpatialAdjacencyRegressionTests(unittest.TestCase):
    def test_500_random_slanted_shared_borders_have_zero_misses(self):
        rng = random.Random(20261222)
        provinces = []
        for pid in range(500):
            angle = rng.uniform(-1.35, 1.35)
            length = rng.uniform(0.25, 4.0)
            ux, uy = math.cos(angle), math.sin(angle)
            nx, ny = -uy, ux
            ox = (pid % 25) * 20.0 + rng.uniform(-1.0, 1.0)
            oy = (pid // 25) * 20.0 + rng.uniform(-1.0, 1.0)
            # A common slanted border, with independent sub-tolerance endpoint
            # perturbation on the second province as occurs after coordinate
            # snapping and float32 storage.
            p0 = (ox, oy)
            p1 = (ox + ux * length, oy + uy * length)
            width_a, width_b = rng.uniform(.2, 1.5), rng.uniform(.2, 1.5)
            left = (p0, p1,
                    (p1[0] + nx * width_a, p1[1] + ny * width_a),
                    (p0[0] + nx * width_a, p0[1] + ny * width_a))
            j0 = rng.uniform(-0.000008, 0.000008)
            j1 = rng.uniform(-0.000008, 0.000008)
            right0 = (p0[0] + nx*j0, p0[1] + ny*j0)
            right1 = (p1[0] + nx*j1, p1[1] + ny*j1)
            right = (right1, right0,
                     (right0[0] - nx*width_b, right0[1] - ny*width_b),
                     (right1[0] - nx*width_b, right1[1] - ny*width_b))
            provinces.extend((
                SimpleNamespace(id=pid*2, rings=(left,)),
                SimpleNamespace(id=pid*2+1, rings=(right,)),
            ))
        pairs = shared_border_pairs(provinces, 6, ValueError, "id")
        self.assertEqual(len(pairs), 500)
        self.assertEqual(pairs, {(i, i+1) for i in range(0, 1000, 2)})


    def test_very_long_slanted_border_matches_split_short_edges(self):
        p0 = (0.0, 0.0)
        mid = (500.0, 500.0)
        p1 = (1000.0, 1000.0)
        base = SimpleNamespace(id=0, rings=((
            p0, p1, (1000.0, 1200.0), (0.0, 200.0)
        ),))
        lower = SimpleNamespace(id=1, rings=((
            mid, p0, (0.0, -200.0), (500.0, 300.0)
        ),))
        upper = SimpleNamespace(id=2, rings=((
            p1, mid, (500.0, 300.0), (1000.0, 800.0)
        ),))
        distractors = []
        for index in range(30):
            x = 2000.0 + index * 4.0
            y = 2000.0
            distractors.append(SimpleNamespace(
                id=index + 3,
                rings=(((x, y), (x+1, y), (x+1, y+1), (x, y+1)),),
            ))
        pairs = shared_border_pairs([base, lower, upper, *distractors],
                                    6, ValueError, "id")
        self.assertIn((0, 1), pairs)
        self.assertIn((0, 2), pairs)

    def test_point_contact_is_not_a_shared_border(self):
        a = SimpleNamespace(id=0, rings=(((0, 0), (1, 0), (1, 1), (0, 1)),))
        b = SimpleNamespace(id=1, rings=(((1, 1), (2, 1), (2, 2), (1, 2)),))
        self.assertEqual(shared_border_pairs([a, b], 6, ValueError, "id"), set())


if __name__ == "__main__":
    unittest.main()
