import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from generate_organic_200_map import build_features
class OrganicMapTests(unittest.TestCase):
 def test_count_and_dense_ids(self):
  f=build_features();self.assertEqual(len(f),200);self.assertEqual([x["properties"]["province_id"] for x in f],list(range(200)))
 def test_two_landmasses_with_unequal_sizes(self):
  f=build_features();counts={name:sum(x["properties"]["region"]==name for x in f) for name in {x["properties"]["region"] for x in f}}
  self.assertEqual(counts,{"landmass_1":150,"landmass_2":50})
 def test_highly_irregular_curved_boundaries(self):
  f=build_features();n=[len(x["geometry"]["coordinates"][0])-1 for x in f]
  self.assertGreater(sum(x>12 for x in n),180)
  self.assertGreaterEqual(len(set(n)),8)
  self.assertGreater(sum(n),3000)
 def test_shared_boundaries_are_curved_consistently(self):
  f=build_features()
  # A repeated undirected segment endpoint pair must produce the same subdivision.
  from generate_organic_200_map import curve_ring
  a=[(0.,0.),(5.,0.),(5.,5.),(0.,5.)]
  b=[(5.,0.),(0.,0.),(-1.,-2.),(5.,5.)]
  ca=curve_ring(a);cb=curve_ring(b)
  self.assertEqual(ca[1:6],list(reversed(cb[1:6])))
  self.assertEqual(ca[1:6],list(reversed(cb[1:6])))
 def test_four_landmasses_removed(self):
  self.assertEqual({x["properties"]["region"] for x in build_features()},{"landmass_1","landmass_2"})
 def test_one_interior_hole(self):
  self.assertEqual(sum(len(x["geometry"]["coordinates"])>1 for x in build_features()),1)
if __name__=="__main__":unittest.main()
