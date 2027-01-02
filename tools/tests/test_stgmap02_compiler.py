import hashlib
import json
import math
import random
import struct
import tempfile
import unittest
import zlib
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from stgmap02_compiler import (
    MANIFEST_HEADER, CHUNK_DIR_REC, CHUNK_HEADER, EDGE_REC, TOPO_HEADER,
    CompileError, Province, _validate_ring, adjacency, build_package, clip_edge, clip_ring_components, compile_package, load_source, simplify_provinces_shared_boundaries,
)

def sq(x0,y0,x1,y1):
    return [[x0,y0],[x1,y0],[x1,y1],[x0,y1],[x0,y0]]

def feature(pid, ring, terrain=1):
    return {"type":"Feature","properties":{"province_id":pid,"terrain_id":terrain},
            "geometry":{"type":"Polygon","coordinates":[ring]}}

class STGMAP02CompilerTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        self.geo=self.root/"map.geojson"
        self.terr=self.root/"terrains.json"
        self.terr.write_text(json.dumps({"terrains":[{"id":1,"movement_cost":100,"rgba":"778899FF"}]}))
    def source(self,features):
        self.geo.write_text(json.dumps({"type":"FeatureCollection","features":features}))
        return load_source(self.geo,self.terr,6)


    def test_lod_simplification_removes_shared_vertex_from_both_provinces(self):
        left = Province(0, 1, (((0.0,0.0),(1.0,0.0),(1.1,0.5),(1.0,1.0),(0.0,1.0)),), (False,))
        right = Province(1, 1, (((1.0,0.0),(2.0,0.0),(2.0,1.0),(1.0,1.0),(1.1,0.5)),), (False,))
        simplified = simplify_provinces_shared_boundaries([left,right], 0.2)
        self.assertEqual(len(simplified[0].rings[0]), 4)
        self.assertEqual(len(simplified[1].rings[0]), 4)
        self.assertNotIn((1.1,0.5), simplified[0].rings[0])
        self.assertNotIn((1.1,0.5), simplified[1].rings[0])
        self.assertAlmostEqual(
            simplified[0].rings[0][1][0], simplified[1].rings[0][0][0]
        )

    def test_partial_shared_border_links_large_province_to_two_small(self):
        left=sq(0,0,1,2)
        lower=sq(1,0,2,1)
        upper=sq(1,1,2,2)
        ps,ts=self.source([feature(0,left),feature(1,lower),feature(2,upper)])
        edges=adjacency(ps,6)
        self.assertEqual({(e[0],e[1]) for e in edges},
                         {(0,1),(1,0),(0,2),(2,0),(1,2),(2,1)})

    def test_rejects_repeated_vertex(self):
        ring=[[0,0],[1,0],[1,1],[0,1],[1,0],[0,0]]
        with self.assertRaisesRegex(CompileError,"repeated vertex"):
            self.source([feature(0,ring)])

    def test_rejects_adjacent_collinear_backtracking_edges(self):
        ring=[[0,0],[2,0],[1,0],[1,2],[0,2],[0,0]]
        with self.assertRaisesRegex(CompileError,"overlapping adjacent edges"):
            self.source([feature(0,ring)])

    def test_allows_collinear_continuation_along_boundary(self):
        ring=[[0,0],[1,0],[2,0],[2,1],[0,1],[0,0]]
        _validate_ring(ring[:-1], 0, 1_000_000)

    def test_rejects_self_intersection(self):
        ring=[[0,0],[2,2],[0,2],[2,0],[0,0]]
        with self.assertRaisesRegex(CompileError,"self-intersects"):
            self.source([feature(0,ring)])

    def test_4000_vertex_ring_validation(self):
        ring = [
            (math.cos(2 * math.pi * i / 4000),
             math.sin(2 * math.pi * i / 4000))
            for i in range(4000)
        ]
        _validate_ring(ring, 999, 1_000_000)

    def test_slanted_shared_border_tolerates_rounding(self):
        ps,ts=self.source([
            feature(0,[[0,0],[10,10],[0,10],[0,0]]),
            feature(1,[[10,9.999999],[10,0],[0,0],[10,9.999999]]),
        ])
        edges=adjacency(ps,6)
        self.assertEqual({(edge[0],edge[1]) for edge in edges},{(0,1),(1,0)})

    def test_rejects_vertices_collapsed_by_float32_storage(self):
        ring=[[100,100],[100.000001,100],[101,100],
              [101,101],[100,101],[100,100]]
        with self.assertRaisesRegex(CompileError,"float32 conversion"):
            self.source([feature(0,ring)])

    def test_rejects_positive_area_province_overlap(self):
        with self.assertRaisesRegex(CompileError,"positive-area interior overlap"):
            self.source([feature(0,sq(0,0,2,2)),feature(1,sq(1,1,3,3))])

    def test_allows_shared_border_without_interior_overlap(self):
        provinces,terrains=self.source([
            feature(0,sq(0,0,1,1)),feature(1,sq(1,0,2,1))
        ])
        self.assertEqual(len(provinces),2)

    def test_manifest_topology_and_two_lods(self):
        ps,ts=self.source([feature(0,sq(0,0,3,3)),feature(1,sq(3,0,6,3))])
        files,summary=build_package(ps,ts,2,2)
        manifest=files["map.stgmap2"]
        h=MANIFEST_HEADER.unpack_from(manifest)
        self.assertEqual(MANIFEST_HEADER.size,80)
        self.assertEqual(h[0:8],(b"STGMAP02",3,80,0,2,1,summary["chunks"],0))
        self.assertEqual(CHUNK_DIR_REC.size,80)
        first_chunk=next(data for path,data in files.items() if path.endswith(".stgc"))
        first_record=CHUNK_DIR_REC.unpack_from(manifest,80+2*8+1*12)
        self.assertEqual(first_record[-1],hashlib.sha256(first_chunk).digest())
        self.assertGreater(summary["chunks"],0)
        self.assertTrue(any(p.startswith("chunks/l0/") for p in files))
        self.assertTrue(any(p.startswith("chunks/l1/") for p in files))
        topo=files["topology.stgt"]
        th=TOPO_HEADER.unpack_from(topo)
        self.assertEqual(th[0:6],(b"STGTOP02",2,32,2,2,EDGE_REC.size))
        self.assertEqual(zlib.crc32(topo[TOPO_HEADER.size:])&0xffffffff,th[7])
    def test_deterministic_output(self):
        ps,ts=self.source([feature(0,sq(0,0,3,3)),feature(1,sq(3,0,6,3))])
        a,_=build_package(ps,ts,2,2); b,_=build_package(ps,ts,2,2)
        self.assertEqual(a,b)
    def test_collinear_source_vertices_on_rectangle_side_are_cuts(self):
        ring=[[3,4],[7,4],[11,4],[10,7]]
        components=clip_ring_components(ring,(4,4,8,8))
        self.assertEqual(len(components),1)
        clipped=components[0]
        self.assertIn((7.0,4.0),clipped)
        self.assertIn((4.0,4.0),clipped)
        self.assertIn((8.0,4.0),clipped)
        area=abs(sum(
            clipped[i][0]*clipped[(i+1)%len(clipped)][1] -
            clipped[(i+1)%len(clipped)][0]*clipped[i][1]
            for i in range(len(clipped))
        )*0.5)
        self.assertAlmostEqual(area, 36.0/7.0, places=5)

    def test_collinear_side_clipping_is_winding_invariant(self):
        ring=[[3,4],[7,4],[11,4],[10,7]]
        def component_areas(components):
            return sorted(round(abs(sum(
                component[i][0]*component[(i+1)%len(component)][1] -
                component[(i+1)%len(component)][0]*component[i][1]
                for i in range(len(component))
            )*0.5), 5) for component in components)
        forward=component_areas(clip_ring_components(ring,(4,4,8,8)))
        reverse=component_areas(clip_ring_components(list(reversed(ring)),(4,4,8,8)))
        self.assertEqual(forward,reverse)
        self.assertEqual(forward,[round(36.0/7.0,5)])

    def test_concave_crossing_chunk_boundary_is_clipped(self):
        concave=[[0,0],[3,0],[3,1],[1,1],[1,3],[0,3],[0,0]]
        ps,ts=self.source([feature(0,concave)])
        files,summary=build_package(ps,ts,2,2)
        self.assertGreater(summary["chunks"],2)
        self.assertTrue(any(path.startswith("chunks/l0/") for path in files))
        self.assertTrue(any(path.startswith("chunks/l1/") for path in files))
    def test_concave_inside_single_chunk_preserved(self):
        concave=[[0,0],[3,0],[3,1],[1,1],[1,3],[0,3],[0,0]]
        ps,ts=self.source([feature(0,concave)])
        files,_=build_package(ps,ts,4,4)
        self.assertIn("chunks/l0/0_0.stgc",files)
    def test_polygon_hole_is_preserved_as_ring_flag(self):
        outer=sq(0,0,4,4);inner=sq(1,1,2,2)
        provinces,terrains=self.source([{"type":"Feature","properties":{"province_id":0,"terrain_id":1},"geometry":{"type":"Polygon","coordinates":[outer,inner]}}])
        self.assertEqual(provinces[0].ring_holes,(False,True))
        files,_=build_package(provinces,terrains,8,8)
        chunk=next(data for path,data in files.items() if path.endswith(".stgc") and "/l0/" in path)
        header=CHUNK_HEADER.unpack_from(chunk);start=CHUNK_HEADER.size+header[10]*20
        flags=[struct.unpack_from("<I",chunk,start+i*12+8)[0] for i in range(header[11])]
        self.assertEqual(flags,[0,1])

    def test_hole_must_be_strictly_inside_outer_ring(self):
        with self.assertRaisesRegex(CompileError,"strictly contained"):
            self.source([{"type":"Feature","properties":{"province_id":0,"terrain_id":1},"geometry":{"type":"Polygon","coordinates":[sq(0,0,4,4),sq(3,3,5,5)]}}])
    def test_rejects_hole_touching_outer_boundary(self):
        outer=sq(0,0,4,4)
        touching_hole=[[0,1],[1,1],[1,2],[0,2],[0,1]]
        geometry={"type":"Feature","properties":{"province_id":0,"terrain_id":1},
                  "geometry":{"type":"Polygon","coordinates":[outer,touching_hole]}}
        with self.assertRaisesRegex(CompileError,"strictly contained"):
            self.source([geometry])

    def test_rejects_overlapping_holes(self):
        outer=sq(0,0,10,10)
        first=sq(1,1,5,5)
        second=sq(4,4,8,8)
        geometry={"type":"Feature","properties":{"province_id":0,"terrain_id":1},
                  "geometry":{"type":"Polygon","coordinates":[outer,first,second]}}
        with self.assertRaisesRegex(CompileError,"holes must not overlap or nest"):
            self.source([geometry])

    def test_rejects_nested_holes(self):
        outer=sq(0,0,10,10)
        first=sq(1,1,9,9)
        nested=sq(3,3,4,4)
        geometry={"type":"Feature","properties":{"province_id":0,"terrain_id":1},
                  "geometry":{"type":"Polygon","coordinates":[outer,first,nested]}}
        with self.assertRaisesRegex(CompileError,"holes must not overlap or nest"):
            self.source([geometry])

    def test_rejects_overlapping_multipolygon_components_in_same_province(self):
        first=[sq(0,0,3,3)]
        second=[sq(2,2,4,4)]
        geometry={"type":"Feature","properties":{"province_id":0,"terrain_id":1},
                  "geometry":{"type":"MultiPolygon","coordinates":[first,second]}}
        with self.assertRaisesRegex(CompileError,"positive-area interior overlap"):
            self.source([geometry])

    def test_missing_terrain_rejected(self):
        self.geo.write_text(json.dumps({"type":"FeatureCollection","features":[feature(0,sq(0,0,1,1),7)]}))
        with self.assertRaisesRegex(CompileError,"missing terrain"):
            load_source(self.geo,self.terr,6)
    def test_cross_cell_fragment_keeps_stable_province_id(self):
        ps,ts=self.source([feature(0,sq(0,0,5,3))])
        files,_=build_package(ps,ts,2,2)
        fragments=[]
        for path,data in files.items():
            if path.endswith(".stgc"):
                h=CHUNK_HEADER.unpack_from(data)
                offset=CHUNK_HEADER.size
                for _ in range(h[10]):
                    fragments.append(struct.unpack_from("<I",data,offset)[0])
                    offset+=20
        self.assertTrue(fragments)
        self.assertEqual(set(fragments),{0})
        self.assertGreater(len(fragments),1)
    def test_organic_200_map_and_embedded_hole_compile(self):
        from generate_organic_200_map import build_features
        self.geo.write_text(json.dumps({"type":"FeatureCollection","features":build_features()}))
        self.terr.write_text(json.dumps({"terrains":[
            {"id":1,"movement_cost":100,"rgba":"78966AFF"},
            {"id":2,"movement_cost":125,"elevation":420,"rgba":"A29A70FF"},
            {"id":3,"movement_cost":175,"elevation":1250,"rgba":"888D91FF"},
            {"id":4,"movement_cost":110,"elevation":20,"rgba":"B8B98AFF"},
        ]}))
        provinces,terrains=load_source(self.geo,self.terr,6)
        self.assertEqual(len(provinces),200)
        self.assertEqual(sum(sum(p.ring_holes) for p in provinces),1)
        files,summary=build_package(provinces,terrains,6,6)
        self.assertEqual(summary["provinces"],200)
        self.assertGreater(summary["chunks"],2)
        self.assertIn("map.stgmap2",files)
        self.assertIn("topology.stgt",files)

    def test_cli_package_output(self):
        self.geo.write_text(json.dumps({"type":"FeatureCollection","features":[feature(0,sq(0,0,1,1))]}))
        out=self.root/"package"
        summary=compile_package(self.geo,self.terr,out,4,4)
        self.assertTrue((out/"map.stgmap2").is_file())
        self.assertTrue((out/"topology.stgt").is_file())
        self.assertEqual(summary["provinces"],1)


    def test_clip_intersections_are_bit_identical_when_shared_edge_is_reversed(self):
        ring=[(0.1234567,0.3333333),(3.9876543,1.7777777),
              (3.5,4.1111111),(0.2,3.8)]
        forward=clip_edge(ring,0,1.2345678,True)
        reverse=clip_edge(list(reversed(ring)),0,1.2345678,True)
        self.assertEqual(set(forward),set(reverse))
        bound=struct.unpack("<f",struct.pack("<f",1.2345678))[0]
        forward_cut={p for p in forward if p[0]==bound}
        reverse_cut={p for p in reverse if p[0]==bound}
        self.assertEqual(forward_cut,reverse_cut)
        self.assertGreaterEqual(len(forward_cut),1)

    def test_package_preserves_all_province_ids_in_each_lod(self):
        ps,ts=self.source([feature(0,sq(0,0,5,3)),feature(1,sq(5,0,10,3))])
        files,_=build_package(ps,ts,2,2)
        seen={0:set(),1:set()}
        for path,data in files.items():
            if not path.endswith(".stgc"): continue
            header=CHUNK_HEADER.unpack_from(data)
            lod=header[2]
            self.assertIn(lod,seen)
            offset=CHUNK_HEADER.size
            for _ in range(header[10]):
                record=struct.unpack_from("<IHHIHHI",data,offset)
                seen[lod].add(record[0])
                offset+=20
        self.assertEqual(seen[0],{0,1})
        self.assertEqual(seen[1],{0,1})

    def test_organic_fixture_shared_segments_are_exactly_reversed(self):
        from generate_organic_200_map import build_features
        from collections import defaultdict
        segments=defaultdict(list)
        for item in build_features():
            ring=item["geometry"]["coordinates"][0][:-1]
            for a,b in zip(ring,ring[1:]+ring[:1]):
                first=(round(a[0],6),round(a[1],6))
                second=(round(b[0],6),round(b[1],6))
                key=tuple(sorted((first,second)))
                direction=1 if (first,second)==key else -1
                segments[key].append(direction)
        shared=[directions for directions in segments.values() if len(directions)==2]
        self.assertGreater(len(shared),1500)
        self.assertTrue(all(sorted(directions)==[-1,1] for directions in shared))
        self.assertTrue(all(len(directions)<=2 for directions in segments.values()))


    def test_concave_clip_emits_disconnected_components_not_a_bridge(self):
        # A U-shaped polygon intersected by this horizontal band has two
        # disconnected arms. A single-ring clip creates a zero-width bridge.
        ring=[(0,0),(6,0),(6,6),(4,6),(4,2),(2,2),(2,6),(0,6)]
        parts=clip_ring_components(ring,(0,3,6,5))
        self.assertEqual(len(parts),2)
        areas=[sum(p[i][0]*p[(i+1)%len(p)][1]-
                   p[(i+1)%len(p)][0]*p[i][1]
                   for i in range(len(p)))*0.5 for p in parts]
        self.assertEqual(sorted(round(a,5) for a in areas),[4.0,4.0])
        self.assertTrue(all(len(set(p))==len(p) for p in parts))

    def test_concave_clip_preserves_winding_for_hole_rings(self):
        ring=[(0,6),(2,6),(2,2),(4,2),(4,6),(6,6),(6,0),(0,0)]
        parts=clip_ring_components(ring,(0,3,6,5))
        self.assertEqual(len(parts),2)
        for part in parts:
            area=sum(part[i][0]*part[(i+1)%len(part)][1]-
                     part[(i+1)%len(part)][0]*part[i][1]
                     for i in range(len(part)))*0.5
            self.assertLess(area,0.0)

    def test_concave_multi_component_clip_is_serialized_as_multiple_outer_rings(self):
        concave=[[0,0],[6,0],[6,6],[4,6],[4,2],[2,2],[2,6],[0,6],[0,0]]
        ps,ts=self.source([feature(0,concave)])
        files,_=build_package(ps,ts,6,3)
        upper=[data for path,data in files.items()
               if path.endswith(".stgc") and "/l0/" in path and path.endswith("0_1.stgc")]
        self.assertTrue(upper)
        header=CHUNK_HEADER.unpack_from(upper[0])
        self.assertEqual(header[11],2)


    def test_concave_notch_tip_touching_chunk_edge_preserves_area(self):
        # The notch tip lies exactly on x=4. Each half intersects the
        # polygon in two components that touch at the single point (4,3).
        ring=[(1,1),(6,1),(6,2),(4,3),(6,4),(6,5),(1,5)]
        left=clip_ring_components(ring,(0,0,4,6))
        right=clip_ring_components(ring,(4,0,8,6))

        def area(parts):
            return sum(abs(sum(part[i][0]*part[(i+1)%len(part)][1]-
                               part[(i+1)%len(part)][0]*part[i][1]
                               for i in range(len(part)))*0.5)
                       for part in parts)

        source_area=abs(sum(ring[i][0]*ring[(i+1)%len(ring)][1]-
                            ring[(i+1)%len(ring)][0]*ring[i][1]
                            for i in range(len(ring)))*0.5)
        self.assertEqual(len(left),1)
        self.assertEqual(len(right),2)
        self.assertAlmostEqual(area(left)+area(right),source_area,places=5)
        self.assertAlmostEqual(source_area,18.0,places=5)


    def test_deterministic_radial_polygon_clipping_properties(self):
        # Radially ordered vertices produce simple star-shaped polygons.
        # Exercise many concave shapes against a complete chunk grid, then
        # reverse winding to check area, component and bounds invariants.
        rng = random.Random(0x57A6E205)
        grid_min, grid_max, cell = 0.0, 10.0, 2.0

        def signed_area(points):
            return 0.5 * sum(
                points[i][0] * points[(i + 1) % len(points)][1] -
                points[(i + 1) % len(points)][0] * points[i][1]
                for i in range(len(points))
            )

        for case in range(96):
            count = rng.randint(7, 24)
            phase = rng.random() * 2.0 * math.pi
            angles = [
                phase + 2.0 * math.pi * i / count +
                rng.uniform(-0.18, 0.18) * (2.0 * math.pi / count)
                for i in range(count)
            ]
            ring = []
            for angle in angles:
                radius = rng.uniform(1.0, 4.65)
                ring.append((
                    5.0 + math.cos(angle) * radius,
                    5.0 + math.sin(angle) * radius,
                ))

            source_area = abs(signed_area(ring))
            self.assertGreater(source_area, 1e-5, msg=f"case {case}")
            clipped_area = 0.0
            for y in range(5):
                for x in range(5):
                    rect = (
                        grid_min + x * cell,
                        grid_min + y * cell,
                        grid_min + (x + 1) * cell,
                        grid_min + (y + 1) * cell,
                    )
                    forward = clip_ring_components(ring, rect)
                    reverse = clip_ring_components(list(reversed(ring)), rect)

                    def component_areas(parts):
                        values = []
                        for part in parts:
                            area = abs(signed_area(part))
                            self.assertGreater(area, 1e-9, msg=f"case {case}, rect {rect}")
                            self.assertEqual(len(part), len(set(part)),
                                             msg=f"duplicate clip vertex in case {case}")
                            for px, py in part:
                                self.assertGreaterEqual(px, rect[0] - 1e-6)
                                self.assertLessEqual(px, rect[2] + 1e-6)
                                self.assertGreaterEqual(py, rect[1] - 1e-6)
                                self.assertLessEqual(py, rect[3] + 1e-6)
                            values.append(round(area, 6))
                        return sorted(values)

                    forward_areas = component_areas(forward)
                    reverse_areas = component_areas(reverse)
                    self.assertEqual(
                        forward_areas, reverse_areas,
                        msg=f"winding changed clipped components in case {case}, rect {rect}",
                    )
                    clipped_area += sum(forward_areas)

            self.assertAlmostEqual(
                clipped_area, source_area, delta=max(2e-4, source_area * 2e-5),
                msg=f"chunk-grid clipping did not conserve area in case {case}",
            )


    def test_hole_clipping_across_chunk_grid_conserves_outer_and_hole_area(self):
        outer = sq(0, 0, 8, 8)
        hole = sq(3, 3, 5, 5)
        provinces, terrains = self.source([{
            "type": "Feature",
            "properties": {"province_id": 0, "terrain_id": 1},
            "geometry": {"type": "Polygon", "coordinates": [outer, hole]},
        }])
        files, _ = build_package(provinces, terrains, 2, 2)

        outer_area = 0.0
        hole_area = 0.0
        hole_fragments = 0
        for path, data in files.items():
            if not path.endswith(".stgc") or "/l0/" not in path:
                continue
            header = CHUNK_HEADER.unpack_from(data)
            fragment_count, ring_count, vertex_count = header[10:13]
            ring_offset = CHUNK_HEADER.size + fragment_count * 20
            vertex_offset = ring_offset + ring_count * 12
            vertices = [
                struct.unpack_from("<ff", data, vertex_offset + i * 8)
                for i in range(vertex_count)
            ]
            for index in range(ring_count):
                start, count, flags = struct.unpack_from(
                    "<III", data, ring_offset + index * 12
                )
                points = vertices[start:start + count]
                area = 0.5 * sum(
                    points[i][0] * points[(i + 1) % count][1] -
                    points[(i + 1) % count][0] * points[i][1]
                    for i in range(count)
                )
                self.assertNotEqual(area, 0.0)
                if flags & 1:
                    self.assertLess(area, 0.0, "hole winding must remain clockwise")
                    hole_area += abs(area)
                    hole_fragments += 1
                else:
                    self.assertGreater(area, 0.0, "outer winding must remain counter-clockwise")
                    outer_area += area

        self.assertEqual(hole_fragments, 4)
        self.assertAlmostEqual(outer_area, 64.0, places=4)
        self.assertAlmostEqual(hole_area, 4.0, places=4)
        self.assertAlmostEqual(outer_area - hole_area, 60.0, places=4)

    def test_seeded_multi_hole_clipping_conserves_area_and_is_winding_invariant(self):
        rng = random.Random(0xA57E2026)
        grid_intersections = [
            (2.0, 2.0), (2.0, 6.0), (2.0, 10.0),
            (6.0, 2.0), (6.0, 6.0), (6.0, 10.0),
            (10.0, 2.0), (10.0, 6.0), (10.0, 10.0),
        ]

        def signed_area(points):
            return 0.5 * sum(
                points[i][0] * points[(i + 1) % len(points)][1] -
                points[(i + 1) % len(points)][0] * points[i][1]
                for i in range(len(points))
            )

        for case in range(12):
            centers = rng.sample(grid_intersections, 6)
            holes = []
            expected_hole_area = 0.0
            for cx, cy in centers:
                half_width = rng.uniform(0.2, 0.7)
                half_height = rng.uniform(0.2, 0.7)
                hole = sq(cx - half_width, cy - half_height,
                          cx + half_width, cy + half_height)
                holes.append(hole)
                expected_hole_area += (2.0 * half_width) * (2.0 * half_height)

            outer = sq(0.0, 0.0, 12.0, 12.0)
            feature = {
                "type": "Feature",
                "properties": {"province_id": 0, "terrain_id": 1},
                "geometry": {"type": "Polygon", "coordinates": [outer, *holes]},
            }
            provinces, terrains = self.source([feature])
            files, _ = build_package(provinces, terrains, 2, 2)

            reversed_feature = {
                **feature,
                "geometry": {
                    "type": "Polygon",
                    "coordinates": [list(reversed(outer)), *[
                        list(reversed(hole)) for hole in holes
                    ]],
                },
            }
            reversed_provinces, reversed_terrains = self.source([reversed_feature])
            reversed_files, _ = build_package(reversed_provinces, reversed_terrains, 2, 2)
            def chunk_ring_signature(package):
                signature = {}
                for path, data in package.items():
                    if not path.endswith(".stgc") or "/l0/" not in path:
                        continue
                    fragment_count, ring_count, vertex_count = CHUNK_HEADER.unpack_from(data)[10:13]
                    ring_offset = CHUNK_HEADER.size + fragment_count * 20
                    vertex_offset = ring_offset + ring_count * 12
                    vertices = [
                        struct.unpack_from("<ff", data, vertex_offset + index * 8)
                        for index in range(vertex_count)
                    ]
                    rings = []
                    for ring_index in range(ring_count):
                        start, count, flags = struct.unpack_from(
                            "<III", data, ring_offset + ring_index * 12
                        )
                        area = abs(signed_area(vertices[start:start + count]))
                        rings.append((bool(flags & 1), round(area, 5)))
                    signature[path] = sorted(rings)
                return signature

            self.assertEqual(
                chunk_ring_signature(files), chunk_ring_signature(reversed_files),
                msg=f"per-chunk ring areas changed with winding in case {case}",
            )

            total_outer_area = 0.0
            total_hole_area = 0.0
            hole_fragment_count = 0
            for path, data in files.items():
                if not path.endswith(".stgc") or "/l0/" not in path:
                    continue
                fragment_count, ring_count, vertex_count = CHUNK_HEADER.unpack_from(data)[10:13]
                ring_offset = CHUNK_HEADER.size + fragment_count * 20
                vertex_offset = ring_offset + ring_count * 12
                vertices = [
                    struct.unpack_from("<ff", data, vertex_offset + index * 8)
                    for index in range(vertex_count)
                ]
                for ring_index in range(ring_count):
                    start, count, flags = struct.unpack_from(
                        "<III", data, ring_offset + ring_index * 12
                    )
                    points = vertices[start:start + count]
                    area = signed_area(points)
                    self.assertNotEqual(area, 0.0, msg=f"case {case}, chunk {path}")
                    if flags & 1:
                        self.assertLess(area, 0.0, msg="hole winding must remain clockwise")
                        total_hole_area += abs(area)
                        hole_fragment_count += 1
                    else:
                        self.assertGreater(area, 0.0, msg="outer winding must remain counter-clockwise")
                        total_outer_area += area

            self.assertGreaterEqual(
                hole_fragment_count, len(holes) * 4,
                msg=f"grid-crossing holes were not split into expected fragments in case {case}",
            )
            self.assertAlmostEqual(total_outer_area, 144.0, delta=1e-4, msg=f"case {case}")
            self.assertAlmostEqual(
                total_hole_area, expected_hole_area, delta=1e-4, msg=f"hole area mismatch in case {case}"
            )
            self.assertAlmostEqual(
                total_outer_area - total_hole_area,
                144.0 - expected_hole_area,
                delta=1e-4,
                msg=f"province area not conserved in case {case}",
            )


    def test_concave_multipolygon_components_with_holes_survive_chunk_clipping(self):
        outer_u = [
            (0.0, 0.0), (8.0, 0.0), (8.0, 8.0), (6.0, 8.0),
            (6.0, 2.0), (2.0, 2.0), (2.0, 8.0), (0.0, 8.0),
        ]
        outer_l = [
            (10.0, 0.0), (18.0, 0.0), (18.0, 2.0),
            (12.0, 2.0), (12.0, 8.0), (10.0, 8.0),
        ]
        holes_u = [
            sq(0.5, 3.5, 1.5, 4.5),
            sq(6.5, 3.5, 7.5, 4.5),
        ]
        holes_l = [sq(10.5, 3.5, 11.5, 4.5)]
        polygons = [[outer_u, *holes_u], [outer_l, *holes_l]]

        def signed_area(points):
            return 0.5 * sum(
                points[i][0] * points[(i + 1) % len(points)][1] -
                points[(i + 1) % len(points)][0] * points[i][1]
                for i in range(len(points))
            )

        def ring_signature(package):
            signature = {}
            for path, data in package.items():
                if not path.endswith(".stgc") or "/l0/" not in path:
                    continue
                fragment_count, ring_count, vertex_count = CHUNK_HEADER.unpack_from(data)[10:13]
                ring_offset = CHUNK_HEADER.size + fragment_count * 20
                vertex_offset = ring_offset + ring_count * 12
                vertices = [
                    struct.unpack_from("<ff", data, vertex_offset + index * 8)
                    for index in range(vertex_count)
                ]
                rings = []
                for ring_index in range(ring_count):
                    start, count, flags = struct.unpack_from(
                        "<III", data, ring_offset + ring_index * 12
                    )
                    rings.append((
                        bool(flags & 1),
                        round(abs(signed_area(vertices[start:start + count])), 5),
                    ))
                signature[path] = sorted(rings)
            return signature

        feature = {
            "type": "Feature",
            "properties": {"province_id": 0, "terrain_id": 1},
            "geometry": {"type": "MultiPolygon", "coordinates": polygons},
        }
        provinces, terrains = self.source([feature])
        files, _ = build_package(provinces, terrains, 2, 2)

        reversed_polygons = [
            [list(reversed(ring)) for ring in polygon]
            for polygon in polygons
        ]
        reversed_feature = {
            **feature,
            "geometry": {"type": "MultiPolygon", "coordinates": reversed_polygons},
        }
        reversed_provinces, reversed_terrains = self.source([reversed_feature])
        reversed_files, _ = build_package(reversed_provinces, reversed_terrains, 2, 2)
        self.assertEqual(ring_signature(files), ring_signature(reversed_files))

        expected_outer_area = sum(abs(signed_area(polygon[0])) for polygon in polygons)
        expected_hole_area = sum(abs(signed_area(hole)) for polygon in polygons for hole in polygon[1:])
        total_outer_area = 0.0
        total_hole_area = 0.0
        hole_fragment_count = 0
        outer_fragment_count = 0
        for path, data in files.items():
            if not path.endswith(".stgc") or "/l0/" not in path:
                continue
            fragment_count, ring_count, vertex_count = CHUNK_HEADER.unpack_from(data)[10:13]
            outer_fragment_count += fragment_count
            ring_offset = CHUNK_HEADER.size + fragment_count * 20
            vertex_offset = ring_offset + ring_count * 12
            vertices = [
                struct.unpack_from("<ff", data, vertex_offset + index * 8)
                for index in range(vertex_count)
            ]
            for ring_index in range(ring_count):
                start, count, flags = struct.unpack_from(
                    "<III", data, ring_offset + ring_index * 12
                )
                area = signed_area(vertices[start:start + count])
                self.assertNotEqual(area, 0.0)
                if flags & 1:
                    self.assertLess(area, 0.0)
                    total_hole_area += abs(area)
                    hole_fragment_count += 1
                else:
                    self.assertGreater(area, 0.0)
                    total_outer_area += area

        self.assertGreater(outer_fragment_count, 2)
        self.assertGreaterEqual(hole_fragment_count, 6)
        self.assertAlmostEqual(total_outer_area, expected_outer_area, delta=1e-4)
        self.assertAlmostEqual(total_hole_area, expected_hole_area, delta=1e-4)
        self.assertAlmostEqual(
            total_outer_area - total_hole_area,
            expected_outer_area - expected_hole_area,
            delta=1e-4,
        )


    def test_narrow_l_shaped_feature_conserves_area_across_chunk_grid(self):
        # A narrow but valid corridor crosses several chunk boundaries.
        ring = [
            (0.1, 0.1), (5.9, 0.1), (5.9, 0.14), (1.1, 0.14),
            (1.1, 5.9), (1.06, 5.9), (1.06, 0.14), (0.1, 0.14),
        ]

        def signed_area(points):
            return 0.5 * sum(
                points[i][0] * points[(i + 1) % len(points)][1] -
                points[(i + 1) % len(points)][0] * points[i][1]
                for i in range(len(points))
            )

        source_area = abs(signed_area(ring))
        clipped_area = 0.0
        components = 0
        for y in range(6):
            for x in range(6):
                parts = clip_ring_components(
                    ring, (float(x), float(y), float(x + 1), float(y + 1))
                )
                for part in parts:
                    area = abs(signed_area(part))
                    self.assertGreater(area, 1e-8)
                    self.assertEqual(len(part), len(set(part)))
                    clipped_area += area
                    components += 1

        self.assertGreater(components, 8)
        self.assertAlmostEqual(clipped_area, source_area, delta=1e-5)


    def test_comb_clip_keeps_four_disconnected_components_for_both_windings(self):
        # Four narrow tines connected below the clipping band must remain
        # four independent components when only their upper sections remain.
        ring = [
            (0, 0), (10, 0), (10, 1), (8, 1), (8, 4), (7, 4),
            (7, 1), (6, 1), (6, 4), (5, 4), (5, 1), (4, 1),
            (4, 4), (3, 4), (3, 1), (2, 1), (2, 4), (1, 4),
            (1, 1), (0, 1),
        ]
        bounds = (0.0, 2.0, 10.0, 4.0)

        def component_areas(parts):
            areas = []
            for part in parts:
                self.assertEqual(len(part), len(set(part)))
                areas.append(abs(0.5 * sum(
                    part[i][0] * part[(i + 1) % len(part)][1] -
                    part[(i + 1) % len(part)][0] * part[i][1]
                    for i in range(len(part))
                )))
            return sorted(round(area, 6) for area in areas)

        forward = clip_ring_components(ring, bounds)
        reverse = clip_ring_components(list(reversed(ring)), bounds)
        self.assertEqual(component_areas(forward), [2.0, 2.0, 2.0, 2.0])
        self.assertEqual(component_areas(reverse), [2.0, 2.0, 2.0, 2.0])


    def test_seeded_geometry_mutations_preserve_area_and_winding_invariance(self):
        # Deterministic property-style stress: radial vertex perturbations make
        # valid concave/star-shaped rings with varied local edge lengths. The
        # same geometry is compiled in both source windings across both LODs.
        rng = random.Random(0x5A17C0DE)

        def signed_area(points):
            return 0.5 * sum(
                points[i][0] * points[(i + 1) % len(points)][1] -
                points[(i + 1) % len(points)][0] * points[i][1]
                for i in range(len(points))
            )

        def package_signature(package):
            signature = {}
            totals = {"l0": 0.0, "l1": 0.0}
            for path, data in package.items():
                if not path.endswith(".stgc"):
                    continue
                lod = "l0" if "/l0/" in path else "l1" if "/l1/" in path else None
                if lod is None:
                    continue
                fragment_count, ring_count, vertex_count = CHUNK_HEADER.unpack_from(data)[10:13]
                ring_offset = CHUNK_HEADER.size + fragment_count * 20
                vertex_offset = ring_offset + ring_count * 12
                vertices = [
                    struct.unpack_from("<ff", data, vertex_offset + index * 8)
                    for index in range(vertex_count)
                ]
                rings = []
                for ring_index in range(ring_count):
                    start, count, flags = struct.unpack_from(
                        "<III", data, ring_offset + ring_index * 12
                    )
                    area = signed_area(vertices[start:start + count])
                    self.assertFalse(flags & 1, msg=f"unexpected hole in {path}")
                    self.assertGreater(area, 0.0, msg=f"non-positive outer ring in {path}")
                    rings.append(round(area, 5))
                    totals[lod] += area
                signature[(lod, path)] = sorted(rings)
            return signature, totals

        for case in range(48):
            count = rng.randint(9, 20)
            phase = rng.uniform(-0.2, 0.2)
            points = []
            for index in range(count):
                angle = phase + (2.0 * math.pi * index / count) + rng.uniform(-0.08, 0.08)
                # Independent radius mutations produce concavities while
                # preserving angular order around the common interior point.
                radius = rng.uniform(2.5, 7.0)
                points.append((
                    10.0 + radius * math.cos(angle),
                    10.0 + radius * math.sin(angle),
                ))

            expected_area = abs(signed_area(points))
            ring = [*points, points[0]]
            provinces, terrains = self.source([feature(0, ring)])
            files, _ = build_package(provinces, terrains, 2, 2)

            reversed_ring = [*reversed(points), points[-1]]
            reversed_provinces, reversed_terrains = self.source([feature(0, reversed_ring)])
            reversed_files, _ = build_package(reversed_provinces, reversed_terrains, 2, 2)

            signature, totals = package_signature(files)
            reverse_signature, reverse_totals = package_signature(reversed_files)
            self.assertEqual(
                signature, reverse_signature,
                msg=f"chunk ring signatures changed under winding reversal in case {case}",
            )
            for lod in ("l0", "l1"):
                self.assertAlmostEqual(
                    totals[lod], expected_area, delta=2e-4,
                    msg=f"area not conserved in {lod}, mutation case {case}",
                )
                self.assertAlmostEqual(
                    reverse_totals[lod], expected_area, delta=2e-4,
                    msg=f"reversed area not conserved in {lod}, mutation case {case}",
                )



    def test_translated_concave_multipolygon_holes_clip_on_float32_grid_lines(self):
        dx, dy = 0.06357345995671021, 0.036634930607540694
        outer_u = [
            (0, 0), (8, 0), (8, 8), (6, 8),
            (6, 2), (2, 2), (2, 8), (0, 8),
        ]
        outer_l = [
            (10, 0), (18, 0), (18, 2), (12, 2),
            (12, 8), (10, 8),
        ]
        holes_u = [
            sq(0.5, 3.5, 1.5, 4.5),
            sq(6.5, 3.5, 7.5, 4.5),
        ]
        holes_l = [sq(10.5, 3.5, 11.5, 4.5)]
        polygons = [[outer_u, *holes_u], [outer_l, *holes_l]]
        translated = [
            [[(x + dx, y + dy) for x, y in ring] for ring in polygon]
            for polygon in polygons
        ]
        feature = {
            "type": "Feature",
            "properties": {"province_id": 0, "terrain_id": 1},
            "geometry": {"type": "MultiPolygon", "coordinates": translated},
        }
        provinces, terrains = self.source([feature])
        files, _ = build_package(provinces, terrains, 2, 2)

        totals = {"l0": 0.0, "l1": 0.0}
        for path, data in files.items():
            if not path.endswith(".stgc"):
                continue
            lod = "l0" if "/l0/" in path else "l1" if "/l1/" in path else None
            if lod is None:
                continue
            fragment_count, ring_count, vertex_count = CHUNK_HEADER.unpack_from(data)[10:13]
            ring_offset = CHUNK_HEADER.size + fragment_count * 20
            vertex_offset = ring_offset + ring_count * 12
            vertices = [
                struct.unpack_from("<ff", data, vertex_offset + index * 8)
                for index in range(vertex_count)
            ]
            for ring_index in range(ring_count):
                start, count, flags = struct.unpack_from(
                    "<III", data, ring_offset + ring_index * 12
                )
                area = 0.5 * sum(
                    vertices[start + i][0] * vertices[start + (i + 1) % count][1]
                    - vertices[start + (i + 1) % count][0] * vertices[start + i][1]
                    for i in range(count)
                )
                if flags & 1:
                    self.assertLess(area, 0.0)
                else:
                    self.assertGreater(area, 0.0)
                totals[lod] += area

        self.assertAlmostEqual(totals["l0"], 65.0, delta=2e-4)
        self.assertAlmostEqual(totals["l1"], 65.0, delta=2e-4)



if __name__=="__main__": unittest.main()
