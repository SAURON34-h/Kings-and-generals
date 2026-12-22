import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from generate_organic_200_map import build_features
class OrganicMapTests(unittest.TestCase):
 def test_count_and_dense_ids(self):
  f=build_features();self.assertEqual(len(f),200);self.assertEqual([x["properties"]["province_id"] for x in f],list(range(200)))
 def test_irregular_polygons(self):
  f=build_features();n=[len(x["geometry"]["coordinates"][0])-1 for x in f]
  self.assertGreater(sum(x!=4 for x in n),160);self.assertGreaterEqual(len(set(n)),6);self.assertGreater(sum(n),1000)
 def test_four_landmasses(self):
  self.assertEqual({x["properties"]["region"] for x in build_features()},{f"landmass_{i}" for i in range(1,5)})
 def test_one_interior_hole(self):
  self.assertEqual(sum(len(x["geometry"]["coordinates"])>1 for x in build_features()),1)
if __name__=="__main__":unittest.main()
