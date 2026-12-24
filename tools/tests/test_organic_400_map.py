import json,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from generate_organic_400_map import build_features
from stgmap02_compiler import CHUNK_HEADER,FRAGMENT_REC,RING_REC,VERTEX_REC,build_package,load_source

class OrganicMapTests(unittest.TestCase):
 def test_count_and_dense_ids(self):
  f=build_features();self.assertEqual(len(f),400);self.assertEqual([x["properties"]["province_id"] for x in f],list(range(400)))
 def test_four_landmasses_with_unequal_sizes(self):
  f=build_features();counts={name:sum(x["properties"]["region"]==name for x in f) for name in {x["properties"]["region"] for x in f}}
  self.assertEqual(counts,{"landmass_1":180,"landmass_2":100,"landmass_3":70,"landmass_4":50})
 def test_highly_irregular_curved_boundaries(self):
  f=build_features();n=[len(x["geometry"]["coordinates"][0])-1 for x in f]
  self.assertGreater(sum(x>12 for x in n),180)
  self.assertGreaterEqual(len(set(n)),8)
  self.assertGreater(sum(n),3000)
 def test_shared_boundaries_are_curved_consistently(self):
  from generate_organic_400_map import curve_ring
  a=[(0.,0.),(5.,0.),(5.,5.),(0.,5.)]
  b=[(5.,0.),(0.,0.),(-1.,-2.),(5.,5.)]
  ca=curve_ring(a);cb=curve_ring(b)
  self.assertEqual(ca[1:6],list(reversed(cb[1:6])))
 def test_exactly_four_landmasses(self):
  self.assertEqual({x["properties"]["region"] for x in build_features()},{"landmass_1","landmass_2","landmass_3","landmass_4"})
 def test_one_interior_hole(self):
  self.assertEqual(sum(len(x["geometry"]["coordinates"])>1 for x in build_features()),1)

 def test_compiled_fragments_conserve_area_in_both_lods(self):
  with tempfile.TemporaryDirectory() as temp:
   root=Path(temp)
   geo=root/"organic.geojson";terr=root/"terrains.json"
   geo.write_text(json.dumps({"type":"FeatureCollection","features":build_features()}),encoding="utf-8")
   terr.write_text(json.dumps({"terrains":[
    {"id":1,"movement_cost":100,"elevation":0,"flags":0,"rgba":"78966AFF"},
    {"id":2,"movement_cost":125,"elevation":420,"flags":0,"rgba":"A29A70FF"},
    {"id":3,"movement_cost":175,"elevation":1250,"flags":0,"rgba":"888D91FF"},
    {"id":4,"movement_cost":110,"elevation":20,"flags":0,"rgba":"B8B98AFF"}]}),encoding="utf-8")
   provinces,terrains=load_source(geo,terr,6)
   files,summary=build_package(provinces,terrains,6.0,6.0,6)
   def ring_area(points):
    return 0.5*sum(points[i][0]*points[(i+1)%len(points)][1]-points[(i+1)%len(points)][0]*points[i][1] for i in range(len(points)))
   source_areas={p.id:sum(ring_area(ring) for ring in p.rings) for p in provinces}
   self.assertEqual(len(source_areas),400)
   fragment_counts={};vertex_totals={}
   for lod in (0,1):
    actual={pid:0.0 for pid in source_areas};fragment_total=0;vertex_total=0
    for path,data in files.items():
     if not path.startswith(f"chunks/l{lod}/"):continue
     header=CHUNK_HEADER.unpack_from(data)
     fragment_count,ring_count,vertex_count=header[10:13]
     vertex_total+=vertex_count
     self.assertEqual(len(data),CHUNK_HEADER.size+fragment_count*FRAGMENT_REC.size+ring_count*RING_REC.size+vertex_count*VERTEX_REC.size)
     fragment_offset=CHUNK_HEADER.size
     ring_offset=fragment_offset+fragment_count*FRAGMENT_REC.size
     vertex_offset=ring_offset+ring_count*RING_REC.size
     rings=[RING_REC.unpack_from(data,ring_offset+i*RING_REC.size) for i in range(ring_count)]
     vertices=[VERTEX_REC.unpack_from(data,vertex_offset+i*VERTEX_REC.size) for i in range(vertex_count)]
     for i in range(fragment_count):
      record=FRAGMENT_REC.unpack_from(data,fragment_offset+i*FRAGMENT_REC.size)
      pid,first_ring,part_count=record[0],record[3],record[4]
      self.assertIn(pid,actual)
      fragment_total+=1
      fragment_area=0.0
      for ring_index in range(first_ring,first_ring+part_count):
       first_vertex,count,_flags=rings[ring_index]
       points=vertices[first_vertex:first_vertex+count]
       self.assertGreaterEqual(len(points),3)
       fragment_area+=ring_area(points)
      self.assertGreater(fragment_area,0.0)
      actual[pid]+=fragment_area
    self.assertGreater(fragment_total,400)
    self.assertEqual(set(actual),set(source_areas))
    for pid,expected in source_areas.items():
     allowed=max(1.0e-4,abs(expected)*(2.0e-5 if lod==0 else 0.005))
     self.assertAlmostEqual(actual[pid],expected,delta=allowed,msg=f"province {pid} LOD {lod} area")
    fragment_counts[lod]=fragment_total
    vertex_totals[lod]=vertex_total
   self.assertGreater(fragment_counts[0],400)
   self.assertGreater(fragment_counts[1],400)
   self.assertLess(vertex_totals[1],vertex_totals[0],"overview LOD must contain fewer vertices than close LOD")


 def test_reconstructed_chunk_seams_match_per_province(self):
  with tempfile.TemporaryDirectory() as temp:
   root=Path(temp);geo=root/"organic.geojson";terr=root/"terrains.json"
   geo.write_text(json.dumps({"type":"FeatureCollection","features":build_features()}),encoding="utf-8")
   terr.write_text(json.dumps({"terrains":[
    {"id":1,"movement_cost":100,"elevation":0,"flags":0,"rgba":"78966AFF"},
    {"id":2,"movement_cost":125,"elevation":420,"flags":0,"rgba":"A29A70FF"},
    {"id":3,"movement_cost":175,"elevation":1250,"flags":0,"rgba":"888D91FF"},
    {"id":4,"movement_cost":110,"elevation":20,"flags":0,"rgba":"B8B98AFF"}]}),encoding="utf-8")
   provinces,terrains=load_source(geo,terr,6)
   files,_=build_package(provinces,terrains,6.0,6.0,6)
   chunks={}
   for path,data in files.items():
    if not path.endswith(".stgc"):continue
    h=CHUNK_HEADER.unpack_from(data);lod,gx,gy=h[2],h[4],h[5]
    min_x,min_y,max_x,max_y=h[6:10]
    fragment_count,ring_count,vertex_count=h[10:13]
    fo=CHUNK_HEADER.size;ro=fo+fragment_count*FRAGMENT_REC.size
    vo=ro+ring_count*RING_REC.size
    rings=[RING_REC.unpack_from(data,ro+i*RING_REC.size) for i in range(ring_count)]
    vertices=[VERTEX_REC.unpack_from(data,vo+i*VERTEX_REC.size) for i in range(vertex_count)]
    sides={}
    for fi in range(fragment_count):
     record=FRAGMENT_REC.unpack_from(data,fo+fi*FRAGMENT_REC.size)
     pid,first,count=record[0],record[3],record[4]
     edges={"left":set(),"right":set(),"bottom":set(),"top":set()}
     for ri in range(first,first+count):
      first_vertex,n,_flags=rings[ri]
      points=vertices[first_vertex:first_vertex+n]
      for i,a in enumerate(points):
       b=points[(i+1)%len(points)]
       edge=tuple(sorted((a,b)))
       if a[0]==min_x and b[0]==min_x:edges["left"].add(edge)
       if a[0]==max_x and b[0]==max_x:edges["right"].add(edge)
       if a[1]==min_y and b[1]==min_y:edges["bottom"].add(edge)
       if a[1]==max_y and b[1]==max_y:edges["top"].add(edge)
     sides[pid]=edges
    chunks[(lod,gx,gy)]=sides
   comparisons=0
   for (lod,gx,gy),left in chunks.items():
    right=chunks.get((lod,gx+1,gy))
    if right is not None:
     for pid in left.keys() & right.keys():
      self.assertEqual(left[pid]["right"],right[pid]["left"],
                       f"vertical seam mismatch lod={lod} chunk=({gx},{gy}) province={pid}")
      comparisons+=1
    north=chunks.get((lod,gx,gy+1))
    if north is not None:
     for pid in left.keys() & north.keys():
      self.assertEqual(left[pid]["top"],north[pid]["bottom"],
                       f"horizontal seam mismatch lod={lod} chunk=({gx},{gy}) province={pid}")
      comparisons+=1
   self.assertGreater(comparisons,100)

if __name__=="__main__":unittest.main()
