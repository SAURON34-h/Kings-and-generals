#!/usr/bin/env python3
"""Generate a deterministic organic 200-province Voronoi map for both formats."""
from __future__ import annotations
import argparse,json,math,random,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/"tools"))
from map_compiler import compile_files
from stgmap02_compiler import compile_package
LANDMASSES=((0.,0.,18.,12.),(49.,0.,17.,11.5),(0.,35.,16.5,12.),(48.,35.,18.,12.))
SEED=20261222;POWER=2.5;SAMPLES=64;SITES=50;CELL=6.0
def coast(cx,cy,rx,ry):
 out=[]
 for i in range(SAMPLES):
  a=2*math.pi*i/SAMPLES;c,s=math.cos(a),math.sin(a)
  out.append((cx+rx*math.copysign(abs(c)**(2/POWER),c),cy+ry*math.copysign(abs(s)**(2/POWER),s)))
 return out
def sites_for(cx,cy,rx,ry,seed):
 rng=random.Random(seed);out=[];tries=0
 while len(out)<SITES and tries<300000:
  tries+=1;x=rng.uniform(cx-rx,cx+rx);y=rng.uniform(cy-ry,cy+ry)
  if abs((x-cx)/rx)**POWER+abs((y-cy)/ry)**POWER>.88:continue
  if any((x-u)**2+(y-v)**2<4 for u,v in out):continue
  out.append((x,y))
 if len(out)!=SITES:raise RuntimeError("could not place 50 province sites")
 return out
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
def cells(boundary,sites):
 result=[]
 for i,(x,y) in enumerate(sites):
  poly=boundary[:]
  for j,(u,v) in enumerate(sites):
   if i!=j:poly=clip(poly,2*(u-x),2*(v-y),u*u+v*v-x*x-y*y)
  clean=[]
  for x0,y0 in poly:
   p=(round(x0,6),round(y0,6))
   if not clean or clean[-1]!=p:clean.append(p)
  if len(clean)>1 and clean[0]==clean[-1]:clean.pop()
  if len(clean)<3:raise RuntimeError("degenerate Voronoi cell")
  area=sum(clean[k][0]*clean[(k+1)%len(clean)][1]-clean[(k+1)%len(clean)][0]*clean[k][1] for k in range(len(clean)))
  if abs(area)<1e-8:raise RuntimeError("zero-area Voronoi cell")
  if area<0:clean.reverse()
  result.append(clean)
 return result
def _add_lake(features):
 pts=[xy for f in features for xy in f["geometry"]["coordinates"][0][:-1]]
 wx0=min(x for x,y in pts);wy0=min(y for x,y in pts);best=None
 for index,f in enumerate(features):
  ring=f["geometry"]["coordinates"][0][:-1];cx=sum(x for x,y in ring)/len(ring);cy=sum(y for x,y in ring)/len(ring)
  edge=min(abs((x-cx)*(y2-y)-(y-cy)*(x2-x))/max(math.hypot(x2-x,y2-y),1e-9) for (x,y),(x2,y2) in zip(ring,ring[1:]+ring[:1]))
  gx=(cx-wx0)%CELL;gy=(cy-wy0)%CELL;cell=min(gx,CELL-gx,gy,CELL-gy)
  radius=min(.18,edge*.3,cell*.4)
  if best is None or radius>best[0]:best=(radius,index,cx,cy)
 radius,index,cx,cy=best
 if radius<.02:raise RuntimeError("could not place an in-chunk lake")
 hole=[[cx+radius*math.cos(2*math.pi*i/8),cy+radius*math.sin(2*math.pi*i/8)] for i in range(8)];hole.append(hole[0])
 features[index]["geometry"]["coordinates"].append(hole)
def build_features():
 features=[];pid=0
 for land,(cx,cy,rx,ry) in enumerate(LANDMASSES):
  ss=sites_for(cx,cy,rx,ry,SEED+land*101)
  for local,((sx,sy),poly) in enumerate(zip(ss,cells(coast(cx,cy,rx,ry),ss))):
   radial=min(1.,((sx-cx)/rx)**2+((sy-cy)/ry)**2);e=max(0.,1-radial)+.18*math.sin(sx*.71+sy*.43+land)
   terrain=3 if e>.82 else 2 if e>.48 else 4 if radial>.78 else 1
   ring=[[x,y] for x,y in poly];ring.append(ring[0])
   features.append({"type":"Feature","id":pid,"properties":{"province_id":pid,"owner_id":(local*3+land*2)%12,"terrain_id":terrain,"flags":0,"region":f"landmass_{land+1}"},"geometry":{"type":"Polygon","coordinates":[ring]}})
   pid+=1
 if pid!=200:raise RuntimeError("expected exactly 200 provinces")
 _add_lake(features);return features
def main():
 ap=argparse.ArgumentParser();ap.add_argument("--output-dir",type=Path,required=True);args=ap.parse_args()
 out=args.output_dir;out.mkdir(parents=True,exist_ok=True);features=build_features();src=out/"organic_200.geojson";terr=out/"terrains.json"
 src.write_text(json.dumps({"type":"FeatureCollection","features":features},separators=(",",":")),encoding="utf-8")
 terr.write_text(json.dumps({"terrains":[{"id":1,"movement_cost":100,"elevation":0,"flags":0,"rgba":"78966AFF"},{"id":2,"movement_cost":125,"elevation":420,"flags":0,"rgba":"A29A70FF"},{"id":3,"movement_cost":175,"elevation":1250,"flags":0,"rgba":"888D91FF"},{"id":4,"movement_cost":110,"elevation":20,"flags":0,"rgba":"B8B98AFF"}]},separators=(",",":")),encoding="utf-8")
 # STGMAP01 is a legacy native mesh compatibility fixture; its v1 schema has no
 # hole semantics. Keep the organic province outlines/count identical, while the
 # active Android STGMAP02 package below preserves the embedded lake.
 legacy_features=[dict(f,geometry=dict(f["geometry"],coordinates=[f["geometry"]["coordinates"][0]])) for f in features]
 legacy_src=out/"organic_200_stgmap01_legacy.geojson"
 legacy_src.write_text(json.dumps({"type":"FeatureCollection","features":legacy_features},separators=(",",":")),encoding="utf-8")
 one=compile_files(legacy_src,terr,out/"organic_200.stgmap",precision=6)
 two=compile_package(src,terr,out/"organic_200_stgmap02",cell_width=CELL,cell_height=CELL,precision=6)
 if one["provinces"]!=200 or two["provinces"]!=200:raise RuntimeError("compiler count mismatch")
 sizes=[len(f["geometry"]["coordinates"][0])-1 for f in features]
 print(json.dumps({"provinces":200,"landmasses":4,"hole_count":sum(len(f["geometry"]["coordinates"])>1 for f in features),"non_quadrilateral":sum(n!=4 for n in sizes),"distinct_polygon_sizes":len(set(sizes)),"vertices":sum(sizes),"stgmap01_bytes":one["bytes"],"stgmap02_chunks":two["chunks"],"stgmap02_bytes":two["bytes"]},sort_keys=True))
 return 0
if __name__=="__main__":raise SystemExit(main())
