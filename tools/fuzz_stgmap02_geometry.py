#!/usr/bin/env python3
"""Deterministic mutation fuzzer for the offline STGMAP02 geometry compiler.

The seed and failing operation are always reported so a CI failure can be
replayed exactly. This is separate from libFuzzer, which targets binary readers.
"""
from __future__ import annotations

import argparse
import json
import math
import random
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from stgmap02_compiler import CHUNK_HEADER, CompileError, build_package, load_source


def signed_area(points):
    return 0.5 * sum(
        points[i][0] * points[(i + 1) % len(points)][1]
        - points[(i + 1) % len(points)][0] * points[i][1]
        for i in range(len(points))
    )


def valid_mutation(rng, case):
    count = rng.randint(8, 18)
    phase = rng.uniform(-0.2, 0.2)
    points = []
    for index in range(count):
        angle = phase + 2.0 * math.pi * index / count + rng.uniform(-0.07, 0.07)
        radius = rng.uniform(2.5, 7.0)
        points.append((10.0 + radius * math.cos(angle), 10.0 + radius * math.sin(angle)))

    operation = rng.choice(("radial-perturb", "reverse-winding", "rotate-start", "translate", "grid-align"))
    if operation == "reverse-winding":
        points.reverse()
    elif operation == "rotate-start":
        offset = rng.randrange(len(points))
        points = points[offset:] + points[:offset]
    elif operation == "translate":
        dx, dy = rng.uniform(-3.0, 3.0), rng.uniform(-3.0, 3.0)
        points = [(x + dx, y + dy) for x, y in points]
    elif operation == "grid-align":
        # Move one extremum close to a prospective chunk boundary to exercise
        # clipping where vertices and edges nearly coincide with grid lines.
        min_x = min(x for x, _ in points)
        min_y = min(y for _, y in points)
        dx = round(min_x) + rng.choice((-1e-4, 0.0, 1e-4)) - min_x
        dy = round(min_y) + rng.choice((-1e-4, 0.0, 1e-4)) - min_y
        points = [(x + dx, y + dy) for x, y in points]

    return operation, points


def invalid_mutation(rng):
    fixtures = [
        ("self-intersection", {
            "type": "Polygon",
            "coordinates": [[[0, 0], [4, 4], [0, 4], [4, 0], [0, 0]]],
        }),
        ("repeated-vertex", {
            "type": "Polygon",
            "coordinates": [[[0, 0], [4, 0], [4, 4], [2, 2], [0, 4], [4, 0], [0, 0]]],
        }),
        ("zero-length-edge", {
            "type": "Polygon",
            "coordinates": [[[0, 0], [4, 0], [4, 0], [4, 4], [0, 4], [0, 0]]],
        }),
        ("hole-touches-outer", {
            "type": "Polygon",
            "coordinates": [
                [[0, 0], [10, 0], [10, 10], [0, 10], [0, 0]],
                [[0, 2], [2, 2], [2, 4], [0, 4], [0, 2]],
            ],
        }),
        ("overlapping-holes", {
            "type": "Polygon",
            "coordinates": [
                [[0, 0], [10, 0], [10, 10], [0, 10], [0, 0]],
                [[2, 2], [5, 2], [5, 5], [2, 5], [2, 2]],
                [[4, 4], [7, 4], [7, 7], [4, 7], [4, 4]],
            ],
        }),
        ("overlapping-components", {
            "type": "MultiPolygon",
            "coordinates": [
                [[[0, 0], [6, 0], [6, 6], [0, 6], [0, 0]]],
                [[[4, 4], [9, 4], [9, 9], [4, 9], [4, 4]]],
            ],
        }),
    ]
    return rng.choice(fixtures)


def compile_valid(root, points, case, seed):
    ring = [*points, points[0]]
    feature = {
        "type": "Feature",
        "properties": {"province_id": 0, "terrain_id": 1},
        "geometry": {"type": "Polygon", "coordinates": [ring]},
    }
    geo = root / "geometry.geojson"
    geo.write_text(json.dumps({"type": "FeatureCollection", "features": [feature]}))
    provinces, terrains = load_source(geo, root / "terrains.json", 6)
    package, _ = build_package(provinces, terrains, 2, 2)

    expected = abs(signed_area(points))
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
        for ring_index in range(ring_count):
            start, count, flags = struct.unpack_from("<III", data, ring_offset + ring_index * 12)
            if flags & 1:
                raise AssertionError(f"seed={seed} case={case}: unexpected hole ring in valid polygon")
            area = signed_area(vertices[start:start + count])
            if area <= 0.0:
                raise AssertionError(f"seed={seed} case={case}: non-positive clipped ring area")
            totals[lod] += area

    for lod in ("l0", "l1"):
        if not totals[lod]:
            raise AssertionError(f"seed={seed} case={case}: no {lod} fragments emitted")
        if not math.isclose(totals[lod], expected, rel_tol=0.0, abs_tol=5e-4):
            raise AssertionError(
                f"seed={seed} case={case}: {lod} area {totals[lod]} != source {expected}"
            )


def compile_invalid(root, geometry, label, case, seed):
    feature = {
        "type": "Feature",
        "properties": {"province_id": 0, "terrain_id": 1},
        "geometry": geometry,
    }
    geo = root / "geometry.geojson"
    geo.write_text(json.dumps({"type": "FeatureCollection", "features": [feature]}))
    try:
        load_source(geo, root / "terrains.json", 6)
    except CompileError:
        return
    raise AssertionError(f"seed={seed} case={case}: invalid mutation accepted: {label}")


def run(seed, iterations):
    rng = random.Random(seed)
    with tempfile.TemporaryDirectory(prefix="stgmap02-geometry-fuzz-") as temp:
        root = Path(temp)
        (root / "terrains.json").write_text(json.dumps({
            "terrains": [{"id": 1, "movement_cost": 100, "rgba": "778899FF"}]
        }))
        valid_count = 0
        invalid_count = 0
        for case in range(iterations):
            try:
                if rng.random() < 0.75:
                    operation, points = valid_mutation(rng, case)
                    compile_valid(root, points, f"{case}:{operation}", seed)
                    valid_count += 1
                else:
                    label, geometry = invalid_mutation(rng)
                    compile_invalid(root, geometry, label, case, seed)
                    invalid_count += 1
            except Exception as error:
                raise RuntimeError(
                    f"STGMAP02 geometry fuzz failure: seed={seed}, case={case}, "
                    f"valid={valid_count}, invalid={invalid_count}: {error}"
                ) from error
        print(
            f"STGMAP02 geometry mutation fuzz passed: seed={seed}, "
            f"iterations={iterations}, valid={valid_count}, invalid={invalid_count}"
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=lambda value: int(value, 0), default=0x57A7E2027)
    parser.add_argument("--iterations", type=int, default=64)
    args = parser.parse_args()
    if args.iterations <= 0:
        parser.error("--iterations must be positive")
    run(args.seed, args.iterations)


if __name__ == "__main__":
    main()
