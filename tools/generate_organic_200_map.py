#!/usr/bin/env python3
"""Generate deterministic organic two-landmass map fixtures with shared curved borders."""
from __future__ import annotations
import argparse, hashlib, json, math, random, sys
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from map_compiler import compile_files
from stgmap02_compiler import compile_package

# One dominant continent and one smaller island/continent. Counts sum to 200.
LANDMASSES=((22.0,25.0,19.5,20.5),(57.0,27.0,8.5,9.5))
SEED=20261223
POWER=2.5
COAST_SAMPLES=256
EDGE_SUBDIVISIONS=5
CELL=6.0

def coast(cx,cy,rx,ry,seed):
    phase=(seed%997)*0.013
    out=[]
    for i in range(COAST_SAMPLES):
        a=2*math.pi*i/COAST_SAMPLES
        radial=(1.0
            +0.075*math.sin(3*a+phase)
            +0.052*math.sin(7*a-phase*1.7)
            +0.031*math.sin(13*a+phase*.63)
            +0.018*math.sin(19*a-phase*.31))
        out.append((cx+rx*radial*math.cos(a),cy+ry*radial*math.sin(a)))
    return out

def coast_radius(angle,seed):
    phase=(seed%997)*0.013
    return (1.0
        +0.075*math.sin(3*angle+phase)
        +0.052*math.sin(7*angle-phase*1.7)
        +0.031*math.sin(13*angle+phase*.63)
        +0.018*math.sin(19*angle-phase*.31))

def sites_for(cx,cy,rx,ry,count,seed,spacing_scale=1.0):
    rng=random.Random(seed)
    out=[]
    tries=0
    while len(out)<count and tries<1600000:
        tries+=1
        x=rng.uniform(cx-rx*1.08,cx+rx*1.08)
        y=rng.uniform(cy-ry*1.08,cy+ry*1.08)
        nx=(x-cx)/rx; ny=(y-cy)/ry
        angle=math.atan2(ny,nx)
        radial=math.hypot(nx,ny)
        if radial>coast_radius(angle,seed)*.91:
            continue
        # A little uneven spacing creates a more varied province-size distribution.
        min_dist=(1.25+rng.random()*.95)*spacing_scale
        if any((x-u)**2+(y-v)**2<min_dist**2 for u,v in out):
            continue
        out.append((x,y))
    if len(out)!=count:
        raise RuntimeError(f"could not place {count} province sites")
    return out

def clip(poly,a,b,c):
    if not poly:return []
    out=[]
    prev=poly[-1]
    dp=a*prev[0]+b*prev[1]-c
    pin=dp<=1e-10
    for cur in poly:
        dc=a*cur[0]+b*cur[1]-c
        cin=dc<=1e-10
        if cin!=pin and abs(dp-dc)>1e-15:
            t=dp/(dp-dc)
            out.append((prev[0]+t*(cur[0]-prev[0]),prev[1]+t*(cur[1]-prev[1])))
        if cin:out.append(cur)
        prev,dp,pin=cur,dc,cin
    return out

# Snap the shared Voronoi vertices to compiler input precision before curving.
# This prevents a later compiler snap from moving opposite copies of one border
# onto different coordinates.
def cells(boundary,sites):
    result=[]
    for i,(x,y) in enumerate(sites):
        poly=boundary[:]
        for j,(u,v) in enumerate(sites):
            if i!=j:
                poly=clip(poly,2*(u-x),2*(v-y),u*u+v*v-x*x-y*y)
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

def _edge_key(a,b):
    aa=(round(a[0],6),round(a[1],6))
    bb=(round(b[0],6),round(b[1],6))
    return (aa,bb) if aa<=bb else (bb,aa)

def curve_ring(poly):
    """Subdivide shared edges in canonical direction so both neighbours get identical points."""
    out=[]
    for a,b in zip(poly,poly[1:]+poly[:1]):
        ka,kb=_edge_key(a,b)
        dx=kb[0]-ka[0];dy=kb[1]-ka[1]
        length=math.hypot(dx,dy)
        if length<1e-8:
            continue
        digest=hashlib.blake2b(f"{ka[0]:.6f},{ka[1]:.6f}|{kb[0]:.6f},{kb[1]:.6f}".encode(),digest_size=16).digest()
        phase=int.from_bytes(digest[:4],"little")/2**32*2*math.pi
        amplitude=min(.24,length*.085)
        nx=-dy/length
        ny=dx/length
        canonical_points=[]
        for step in range(1,EDGE_SUBDIVISIONS+1):
            t=step/(EDGE_SUBDIVISIONS+1)
            noise=math.sin(phase+step*2.3999632297)*.62+math.sin(phase*.7+step*1.324717957)*.38
            offset=amplitude*math.sin(math.pi*t)*noise
            canonical_points.append((round(ka[0]+dx*t+nx*offset,6),
                                     round(ka[1]+dy*t+ny*offset,6)))
        forward=(round(a[0],6),round(a[1],6))==ka
        out.append((round(a[0],6),round(a[1],6)))
        out.extend(canonical_points if forward else reversed(canonical_points))
    return out

def _add_lake(features):
    pts=[xy for f in features for xy in f["geometry"]["coordinates"][0][:-1]]
    wx0=min(x for x,y in pts);wy0=min(y for x,y in pts);best=None
    for index,f in enumerate(features):
        ring=f["geometry"]["coordinates"][0][:-1]
        cx=sum(x for x,y in ring)/len(ring);cy=sum(y for x,y in ring)/len(ring)
        edge=min(abs((x-cx)*(y2-y)-(y-cy)*(x2-x))/max(math.hypot(x2-x,y2-y),1e-9)
            for (x,y),(x2,y2) in zip(ring,ring[1:]+ring[:1]))
        gx=(cx-wx0)%CELL;gy=(cy-wy0)%CELL
        cell=min(gx,CELL-gx,gy,CELL-gy)
        radius=min(.22,edge*.22,cell*.38)
        if best is None or radius>best[0]:best=(radius,index,cx,cy)
    radius,index,cx,cy=best
    if radius<.02:raise RuntimeError("could not place an in-chunk lake")
    hole=[[cx+radius*math.cos(2*math.pi*i/12),cy+radius*math.sin(2*math.pi*i/12)] for i in range(12)]
    hole.append(hole[0])
    features[index]["geometry"]["coordinates"].append(hole)

def build_features(province_count=200):
    if province_count<8 or province_count>10000:
        raise ValueError("province_count must be in [8, 10000]")
    first=int(round(province_count*.75))
    counts=(first,province_count-first)
    spacing_scale=math.sqrt(200.0/province_count)
    features=[]
    pid=0
    for land,(cx,cy,rx,ry) in enumerate(LANDMASSES):
        count=counts[land]
        seed=SEED+land*101
        sites=sites_for(cx,cy,rx,ry,count,seed,spacing_scale)
        for local,((sx,sy),poly) in enumerate(zip(sites,cells(coast(cx,cy,rx,ry,seed),sites))):
            radial=min(1.0,((sx-cx)/rx)**2+((sy-cy)/ry)**2)
            elevation=max(0.0,1-radial)+.18*math.sin(sx*.71+sy*.43+land)
            terrain=3 if elevation>.82 else 2 if elevation>.48 else 4 if radial>.78 else 1
            curved=curve_ring(poly)
            ring=[[x,y] for x,y in curved]
            ring.append(ring[0])
            features.append({"type":"Feature","id":pid,"properties":{
                "province_id":pid,"owner_id":(local*3+land*2)%12,
                "terrain_id":terrain,"flags":0,"region":f"landmass_{land+1}"},
                "geometry":{"type":"Polygon","coordinates":[ring]}})
            pid+=1
    if pid!=province_count:raise RuntimeError(f"expected exactly {province_count} provinces")
    _add_lake(features)
    return features

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("--output-dir",type=Path,required=True)
    ap.add_argument("--province-count",type=int,default=200)
    args=ap.parse_args()
    out=args.output_dir
    out.mkdir(parents=True,exist_ok=True)
    count=args.province_count
    first=int(round(count*.75))
    province_counts=(first,count-first)
    features=build_features(count)
    suffix=str(count)
    src=out/f"organic_{suffix}.geojson"
    terr=out/"terrains.json"
    src.write_text(json.dumps({"type":"FeatureCollection","features":features},separators=(",",":")),encoding="utf-8")
    terr.write_text(json.dumps({"terrains":[
        {"id":1,"movement_cost":100,"elevation":0,"flags":0,"rgba":"78966AFF"},
        {"id":2,"movement_cost":125,"elevation":420,"flags":0,"rgba":"A29A70FF"},
        {"id":3,"movement_cost":175,"elevation":1250,"flags":0,"rgba":"888D91FF"},
        {"id":4,"movement_cost":110,"elevation":20,"flags":0,"rgba":"B8B98AFF"}]},separators=(",",":")),encoding="utf-8")
    # Legacy STGMAP01 fixture lacks hole semantics; keep its outlines/count identical.
    legacy_features=[dict(f,geometry=dict(f["geometry"],coordinates=[f["geometry"]["coordinates"][0]])) for f in features]
    legacy_src=out/f"organic_{suffix}_stgmap01_legacy.geojson"
    legacy_src.write_text(json.dumps({"type":"FeatureCollection","features":legacy_features},separators=(",",":")),encoding="utf-8")
    one=compile_files(legacy_src,terr,out/f"organic_{suffix}.stgmap",precision=6)
    two=compile_package(src,terr,out/f"organic_{suffix}_stgmap02",cell_width=CELL,cell_height=CELL,precision=6)
    if one["provinces"]!=count or two["provinces"]!=count:
        raise RuntimeError("compiler count mismatch")
    sizes=[len(f["geometry"]["coordinates"][0])-1 for f in features]
    print(json.dumps({"provinces":count,"landmasses":2,"province_counts":list(province_counts),
        "curved_edge_vertices":sum(sizes),"min_vertices":min(sizes),
        "max_vertices":max(sizes),"hole_count":sum(len(f["geometry"]["coordinates"])>1 for f in features),
        "stgmap01_bytes":one["bytes"],"stgmap02_chunks":two["chunks"],
        "stgmap02_bytes":two["bytes"]},sort_keys=True))
    return 0

if __name__=="__main__":
    raise SystemExit(main())
