#!/usr/bin/env python3
"""Generate a deterministic 200-province organic Voronoi map for both binary formats."""
from __future__ import annotations
import argparse,json,math,random,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from map_compiler import compile_files
from stgmap02_compiler import compile_package
LANDMASSES=((0.,0.,18.,12.),(49.,0.,17.,11.5),(0.,35.,16.5,12.),(48.,35.,18.,12.))
SEED=20261222; POWER=2.5; SAMPLES=64; SITES_PER_LANDMASS=50
def coast(cx,cy,rx,ry):
 out=[]
 for i in range(SAMPLES):
  a=2*math.pi*i/SAMPLES;c,s=math.cos(a),math.sin(a)
  out.append((cx+rx*math.copysign(abs(c)**(2/POWER),c),cy+ry*math.copysign(abs(s)**(2/POWER),s)))
 return out
def make_sites(cx,cy,rx,ry,seed):
 rng=random.Random(seed);sites=[];tries=0
 while len(sites)<SITES_PER_LANDMASS and tries<300000:
  tries+=1;x=rng.uniform(cx-rx,cx+rx);y=rng.uniform(cy-ry,cy+ry)
  if abs((x-cx)/rx)**POWER+abs((y-cy)/ry)**POWER>.88:continue
  if any((x-u)**2+(y-v)**2<4.0 for u,v in sites):continue
  sites.append((x,y))
 if len(sites)!=SITES_PER_LANDMASS:raise RuntimeError("failed to place province sites")
 return sites
def clip(poly,a,b,c):
 if not poly:return []
 out=[];prev=poly[-1];dp=a*prev[0]+b*prev[1]-c;pin=dp<=1e-10
 for cur in poly:
  dc=a*cur[0]+b*cur[1]-c;cin=dc<=1e-10
  if cin!=pin and abs(dp-dc)>1e-15:
   t=dp/(dp-dc);out.append((prev[0]+t*(cur[0]-prev[0]),prev[1]+t*(cur[1]-prev[1])))
  if cin:out.append(cur)
  prev,dp,pin=cur,dc,cin
 return out
def voronoi(boundary,sites):
 cells=[]
 for i,(x,y) in enumerate(sites):
  poly=boundary[:]
  for j,(u,v) in enumerate(sites):
   if i!=j:poly=clip(poly,2*(u-x),2*(v-y),u*u+v*v-x*x-y*y)
  clean=[]
  for px,py in poly:
   p=(round(px,6),round(py,6))
   if not clean or clean[-1]!=p:clean.append(p)
  if len(clean)>1 and clean[0]==clean[-1]:clean.pop()
  if len(clean)<3:raise RuntimeError("degenerate Voronoi cell")
  area=sum(clean[k][0]*clean[(k+1)%len(clean)][1]-clean[(k+1)%len(clean)][0]*clean[k][1] for k in range(len(clean)))
  if abs(area)<1e-8:raise RuntimeError("zero-area Voronoi cell")
  if area<0:clean.reverse()
  cells.append(clean)
 return cells
def build_features():
 features=[];pid=0
 for land,(cx,cy,rx,ry) in enumerate(LANDMASSES):
  sites=make_sites(cx,cy,rx,ry,SEED+land*101)
  for local,((sx,sy),poly) in enumerate(zip(sites,voronoi(coast(cx,cy,rx,ry),sites))):
   radial=min(1.,((sx-cx)/rx)**2+((sy-cy)/ry)**2);e=max(0.,1-radial)+.18*math.sin(sx*.71+sy*.43+land)
   terrain=3 if e>.82 else 2 if e>.48 else 4 if radial>.78 else 1
   ring=[[x,y] for x,y in poly];ring.append(ring[0])
   features.append({"type":"Feature","id":pid,"properties":{"province_id":pid,"owner_id":(local*3+land*2)%12,"terrain_id":terrain,"flags":0,"region":f"landmass_{land+1}"},"geometry":{"type":"Polygon","coordinates":[ring]}})
   pid+=1
 if pid!=200:raise RuntimeError(f"expected 200 provinces, got {pid}")
 return features
def main():
 ap=argparse.ArgumentParser();ap.add_argument("--output-dir",type=Path,required=True);args=ap.parse_args()
 out=args.output_dir;out.mkdir(parents=True,exist_ok=True);features=build_features();src=out/"organic_200.geojson";terr=out/"terrains.json"
 src.write_text(json.dumps({"type":"FeatureCollection","features":features},separators=(",",":")),encoding="utf-8")
 terr.write_text(json.dumps({"terrains":[{"id":1,"movement_cost":100,"elevation":0,"flags":0,"rgba":"78966AFF"},{"id":2,"movement_cost":125,"elevation":420,"flags":0,"rgba":"A29A70FF"},{"id":3,"movement_cost":175,"elevation":1250,"flags":0,"rgba":"888D91FF"},{"id":4,"movement_cost":110,"elevation":20,"flags":0,"rgba":"B8B98AFF"}]},separators=(",",":")),encoding="utf-8")
 one=compile_files(src,terr,out/"organic_200.stgmap",precision=6)
 two=compile_package(src,terr,out/"organic_200_stgmap02",cell_width=6.,cell_height=6.,precision=6)
 if one["provinces"]!=200 or two["provinces"]!=200:raise RuntimeError("compiled province count mismatch")
 sizes=[len(f["geometry"]["coordinates"][0])-1 for f in features]
 print(json.dumps({"provinces":200,"landmasses":4,"non_quadrilateral":sum(n!=4 for n in sizes),"distinct_polygon_sizes":len(set(sizes)),"vertices":sum(sizes),"stgmap01_bytes":one["bytes"],"stgmap02_chunks":two["chunks"],"stgmap02_bytes":two["bytes"]},sort_keys=True))
 return 0
if __name__=="__main__":raise SystemExit(main())
