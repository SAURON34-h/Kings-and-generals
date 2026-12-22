import json
import math
import struct
import tempfile
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from map_compiler import HEADER, PROVINCE, MapCompileError, Province, _validate_simple_ring, compile_map, load_provinces


def feature(province_id, coordinates, terrain=1, owner=0, geometry_type="Polygon"):
    geometry_coordinates = [coordinates] if geometry_type == "Polygon" else coordinates
    return {
        "type": "Feature",
        "properties": {
            "province_id": province_id,
            "owner_id": owner,
            "terrain_id": terrain,
        },
        "geometry": {"type": geometry_type, "coordinates": geometry_coordinates},
    }


def square(x0, y0, x1, y1):
    return [[x0, y0], [x1, y0], [x1, y1], [x0, y1], [x0, y0]]


class MapCompilerTests(unittest.TestCase):
    def setUp(self):
        self.terrains = [{
            "id": 1, "movement_cost": 100, "elevation": 2,
            "flags": 0, "rgba": 0x6080A0FF,
        }]

    def write_geojson(self, features):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        source = Path(temporary.name) / "map.geojson"
        source.write_text(json.dumps({
            "type": "FeatureCollection", "features": features,
        }), encoding="utf-8")
        return source

    def test_compiles_adjacent_provinces_to_native_layout(self):
        source = self.write_geojson([
            feature(0, square(0, 0, 1, 1), owner=3),
            feature(1, square(1, 0, 2, 1), owner=4),
        ])
        provinces = load_provinces(source, precision=6)
        data = compile_map(provinces, self.terrains)
        header = HEADER.unpack_from(data)
        self.assertEqual(header[0:2], (b"STGMAP01", 1))
        self.assertEqual(header[3:9], (2, 2, 1, 2, 2, 8))
        first = PROVINCE.unpack_from(data, HEADER.size)
        second = PROVINCE.unpack_from(data, HEADER.size + PROVINCE.size)
        self.assertEqual((first[3], second[3]), (1, 1))
        adjacency_offset = HEADER.size + 2 * PROVINCE.size
        self.assertEqual(struct.unpack_from("<II", data, adjacency_offset), (1, 0))

    def test_multipolygon_island_parts_are_preserved(self):
        source = self.write_geojson([feature(
            0, [[square(0, 0, 1, 1)], [square(3, 0, 4, 1)]],
            geometry_type="MultiPolygon",
        )])
        data = compile_map(load_provinces(source, 6), self.terrains)
        header = HEADER.unpack_from(data)
        self.assertEqual(header[7:9], (2, 8))


    def test_partial_shared_border_links_one_large_to_two_small(self):
        provinces = [
            Province(0, 0, 1, 0, (tuple(map(tuple, square(0, 0, 1, 2)[:-1])),)),
            Province(1, 0, 1, 0, (tuple(map(tuple, square(1, 0, 2, 1)[:-1])),)),
            Province(2, 0, 1, 0, (tuple(map(tuple, square(1, 1, 2, 2)[:-1])),)),
        ]
        data = compile_map(provinces, self.terrains)
        records = [PROVINCE.unpack_from(data, HEADER.size + i * PROVINCE.size)
                   for i in range(3)]
        self.assertEqual([record[3] for record in records], [2, 2, 2])
        adjacency_offset = HEADER.size + 3 * PROVINCE.size
        self.assertEqual(struct.unpack_from("<IIIIII", data, adjacency_offset),
                         (1, 2, 0, 2, 0, 1))

    def test_rejects_repeated_non_closing_vertex(self):
        ring = [[0, 0], [1, 0], [1, 1], [0, 1], [1, 0], [0, 0]]
        source = self.write_geojson([feature(0, ring)])
        with self.assertRaisesRegex(MapCompileError, "repeated vertex"):
            load_provinces(source, 6)

    def test_4000_vertex_ring_validation(self):
        ring = [
            (round(1_000_000 * math.cos(2 * math.pi * i / 4000)),
             round(1_000_000 * math.sin(2 * math.pi * i / 4000)))
            for i in range(4000)
        ]
        _validate_simple_ring(ring, 999)

    def test_slanted_shared_border_tolerates_rounding(self):
        provinces = [
            Province(0, 0, 1, 0, (((0, 0), (10, 10), (0, 10)),)),
            Province(1, 0, 1, 0, (((10, 9.999999), (10, 0), (0, 0)),)),
        ]
        data = compile_map(provinces, self.terrains)
        first = PROVINCE.unpack_from(data, HEADER.size)
        second = PROVINCE.unpack_from(data, HEADER.size + PROVINCE.size)
        self.assertEqual((first[3], second[3]), (1, 1))

    def test_rejects_vertices_collapsed_by_float32_storage(self):
        ring = [[100, 100], [100.000001, 100], [101, 100],
                [101, 101], [100, 101], [100, 100]]
        source = self.write_geojson([feature(0, ring)])
        with self.assertRaisesRegex(MapCompileError, "float32 conversion"):
            load_provinces(source, 6)

    def test_rejects_self_intersecting_ring(self):
        bow_tie = [[0, 0], [2, 2], [0, 2], [2, 0], [0, 0]]
        source = self.write_geojson([feature(0, bow_tie)])
        with self.assertRaisesRegex(MapCompileError, "self-intersects"):
            load_provinces(source, 6)

    def test_point_contact_does_not_create_adjacency(self):
        provinces = [
            Province(0, 0, 1, 0, (tuple(map(tuple, square(0, 0, 1, 1)[:-1])),)),
            Province(1, 0, 1, 0, (tuple(map(tuple, square(1, 1, 2, 2)[:-1])),)),
        ]
        data = compile_map(provinces, self.terrains)
        first = PROVINCE.unpack_from(data, HEADER.size)
        second = PROVINCE.unpack_from(data, HEADER.size + PROVINCE.size)
        self.assertEqual((first[3], second[3]), (0, 0))

    def test_rejects_positive_area_province_overlap(self):
        source = self.write_geojson([
            feature(0, square(0, 0, 2, 2)),
            feature(1, square(1, 1, 3, 3)),
        ])
        with self.assertRaisesRegex(MapCompileError, "positive-area interior overlap"):
            load_provinces(source, 6)

    def test_allows_shared_border_without_interior_overlap(self):
        source = self.write_geojson([
            feature(0, square(0, 0, 1, 1)),
            feature(1, square(1, 0, 2, 1)),
        ])
        self.assertEqual(len(load_provinces(source, 6)), 2)

    def test_rejects_polygon_holes(self):
        source = self.write_geojson([{
            "type": "Feature",
            "properties": {"province_id": 0, "terrain_id": 1},
            "geometry": {
                "type": "Polygon",
                "coordinates": [square(0, 0, 4, 4), square(1, 1, 2, 2)],
            },
        }])
        with self.assertRaisesRegex(MapCompileError, "holes"):
            load_provinces(source, 6)

    def test_rejects_non_dense_ids(self):
        source = self.write_geojson([
            feature(0, square(0, 0, 1, 1)),
            feature(2, square(1, 0, 2, 1)),
        ])
        with self.assertRaisesRegex(MapCompileError, "dense"):
            load_provinces(source, 6)

    def test_rejects_non_manifold_shared_edge(self):
        provinces = [
            Province(0, 0, 1, 0, (((0, 0), (1, 0), (1, 1), (0, 1)),)),
            Province(1, 0, 1, 0, (((1, 0), (2, 0), (2, 1), (1, 1)),)),
            Province(2, 0, 1, 0, (((1, 0), (2, -1), (2, 0), (1, 1)),)),
        ]
        with self.assertRaisesRegex(MapCompileError, "non-manifold"):
            compile_map(provinces, self.terrains)


if __name__ == "__main__":
    unittest.main()
