#!/usr/bin/env python3
"""Deterministic offline GeoJSON -> STGMAP02 package compiler.

STGMAP02 compiler v1 intentionally accepts only convex rings when a ring must
be clipped by a spatial cell. Concave rings wholly contained in one cell are
preserved; concave rings crossing a cell boundary fail rather than risk emitting
a self-intersecting/disconnected polygon. No third-party runtime dependency.
"""
from __future__ import annotations
import argparse, json, math, os, struct, sys, tempfile, zlib
from dataclasses import dataclass
from pathlib import Path

from geometry_validation import reject_overlapping_interiors
from typing import Any

MANIFEST_HEADER = struct.Struct("<8sHHIIIIIddddQII")
PROVINCE_REC = struct.Struct("<II")
TERRAIN_REC = struct.Struct("<HHhHI")
CHUNK_DIR_REC = struct.Struct("<BBHii4fIHHIII")
TOPO_HEADER = struct.Struct("<8sHHIIIII")
EDGE_REC = struct.Struct("<IIBBH")
CHUNK_HEADER = struct.Struct("<8sHBBii4fIII")
FRAGMENT_REC = struct.Struct("<IHHIHHI")
RING_REC = struct.Struct("<III")
VERTEX_REC = struct.Struct("<ff")
MAX_COUNT = 1_000_000
MAX_CHUNK_BYTES = 64 * 1024 * 1024

class CompileError(ValueError):
    pass

@dataclass(frozen=True)
class Province:
    id: int
    terrain: int
    rings: tuple[tuple[tuple[float,float],...],...]

def integer(v: Any, name: str, lo: int, hi: int) -> int:
    if isinstance(v,bool) or not isinstance(v,int) or not lo <= v <= hi:
        raise CompileError(f"{name} must be an integer in [{lo}, {hi}]")
    return v


def _orient(a, b, c):
    v=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    return (v>0)-(v<0)

def _on_segment(a,b,p):
    return min(a[0],b[0])<=p[0]<=max(a[0],b[0]) and min(a[1],b[1])<=p[1]<=max(a[1],b[1])

def _intersects(a,b,c,d):
    o1,o2,o3,o4=_orient(a,b,c),_orient(a,b,d),_orient(c,d,a),_orient(c,d,b)
    if o1!=o2 and o3!=o4: return True
    return ((o1==0 and _on_segment(a,b,c)) or (o2==0 and _on_segment(a,b,d)) or
            (o3==0 and _on_segment(c,d,a)) or (o4==0 and _on_segment(c,d,b)))

def _validate_ring(points, province_id, scale):
    snapped=[(round(x*scale),round(y*scale)) for x,y in points]
    if len(set(snapped))!=len(snapped):
        raise CompileError(f"province {province_id}: ring contains a repeated vertex")
    n=len(snapped)
    # X-sweep broad phase: only test edge pairs with overlapping bounding boxes.
    edges=[]
    for i,a in enumerate(snapped):
        b=snapped[(i+1)%n]
        edges.append((min(a[0],b[0]),max(a[0],b[0]),
                      min(a[1],b[1]),max(a[1],b[1]),i,a,b))
    edges.sort(key=lambda edge:(edge[0],edge[2],edge[4]))
    active=[]
    for min_x,max_x,min_y,max_y,i,a,b in edges:
        active=[edge for edge in active if edge[1]>=min_x]
        for other in active:
            if other[3]<min_y or max_y<other[2]: continue
            j=other[4]
            if abs(i-j)==1 or {i,j}=={0,n-1}: continue
            if _intersects(a,b,other[5],other[6]):
                raise CompileError(f"province {province_id}: polygon ring self-intersects")
        active.append((min_x,max_x,min_y,max_y,i,a,b))

def load_source(geojson: Path, terrain_json: Path, precision: int):
    try:
        doc=json.loads(geojson.read_text(encoding="utf-8"))
        td=json.loads(terrain_json.read_text(encoding="utf-8"))
    except (OSError,json.JSONDecodeError) as e:
        raise CompileError(f"cannot read source: {e}") from e
    if not isinstance(doc,dict) or doc.get("type")!="FeatureCollection":
        raise CompileError("input must be a GeoJSON FeatureCollection")
    features=doc.get("features")
    if not isinstance(features,list) or not features or len(features)>MAX_COUNT:
        raise CompileError("features must be a non-empty array within the province limit")
    entries=td.get("terrains") if isinstance(td,dict) else td
    if not isinstance(entries,list) or not entries:
        raise CompileError("terrain definitions must be a non-empty array")
    terrains=[]
    for i,e in enumerate(entries):
        if not isinstance(e,dict): raise CompileError(f"terrain {i} must be an object")
        tid=integer(e.get("id"),f"terrain {i} id",0,65535)
        rgba=e.get("rgba","808080FF")
        if isinstance(rgba,str):
            rgba=rgba.removeprefix("#")
            if rgba.lower().startswith("0x"): rgba=rgba[2:]
            try: rgba=int(rgba,16)
            except ValueError as ex: raise CompileError(f"invalid rgba for terrain {tid}") from ex
        terrains.append((tid,integer(e.get("movement_cost",100),"movement_cost",0,65535),
                         integer(e.get("elevation",0),"elevation",-32768,32767),
                         integer(e.get("flags",0),"terrain flags",0,65535),
                         integer(rgba,"rgba",0,0xffffffff)))
    terrains.sort()
    if len({t[0] for t in terrains})!=len(terrains): raise CompileError("duplicate terrain id")
    scale=10**precision
    provinces=[]
    for n,f in enumerate(features):
        if not isinstance(f,dict) or f.get("type")!="Feature": raise CompileError(f"feature {n} invalid")
        p=f.get("properties"); g=f.get("geometry")
        if not isinstance(p,dict) or not isinstance(g,dict): raise CompileError(f"feature {n} missing properties/geometry")
        pid=integer(p.get("province_id",p.get("id",f.get("id"))),f"feature {n} province_id",0,0xffffffff)
        tid=integer(p.get("terrain_id",p.get("terrain")),f"province {pid} terrain",0,65535)
        coords=g.get("coordinates")
        polys=[coords] if g.get("type")=="Polygon" else coords if g.get("type")=="MultiPolygon" else None
        if not isinstance(polys,list) or not polys: raise CompileError(f"province {pid}: Polygon/MultiPolygon required")
        rings=[]
        for poly in polys:
            if not isinstance(poly,list) or len(poly)!=1: raise CompileError(f"province {pid}: holes unsupported")
            raw=poly[0]
            if not isinstance(raw,list): raise CompileError(f"province {pid}: invalid ring")
            pts=[]
            for xy in raw:
                if not isinstance(xy,(list,tuple)) or len(xy)<2: raise CompileError(f"province {pid}: invalid coordinate")
                x,y=xy[0],xy[1]
                if isinstance(x,bool) or isinstance(y,bool) or not isinstance(x,(int,float)) or not isinstance(y,(int,float)) or not math.isfinite(x) or not math.isfinite(y):
                    raise CompileError(f"province {pid}: coordinates must be finite numbers")
                pts.append((round(float(x)*scale)/scale,round(float(y)*scale)/scale))
            if len(pts)>1 and pts[0]==pts[-1]: pts.pop()
            if len(pts)<3 or len(set(pts))<3: raise CompileError(f"province {pid}: degenerate ring")
            # STGCHK02 stores float32 vertices; catch distinct source points
            # that collapse to one coordinate in the native loader.
            pts=[(struct.unpack("<f",struct.pack("<f",x))[0],
                  struct.unpack("<f",struct.pack("<f",y))[0]) for x,y in pts]
            if len(set(pts)) != len(pts):
                raise CompileError(f"province {pid}: repeated vertex after float32 conversion")
            _validate_ring(pts,pid,scale)
            area=sum(pts[i][0]*pts[(i+1)%len(pts)][1]-pts[(i+1)%len(pts)][0]*pts[i][1] for i in range(len(pts)))
            if abs(area)<1e-12: raise CompileError(f"province {pid}: zero-area ring")
            rings.append(tuple(pts))
        provinces.append(Province(pid,tid,tuple(rings)))
    provinces.sort(key=lambda p:p.id)
    if [p.id for p in provinces]!=list(range(len(provinces))): raise CompileError("province IDs must be unique and dense from zero")
    reject_overlapping_interiors(
        ((province.id, ring) for province in provinces for ring in province.rings),
        scale=scale, error_type=CompileError)
    terrain_ids={t[0] for t in terrains}
    for p in provinces:
        if p.terrain not in terrain_ids: raise CompileError(f"province {p.id} references missing terrain {p.terrain}")
    return provinces,terrains

def convex(points):
    signs=set()
    for i in range(len(points)):
        a,b,c=points[i],points[(i+1)%len(points)],points[(i+2)%len(points)]
        cross=(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0])
        if abs(cross)>1e-10: signs.add(cross>0)
    return len(signs)<=1

def clip_edge(points, axis, bound, keep_greater):
    if not points: return []
    out=[]
    def inside(p): return p[axis]>=bound-1e-10 if keep_greater else p[axis]<=bound+1e-10
    prev=points[-1]; pin=inside(prev)
    for cur in points:
        cin=inside(cur)
        if cin != pin:
            d=cur[axis]-prev[axis]
            if abs(d)>1e-20:
                t=(bound-prev[axis])/d
                q=(prev[0]+t*(cur[0]-prev[0]),prev[1]+t*(cur[1]-prev[1]))
                q=(bound,q[1]) if axis==0 else (q[0],bound)
                out.append(q)
        if cin: out.append(cur)
        prev,pin=cur,cin
    # remove adjacent duplicates introduced at corners
    clean=[]
    for p in out:
        if not clean or abs(p[0]-clean[-1][0])>1e-9 or abs(p[1]-clean[-1][1])>1e-9: clean.append(p)
    if len(clean)>1 and clean[0]==clean[-1]: clean.pop()
    return clean

def clip_convex(points, bounds):
    x0,y0,x1,y1=bounds
    p=list(points)
    for axis,bound,greater in ((0,x0,True),(0,x1,False),(1,y0,True),(1,y1,False)):
        p=clip_edge(p,axis,bound,greater)
    if len(p)<3: return ()
    area=sum(p[i][0]*p[(i+1)%len(p)][1]-p[(i+1)%len(p)][0]*p[i][1] for i in range(len(p)))
    if abs(area)<1e-10: return ()
    return tuple(p)

def ring_bounds(r):
    return min(x for x,y in r),min(y for x,y in r),max(x for x,y in r),max(y for x,y in r)

def adjacency(provinces, precision):
    """Return neighbours for nearly collinear positive-length shared borders."""
    from math import hypot
    scale=10**precision
    direction_scale=5_000_000
    line_tolerance=32.0
    line_events={}
    for p in provinces:
        for ring in p.rings:
            q=[(round(x*scale),round(y*scale)) for x,y in ring]
            for i,a in enumerate(q):
                b=q[(i+1)%len(q)]
                dx,dy=b[0]-a[0],b[1]-a[1]
                length=hypot(dx,dy)
                if length==0.0: continue
                ux,uy=dx/length,dy/length
                if ux<0.0 or (abs(ux)<1.0e-15 and uy<0.0): ux,uy=-ux,-uy
                qx,qy=round(ux*direction_scale),round(uy*direction_scale)
                offset=(-qy*a[0]+qx*a[1])/direction_scale
                key=(qx,qy,round(offset/line_tolerance))
                t0=(qx*a[0]+qy*a[1])/direction_scale
                t1=(qx*b[0]+qy*b[1])/direction_scale
                lo,hi=sorted((t0,t1))
                events=line_events.setdefault(key,{})
                events.setdefault(lo,([],[]))[0].append(p.id)
                events.setdefault(hi,([],[]))[1].append(p.id)
    pairs=set()
    for events in line_events.values():
        positions=sorted(events)
        active={}
        for i,pos in enumerate(positions[:-1]):
            starts,ends=events[pos]
            for owner in ends:
                count=active.get(owner,0)-1
                if count>0: active[owner]=count
                else: active.pop(owner,None)
            for owner in starts: active[owner]=active.get(owner,0)+1
            if positions[i+1]-pos<=line_tolerance or len(active)<2: continue
            owners=sorted(active)
            if len(owners)>2: raise CompileError("non-manifold overlapping border segment")
            pairs.add((owners[0],owners[1]))
    edges=set()
    for a,b in pairs:
        edges.add((a,b,0,0,100))
        edges.add((b,a,0,0,100))
    return sorted(edges)

def make_chunk(lod,gx,gy,bounds,fragments):
    rings=[]; vertices=[]; frecs=[]
    for pid,tid,parts in sorted(fragments,key=lambda x:x[0]):
        first=len(rings)
        for pts in parts:
            start=len(vertices); vertices.extend(pts); rings.append((start,len(pts),0))
        frecs.append((pid,tid,0,first,len(parts),0,0))
    raw=bytearray(CHUNK_HEADER.pack(b"STGCHK02",2,lod,0,gx,gy,*bounds,len(frecs),len(rings),len(vertices)))
    for r in frecs: raw.extend(FRAGMENT_REC.pack(*r))
    for r in rings: raw.extend(RING_REC.pack(*r))
    for x,y in vertices:
        raw.extend(VERTEX_REC.pack(x,y))
    if len(raw)>MAX_CHUNK_BYTES: raise CompileError("chunk exceeds 64 MiB limit")
    return bytes(raw)

def build_package(provinces,terrains,cell_width=4.0,cell_height=4.0,precision=6):
    if not math.isfinite(cell_width) or not math.isfinite(cell_height) or cell_width<=0 or cell_height<=0:
        raise CompileError("cell dimensions must be finite and positive")
    allpts=[xy for p in provinces for r in p.rings for xy in r]
    wx0=min(x for x,y in allpts); wy0=min(y for x,y in allpts)
    wx1=max(x for x,y in allpts); wy1=max(y for x,y in allpts)
    if wx1<=wx0 or wy1<=wy0: raise CompileError("world bounds are degenerate")
    edges=adjacency(provinces,precision)
    topology=bytearray(TOPO_HEADER.pack(b"STGTOP02",2,32,len(provinces),len(edges),EDGE_REC.size,0,0))
    payload=b"".join(EDGE_REC.pack(*e) for e in edges)
    topology.extend(payload)
    topology[28:32]=struct.pack("<I",zlib.crc32(payload)&0xffffffff)
    chunks=[]; files={}
    for lod,mult in ((0,1),(1,2)):
        cw,ch=cell_width*mult,cell_height*mult
        grid={}
        for p in provinces:
            for ring in p.rings:
                rb=ring_bounds(ring)
                gx0=math.floor((rb[0]-wx0)/cw); gx1=math.floor((rb[2]-wx0)/cw)
                gy0=math.floor((rb[1]-wy0)/ch); gy1=math.floor((rb[3]-wy0)/ch)
                touched=[(gx,gy) for gy in range(gy0,gy1+1) for gx in range(gx0,gx1+1)]
                if len(touched)>1 and not convex(ring):
                    raise CompileError(f"province {p.id}: concave ring crosses a chunk boundary; preprocess into convex parts")
                for gx,gy in touched:
                    b=(max(wx0,wx0+gx*cw),max(wy0,wy0+gy*ch),min(wx1,wx0+(gx+1)*cw),min(wy1,wy0+(gy+1)*ch))
                    part=ring if len(touched)==1 else clip_convex(ring,b)
                    if part:
                        grid.setdefault((gx,gy),{}).setdefault(p.id,[p.terrain,[]])[1].append(part)
        for (gx,gy),prov in sorted(grid.items(),key=lambda z:(z[0][1],z[0][0])):
            bounds=(max(wx0,wx0+gx*cw),max(wy0,wy0+gy*ch),min(wx1,wx0+(gx+1)*cw),min(wy1,wy0+(gy+1)*ch))
            frags=[(pid,v[0],v[1]) for pid,v in prov.items()]
            data=make_chunk(lod,gx,gy,bounds,frags)
            path=f"chunks/l{lod}/{gx}_{gy}.stgc"
            files[path]=data
            chunks.append((lod,gx,gy,bounds,path,len(data),len(data),zlib.crc32(data)&0xffffffff))
    if not chunks: raise CompileError("no chunks generated")
    # Canonical manifest: fixed header, province directory, terrain table, chunk directory, UTF-8 path table.
    prov_off=MANIFEST_HEADER.size
    terr_off=prov_off+len(provinces)*PROVINCE_REC.size
    dir_off=terr_off+len(terrains)*TERRAIN_REC.size
    path_off=dir_off+len(chunks)*CHUNK_DIR_REC.size
    paths=bytearray(); dirs=[]
    for lod,gx,gy,b,path,enc,dec,crc in chunks:
        encoded=path.encode("utf-8")
        dirs.append((lod,0,0,gx,gy,*b,len(paths),len(encoded),0,enc,dec,crc))
        paths.extend(encoded)
    header=MANIFEST_HEADER.pack(b"STGMAP02",2,80,0,len(provinces),len(terrains),len(chunks),0,
                                wx0,wy0,wx1,wy1,prov_off,terr_off,dir_off)
    manifest=bytearray(header)
    for p in provinces: manifest.extend(PROVINCE_REC.pack(p.id,0))
    for t in terrains: manifest.extend(TERRAIN_REC.pack(*t))
    for d in dirs: manifest.extend(CHUNK_DIR_REC.pack(*d))
    manifest.extend(paths)
    if len(manifest)>0xffffffff: raise CompileError("manifest exceeds 4 GiB")
    files["map.stgmap2"]=bytes(manifest)
    files["topology.stgt"]=bytes(topology)
    return files,{"provinces":len(provinces),"terrains":len(terrains),"chunks":len(chunks),"topology_edges":len(edges)}

def compile_package(input_path,terrain_path,output_dir,cell_width=4.0,cell_height=4.0,precision=6):
    provinces,terrains=load_source(Path(input_path),Path(terrain_path),precision)
    files,summary=build_package(provinces,terrains,cell_width,cell_height,precision)
    out=Path(output_dir); out.parent.mkdir(parents=True,exist_ok=True)
    temp=Path(tempfile.mkdtemp(prefix=out.name+".",dir=out.parent))
    try:
        for rel,data in sorted(files.items()):
            target=temp/rel; target.parent.mkdir(parents=True,exist_ok=True); target.write_bytes(data)
        if out.exists():
            import shutil; shutil.rmtree(out)
        temp.replace(out)
    finally:
        if temp.exists():
            import shutil; shutil.rmtree(temp)
    summary["bytes"]=sum(len(x) for x in files.values())
    return summary

def main(argv=None):
    ap=argparse.ArgumentParser(description="Compile GeoJSON into a chunked STGMAP02 package")
    ap.add_argument("--input",required=True,type=Path); ap.add_argument("--terrains",required=True,type=Path)
    ap.add_argument("--output",required=True,type=Path,help="output package directory")
    ap.add_argument("--cell-width",type=float,default=4.0); ap.add_argument("--cell-height",type=float,default=4.0)
    ap.add_argument("--precision",type=int,default=6)
    a=ap.parse_args(argv)
    if not 0<=a.precision<=9: ap.error("--precision must be 0..9")
    try: s=compile_package(a.input,a.terrains,a.output,a.cell_width,a.cell_height,a.precision)
    except (CompileError,OSError) as e: print(f"STGMAP02 compiler error: {e}",file=sys.stderr); return 2
    print(f"Compiled {s['provinces']} provinces, {s['chunks']} chunks, {s['topology_edges']} directed topology edges ({s['bytes']} bytes) to {a.output}")
    return 0

if __name__=="__main__": raise SystemExit(main())
