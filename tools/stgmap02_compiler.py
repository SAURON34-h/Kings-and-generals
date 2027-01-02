#!/usr/bin/env python3
"""Deterministic offline GeoJSON -> STGMAP02 package compiler.

Simple concave rings are clipped against spatial cells into zero or more
connected simple rings. Separate components are retained independently rather
than joined by a zero-width bridge. No third-party runtime dependency.
"""
from __future__ import annotations
import argparse, hashlib, json, math, os, struct, sys, tempfile, zlib
from dataclasses import dataclass
from pathlib import Path

from geometry_validation import reject_overlapping_interiors
from typing import Any

MANIFEST_HEADER = struct.Struct("<8sHHIIIIIddddQII")
PROVINCE_REC = struct.Struct("<II")
TERRAIN_REC = struct.Struct("<HHhHI")
CHUNK_DIR_REC = struct.Struct("<BBHii4fIHHIII32s")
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
    ring_holes: tuple[bool,...]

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
    # Adjacent edges may share their endpoint, but may not reverse over the
    # same segment. The non-adjacent sweep below intentionally skips adjacent
    # pairs, so detect collinear backtracking explicitly here.
    for i, current in enumerate(snapped):
        previous = snapped[(i - 1) % n]
        following = snapped[(i + 1) % n]
        incoming = (current[0] - previous[0], current[1] - previous[1])
        outgoing = (following[0] - current[0], following[1] - current[1])
        cross = incoming[0] * outgoing[1] - incoming[1] * outgoing[0]
        dot = incoming[0] * outgoing[0] + incoming[1] * outgoing[1]
        if cross == 0 and dot < 0:
            raise CompileError(
                f"province {province_id}: polygon ring has overlapping adjacent edges"
            )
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

def _point_in_ring(point, ring):
    x,y=point;inside=False
    for i,a in enumerate(ring):
        b=ring[(i+1)%len(ring)]
        cross=(x-a[0])*(b[1]-a[1])-(y-a[1])*(b[0]-a[0])
        dot=(x-a[0])*(b[0]-a[0])+(y-a[1])*(b[1]-a[1])
        length=(b[0]-a[0])**2+(b[1]-a[1])**2
        if abs(cross)<=1e-8 and -1e-8<=dot<=length+1e-8:return True
        if (a[1]>y)!=(b[1]>y) and x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0]:inside=not inside
    return inside

def _rings_intersect(a,b):
    for i,p in enumerate(a):
        q=a[(i+1)%len(a)]
        for j,r in enumerate(b):
            s=b[(j+1)%len(b)]
            if _intersects(p,q,r,s):return True
    return False

def load_source(geojson: Path, terrain_json: Path, precision: int):
    try: doc=json.loads(geojson.read_text(encoding="utf-8"));td=json.loads(terrain_json.read_text(encoding="utf-8"))
    except (OSError,json.JSONDecodeError) as e:raise CompileError(f"cannot read source: {e}") from e
    if not isinstance(doc,dict) or doc.get("type")!="FeatureCollection":raise CompileError("input must be a GeoJSON FeatureCollection")
    features=doc.get("features")
    if not isinstance(features,list) or not features or len(features)>MAX_COUNT:raise CompileError("features must be a non-empty array within the province limit")
    entries=td.get("terrains") if isinstance(td,dict) else td
    if not isinstance(entries,list) or not entries:raise CompileError("terrain definitions must be a non-empty array")
    terrains=[]
    for i,e in enumerate(entries):
        if not isinstance(e,dict):raise CompileError(f"terrain {i} must be an object")
        tid=integer(e.get("id"),f"terrain {i} id",0,65535);rgba=e.get("rgba","808080FF")
        if isinstance(rgba,str):
            rgba=rgba.removeprefix("#")
            if rgba.lower().startswith("0x"):rgba=rgba[2:]
            try:rgba=int(rgba,16)
            except ValueError as ex:raise CompileError(f"invalid rgba for terrain {tid}") from ex
        terrains.append((tid,integer(e.get("movement_cost",100),"movement_cost",0,65535),integer(e.get("elevation",0),"elevation",-32768,32767),integer(e.get("flags",0),"terrain flags",0,65535),integer(rgba,"rgba",0,0xffffffff)))
    terrains.sort()
    if len({t[0] for t in terrains})!=len(terrains):raise CompileError("duplicate terrain id")
    scale=10**precision;provinces=[]
    for n,f in enumerate(features):
        if not isinstance(f,dict) or f.get("type")!="Feature":raise CompileError(f"feature {n} invalid")
        p=f.get("properties");g=f.get("geometry")
        if not isinstance(p,dict) or not isinstance(g,dict):raise CompileError(f"feature {n} missing properties/geometry")
        pid=integer(p.get("province_id",p.get("id",f.get("id"))),f"feature {n} province_id",0,0xffffffff)
        tid=integer(p.get("terrain_id",p.get("terrain")),f"province {pid} terrain",0,65535)
        coords=g.get("coordinates");polys=[coords] if g.get("type")=="Polygon" else coords if g.get("type")=="MultiPolygon" else None
        if not isinstance(polys,list) or not polys:raise CompileError(f"province {pid}: Polygon/MultiPolygon required")
        rings=[];holes=[]
        for poly in polys:
            if not isinstance(poly,list) or not poly:raise CompileError(f"province {pid}: polygon requires an outer ring")
            local=[]
            for ri,raw in enumerate(poly):
                if not isinstance(raw,list):raise CompileError(f"province {pid}: invalid ring")
                pts=[]
                for xy in raw:
                    if not isinstance(xy,(list,tuple)) or len(xy)<2:raise CompileError(f"province {pid}: invalid coordinate")
                    x,y=xy[0],xy[1]
                    if isinstance(x,bool) or isinstance(y,bool) or not isinstance(x,(int,float)) or not isinstance(y,(int,float)) or not math.isfinite(x) or not math.isfinite(y):raise CompileError(f"province {pid}: coordinates must be finite numbers")
                    pts.append((round(float(x)*scale)/scale,round(float(y)*scale)/scale))
                if len(pts)>1 and pts[0]==pts[-1]:pts.pop()
                if len(pts)<3 or len(set(pts))<3:raise CompileError(f"province {pid}: degenerate ring")
                pts=[(struct.unpack("<f",struct.pack("<f",x))[0],struct.unpack("<f",struct.pack("<f",y))[0]) for x,y in pts]
                if len(set(pts))!=len(pts):raise CompileError(f"province {pid}: repeated vertex after float32 conversion")
                _validate_ring(pts,pid,scale)
                area=sum(pts[i][0]*pts[(i+1)%len(pts)][1]-pts[(i+1)%len(pts)][0]*pts[i][1] for i in range(len(pts)))
                if abs(area)<1e-12:raise CompileError(f"province {pid}: zero-area ring")
                is_hole=ri>0
                if (area>0)==is_hole:pts.reverse()
                local.append(tuple(pts));rings.append(tuple(pts));holes.append(is_hole)
            outer=local[0]
            for hole in local[1:]:
                if not all(_point_in_ring(point,outer) for point in hole) or _rings_intersect(outer,hole):
                    raise CompileError(f"province {pid}: hole must be strictly contained by its outer ring")
            for i,hole in enumerate(local[1:]):
                for other in local[i+2:]:
                    if _rings_intersect(hole,other) or _point_in_ring(hole[0],other) or _point_in_ring(other[0],hole):
                        raise CompileError(f"province {pid}: holes must not overlap or nest")
        provinces.append(Province(pid,tid,tuple(rings),tuple(holes)))
    provinces.sort(key=lambda p:p.id)
    if [p.id for p in provinces]!=list(range(len(provinces))):raise CompileError("province IDs must be unique and dense from zero")
    reject_overlapping_interiors(((p.id,r) for p in provinces for r,h in zip(p.rings,p.ring_holes) if not h),scale=scale,error_type=CompileError)
    terrain_ids={t[0] for t in terrains}
    for p in provinces:
        if p.terrain not in terrain_ids:raise CompileError(f"province {p.id} references missing terrain {p.terrain}")
    return provinces,terrains

def convex(points):
    signs=set()
    for i in range(len(points)):
        a,b,c=points[i],points[(i+1)%len(points)],points[(i+2)%len(points)]
        cross=(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0])
        if abs(cross)>1e-10: signs.add(cross>0)
    return len(signs)<=1

def _float32(value):
    stored=struct.unpack("<f",struct.pack("<f",float(value)))[0]
    return 0.0 if stored==0.0 else stored


def _canonical_intersection(first, second, axis, bound):
    # Sort endpoints before arithmetic. Adjacent provinces carry the same
    # shared edge in opposite directions; sorting makes the calculation
    # bit-identical before quantizing to the STGCHK02 float32 coordinate grid.
    a,b=sorted((first,second),key=lambda p:(p[axis],p[1-axis]))
    delta=b[axis]-a[axis]
    if abs(delta)<=1e-20: return None
    t=(bound-a[axis])/delta
    other=a[1-axis]+t*(b[1-axis]-a[1-axis])
    result=[0.0,0.0]
    result[axis]=_float32(bound)
    result[1-axis]=_float32(other)
    return tuple(result)


def clip_edge(points, axis, bound, keep_greater):
    if not points: return []
    out=[]
    def inside(p): return p[axis]>=bound-1e-10 if keep_greater else p[axis]<=bound+1e-10
    prev=points[-1]; pin=inside(prev)
    for cur in points:
        cin=inside(cur)
        if cin != pin:
            intersection=_canonical_intersection(prev,cur,axis,bound)
            if intersection is not None: out.append(intersection)
        if cin: out.append((_float32(cur[0]),_float32(cur[1])))
        prev,pin=cur,cin
    # Canonicalize to the exact float32 coordinates serialized in STGCHK02,
    # then remove duplicate vertices introduced at rectangle corners.
    clean=[]
    for x,y in out:
        point=(_float32(x),_float32(y))
        if not clean or point!=clean[-1]: clean.append(point)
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


def clip_ring_components(points, bounds):
    """Intersect a simple ring with a rectangle, returning every connected ring.

    A single Sutherland-Hodgman vertex walk is not sufficient when a concave
    polygon intersects a rectangle in multiple disconnected components. Build
    each output boundary from clipped source edges and interior rectangle edges.
    """
    x0,y0,x1,y1=bounds
    if len(points)<3 or x1<=x0 or y1<=y0: return []
    source=list(points)
    source_ccw=sum(source[i][0]*source[(i+1)%len(source)][1]-
                   source[(i+1)%len(source)][0]*source[i][1]
                   for i in range(len(source)))>0
    if not source_ccw: source.reverse()

    def snap(p):
        x,y=_float32(p[0]),_float32(p[1])
        if abs(x-x0)<=1e-6: x=_float32(x0)
        elif abs(x-x1)<=1e-6: x=_float32(x1)
        if abs(y-y0)<=1e-6: y=_float32(y0)
        elif abs(y-y1)<=1e-6: y=_float32(y1)
        return (x,y)

    def on_source_boundary(point):
        x,y=point
        for first,second in zip(source,source[1:]+source[:1]):
            cross=(x-first[0])*(second[1]-first[1])-(y-first[1])*(second[0]-first[0])
            dot=(x-first[0])*(second[0]-first[0])+(y-first[1])*(second[1]-first[1])
            length=(second[0]-first[0])**2+(second[1]-first[1])**2
            if abs(cross)<=1e-8 and -1e-8<=dot<=length+1e-8:
                return True
        return False

    segments=set()
    def add_segment(a,b):
        a,b=snap(a),snap(b)
        if a!=b: segments.add((a,b))

    # Clip every source edge with Liang-Barsky, preserving its direction.
    for a,b in zip(source,source[1:]+source[:1]):
        dx,dy=b[0]-a[0],b[1]-a[1]
        lo,hi=0.0,1.0
        for p,q in ((-dx,a[0]-x0),(dx,x1-a[0]),
                    (-dy,a[1]-y0),(dy,y1-a[1])):
            if abs(p)<=1e-20:
                if q<0: lo,hi=1.0,0.0; break
                continue
            t=q/p
            if p<0: lo=max(lo,t)
            else: hi=min(hi,t)
        if lo<=hi:
            first,second=snap((a[0]+lo*dx,a[1]+lo*dy)),snap((a[0]+hi*dx,a[1]+hi*dy))
            # A source edge coincident with a cell side belongs to the
            # intersection boundary only when the polygon interior lies
            # inside this cell. Otherwise it is a zero-area edge touch.
            if first[0]==second[0]==_float32(x0) and b[1]>a[1]:
                continue  # left side; CCW interior is outside the cell
            if first[0]==second[0]==_float32(x1) and b[1]<a[1]:
                continue  # right side; CCW interior is outside the cell
            if first[1]==second[1]==_float32(y0) and b[0]<a[0]:
                continue  # bottom side; CCW interior is outside the cell
            if first[1]==second[1]==_float32(y1) and b[0]>a[0]:
                continue  # top side; CCW interior is outside the cell
            add_segment(first,second)

    # Complete the intersection boundary with rectangle edges inside the ring.
    corners=[(x0,y0),(x1,y0),(x1,y1),(x0,y1)]
    for a,b in zip(corners,corners[1:]+corners[:1]):
        axis=1 if a[1]==b[1] else 0
        bound=a[axis]
        length=b[1-axis]-a[1-axis]
        cuts=[(0.0,snap(a)),(1.0,snap(b))]
        if abs(length)>1e-20:
            # Preserve every snapped source vertex on this rectangle side.
            # Collinear source edges are intentionally excluded from the
            # crossing test below; without their endpoints the side can be
            # emitted as one long edge alongside shorter clipped edges.
            for vertex in source:
                snapped_vertex=snap(vertex)
                if (snapped_vertex[axis]==_float32(bound) and
                    min(a[1-axis],b[1-axis])-1e-9 <= snapped_vertex[1-axis] <=
                    max(a[1-axis],b[1-axis])+1e-9):
                    t=(snapped_vertex[1-axis]-a[1-axis])/length
                    if -1e-9<=t<=1.0+1e-9:
                        cuts.append((max(0.0,min(1.0,t)),snapped_vertex))
            for p,q in zip(source,source[1:]+source[:1]):
                if (p[axis]-bound)*(q[axis]-bound)>0 or p[axis]==q[axis]:
                    continue
                hit=_canonical_intersection(p,q,axis,bound)
                if hit is None: continue
                t=(hit[1-axis]-a[1-axis])/length
                if 1e-9<t<1.0-1e-9: cuts.append((t,snap(hit)))
        cuts.sort(key=lambda item:item[0])
        unique=[]
        for item in cuts:
            if not unique or item[1]!=unique[-1][1]: unique.append(item)
        for (ta,pa),(tb,pb) in zip(unique,unique[1:]):
            if tb-ta<=1e-10: continue
            midpoint=((pa[0]+pb[0])*0.5,(pa[1]+pb[1])*0.5)
            if _point_in_ring(midpoint,source) and not on_source_boundary(midpoint):
                add_segment(pa,pb)

    if not segments: return []

    # A valid intersection can have components that touch at one point
    # (for example, a concave notch tip exactly on a chunk edge). Such a
    # vertex has multiple incoming and outgoing boundary edges. Pair each
    # incoming edge with the outgoing edge immediately clockwise from its
    # reverse ray: this is the planar face-tracing rule that keeps the
    # touching components as separate rings instead of creating a bridge.
    outgoing={}
    incoming={}
    for a,b in segments:
        outgoing.setdefault(a,[]).append(b)
        incoming.setdefault(b,[]).append(a)
    if set(outgoing)!=set(incoming):
        outgoing_only = sorted(set(outgoing) - set(incoming))
        incoming_only = sorted(set(incoming) - set(outgoing))
        boundary_edges = [
            (a, b) for a, b in zip(source, source[1:] + source[:1])
            if (snap(a)[0] == _float32(x0) and snap(b)[0] == _float32(x0))
            or (snap(a)[0] == _float32(x1) and snap(b)[0] == _float32(x1))
            or (snap(a)[1] == _float32(y0) and snap(b)[1] == _float32(y0))
            or (snap(a)[1] == _float32(y1) and snap(b)[1] == _float32(y1))
        ]
        raise CompileError(
            f"rectangle clipping produced an open boundary for {bounds}: "
            f"outgoing-only={outgoing_only[:4]}, incoming-only={incoming_only[:4]}, "
            f"ccw={source_ccw}, boundary-edges={boundary_edges[:8]}"
        )

    successors={}
    tau=2.0*math.pi
    for vertex,ends in outgoing.items():
        starts=incoming[vertex]
        if len(ends)!=len(starts):
            raise CompileError("rectangle clipping produced an unbalanced boundary junction")
        pairs=[]
        for start_point in starts:
            reverse_angle=math.atan2(start_point[1]-vertex[1],
                                     start_point[0]-vertex[0])
            choices=[]
            for end_point in ends:
                outgoing_angle=math.atan2(end_point[1]-vertex[1],
                                           end_point[0]-vertex[0])
                clockwise=(reverse_angle-outgoing_angle)%tau
                choices.append((clockwise,end_point))
            pairs.append((reverse_angle,start_point,sorted(choices)))
        # Greedy minimum-turn matching is deterministic and one-to-one.
        # The ordinary manifold case has one candidate; point-touch junctions
        # are resolved by angular order around the shared coordinate.
        pairs.sort(key=lambda item:(item[0],item[1]))
        unused=set(ends)
        for _,start_point,choices in pairs:
            selected=next((end_point for _,end_point in choices
                           if end_point in unused),None)
            if selected is None:
                raise CompileError("rectangle clipping could not pair a boundary junction")
            unused.remove(selected)
            successors[(start_point,vertex)]=(vertex,selected)

    remaining=set(segments)
    components=[]
    while remaining:
        first=min(remaining)
        start=first[0]
        ring=[start]
        edge=first
        for _ in range(len(segments)+1):
            if edge not in remaining:
                if edge==first: break
                raise CompileError("rectangle clipping produced a repeated boundary edge")
            remaining.remove(edge)
            _,end=edge
            if end==start: break
            ring.append(end)
            edge=successors.get(edge)
            if edge is None:
                raise CompileError("rectangle clipping produced an open boundary")
        else:
            raise CompileError("rectangle clipping did not close a boundary")
        if len(ring)<3: continue
        area=sum(ring[i][0]*ring[(i+1)%len(ring)][1]-
                 ring[(i+1)%len(ring)][0]*ring[i][1]
                 for i in range(len(ring)))*0.5
        if abs(area)<=1e-10: continue
        if not source_ccw: ring.reverse()
        components.append(tuple(ring))
    return components


def ring_bounds(r):
    return min(x for x,y in r),min(y for x,y in r),max(x for x,y in r),max(y for x,y in r)

def adjacency(provinces, precision):
    """Return symmetric neighbours for positive-length shared borders."""
    from segment_adjacency import shared_border_pairs
    outer_only = [Province(p.id,p.terrain,tuple(r for r,h in zip(p.rings,p.ring_holes) if not h),tuple(False for h in p.ring_holes if not h)) for p in provinces]
    pairs = shared_border_pairs(outer_only, precision, CompileError, "id")
    edges = set()
    for a, b in pairs:
        edges.add((a, b, 0, 0, 100))
        edges.add((b, a, 0, 0, 100))
    return sorted(edges)

def make_chunk(lod,gx,gy,bounds,fragments):
    rings=[]; vertices=[]; frecs=[]
    for pid,tid,parts in sorted(fragments,key=lambda x:x[0]):
        first=len(rings)
        for pts,is_hole in parts:
            start=len(vertices); vertices.extend(pts); rings.append((start,len(pts),1 if is_hole else 0))
        frecs.append((pid,tid,0,first,len(parts),0,0))
    raw=bytearray(CHUNK_HEADER.pack(b"STGCHK02",2,lod,0,gx,gy,*bounds,len(frecs),len(rings),len(vertices)))
    for r in frecs: raw.extend(FRAGMENT_REC.pack(*r))
    for r in rings: raw.extend(RING_REC.pack(*r))
    for x,y in vertices:
        raw.extend(VERTEX_REC.pack(x,y))
    if len(raw)>MAX_CHUNK_BYTES: raise CompileError("chunk exceeds 64 MiB limit")
    return bytes(raw)


def simplify_provinces_shared_boundaries(provinces, tolerance, precision=6):
    """Conservatively remove low-error vertices without cracking shared borders.

    A candidate vertex is removed from every ring that uses it. For shared
    vertices, all incident rings must describe the same undirected neighbour
    pair; junctions and ambiguous topology are protected. Every proposed
    removal is checked against ring validity and winding before it is kept.
    """
    if not math.isfinite(tolerance) or tolerance <= 0:
        return list(provinces)
    rings = [[list(ring) for ring in province.rings] for province in provinces]
    owners = [[province.id for _ in province.rings] for province in provinces]

    def distance_to_segment(point, a, b):
        dx, dy = b[0] - a[0], b[1] - a[1]
        length2 = dx * dx + dy * dy
        if length2 <= 1.0e-24:
            return math.hypot(point[0] - a[0], point[1] - a[1])
        t = max(0.0, min(1.0, ((point[0] - a[0]) * dx +
                              (point[1] - a[1]) * dy) / length2))
        return math.hypot(point[0] - (a[0] + t * dx),
                          point[1] - (a[1] + t * dy))

    def area(ring):
        return sum(ring[i][0] * ring[(i + 1) % len(ring)][1] -
                   ring[(i + 1) % len(ring)][0] * ring[i][1]
                   for i in range(len(ring))) * 0.5

    for _pass in range(3):
        occurrences = {}
        for pi, province in enumerate(provinces):
            for ri, ring in enumerate(rings[pi]):
                for vi, point in enumerate(ring):
                    occurrences.setdefault(point, []).append((pi, ri, vi))
        candidates = []
        for point, uses in occurrences.items():
            if len(uses) > 2:
                continue
            neighbours = []
            errors = []
            safe = True
            for pi, ri, vi in uses:
                ring = rings[pi][ri]
                if len(ring) <= 3:
                    safe = False
                    break
                previous, following = ring[(vi - 1) % len(ring)], ring[(vi + 1) % len(ring)]
                neighbours.append(tuple(sorted((previous, following))))
                errors.append(distance_to_segment(point, previous, following))
            if not safe or len(set(neighbours)) != 1:
                continue
            error = max(errors)
            if error <= tolerance:
                candidates.append((error, point))
        if not candidates:
            break
        changed = False
        for _, point in sorted(candidates, key=lambda item: (item[0], item[1])):
            current_uses = []
            for pi, province_rings in enumerate(rings):
                for ri, ring in enumerate(province_rings):
                    if point in ring:
                        current_uses.append((pi, ri, ring.index(point)))
            if not current_uses:
                continue
            neighbour_pairs = []
            for pi, ri, vi in current_uses:
                ring = rings[pi][ri]
                if len(ring) <= 3:
                    neighbour_pairs = []
                    break
                neighbour_pairs.append(tuple(sorted((
                    ring[(vi - 1) % len(ring)], ring[(vi + 1) % len(ring)]))))
            if not neighbour_pairs or len(set(neighbour_pairs)) != 1:
                continue
            replacements = []
            valid = True
            for pi, ri, vi in current_uses:
                ring = rings[pi][ri]
                candidate = ring[:vi] + ring[vi + 1:]
                before, after = area(ring), area(candidate)
                if (len(candidate) < 3 or before == 0 or after == 0 or
                    (before > 0) != (after > 0)):
                    valid = False
                    break
                try:
                    _validate_ring(candidate, provinces[pi].id, 10 ** precision)
                except CompileError:
                    valid = False
                    break
                replacements.append((pi, ri, candidate))
            if valid:
                for pi, ri, candidate in replacements:
                    rings[pi][ri] = candidate
                changed = True
        if not changed:
            break

    result = []
    for pi, province in enumerate(provinces):
        local_rings = rings[pi]
        for ring, is_hole in zip(local_rings, province.ring_holes):
            if abs(area(ring)) < 1.0e-12:
                raise CompileError(f"province {province.id}: simplification collapsed a ring")
        # Preserve hole containment after all coordinated border edits.
        for ri, is_hole in enumerate(province.ring_holes):
            if is_hole:
                outer_index = ri - 1
                while outer_index >= 0 and province.ring_holes[outer_index]:
                    outer_index -= 1
                if outer_index < 0 or not all(
                    _point_in_ring(point, local_rings[outer_index])
                    for point in local_rings[ri]
                ) or _rings_intersect(local_rings[outer_index], local_rings[ri]):
                    raise CompileError(
                        f"province {province.id}: simplification invalidated a hole"
                    )
        result.append(Province(
            province.id, province.terrain,
            tuple(tuple(ring) for ring in local_rings),
            province.ring_holes
        ))
    reject_overlapping_interiors(
        ((p.id, ring) for p in result for ring, hole in zip(p.rings, p.ring_holes)
         if not hole),
        scale=10 ** precision, error_type=CompileError
    )
    return result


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
    lod1_provinces=simplify_provinces_shared_boundaries(
        provinces, min(cell_width,cell_height)*0.0005, precision
    )
    for lod,mult in ((0,1),(1,2)):
        lod_source=provinces if lod==0 else lod1_provinces
        cw,ch=cell_width*mult,cell_height*mult
        grid={}
        for p in lod_source:
            for ring,is_hole in zip(p.rings,p.ring_holes):
                rb=ring_bounds(ring)
                gx0=math.floor((rb[0]-wx0)/cw); gx1=math.floor((rb[2]-wx0)/cw)
                gy0=math.floor((rb[1]-wy0)/ch); gy1=math.floor((rb[3]-wy0)/ch)
                touched=[(gx,gy) for gy in range(gy0,gy1+1) for gx in range(gx0,gx1+1)]
                # Clip simple concave subject rings against each convex rectangular cell.
                # Degenerate results are discarded by clip_convex; integration tests validate fragments.
                for gx,gy in touched:
                    b=(max(wx0,wx0+gx*cw),max(wy0,wy0+gy*ch),min(wx1,wx0+(gx+1)*cw),min(wy1,wy0+(gy+1)*ch))
                    parts=[ring] if len(touched)==1 else clip_ring_components(ring,b)
                    for part in parts:
                        if part:
                            grid.setdefault((gx,gy),{}).setdefault(p.id,[p.terrain,[]])[1].append((part,is_hole))
        for (gx,gy),prov in sorted(grid.items(),key=lambda z:(z[0][1],z[0][0])):
            bounds=(max(wx0,wx0+gx*cw),max(wy0,wy0+gy*ch),min(wx1,wx0+(gx+1)*cw),min(wy1,wy0+(gy+1)*ch))
            frags=[(pid,v[0],v[1]) for pid,v in prov.items()]
            data=make_chunk(lod,gx,gy,bounds,frags)
            path=f"chunks/l{lod}/{gx}_{gy}.stgc"
            files[path]=data
            chunks.append((lod,gx,gy,bounds,path,len(data),len(data),zlib.crc32(data)&0xffffffff,hashlib.sha256(data).digest()))
    if not chunks: raise CompileError("no chunks generated")
    # Canonical manifest: fixed header, province directory, terrain table, chunk directory, UTF-8 path table.
    prov_off=MANIFEST_HEADER.size
    terr_off=prov_off+len(provinces)*PROVINCE_REC.size
    dir_off=terr_off+len(terrains)*TERRAIN_REC.size
    path_off=dir_off+len(chunks)*CHUNK_DIR_REC.size
    paths=bytearray(); dirs=[]
    for lod,gx,gy,b,path,enc,dec,crc,digest in chunks:
        encoded=path.encode("utf-8")
        dirs.append((lod,0,0,gx,gy,*b,len(paths),len(encoded),0,enc,dec,crc,digest))
        paths.extend(encoded)
    header=MANIFEST_HEADER.pack(b"STGMAP02",3,80,0,len(provinces),len(terrains),len(chunks),0,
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
