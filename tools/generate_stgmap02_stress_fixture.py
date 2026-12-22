#!/usr/bin/env python3
"""Generate a deterministic 7,000-province synthetic-geography STGMAP02 fixture.

The fixture is deliberately not a rectangular grid: it contains seven large
landmasses and seventy detached island groups. Shared grid vertices are warped
as a continuous field, producing long slanted borders without cracks.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from stgmap02_compiler import compile_package

TARGET_PROVINCES = 7000
CONTINENT_SIDE = 30
CONTINENT_COUNT = 7
ISLAND_GROUPS = 70
ISLAND_CELLS = 10


def landmass_widths(seed: int) -> list[int]:
    widths = [
        30 + round(4.0 * math.sin(y * 0.37 + seed) +
                   3.0 * math.sin(y * 0.19 + seed * 0.7))
        for y in range(30)
    ]
    difference = 900 - sum(widths)
    index = 0
    while difference:
        slot = index % len(widths)
        if difference > 0 and widths[slot] < 38:
            widths[slot] += 1
            difference -= 1
        elif difference < 0 and widths[slot] > 22:
            widths[slot] -= 1
            difference += 1
        index += 1
    return widths


def terrain_for(kind: str, x: int, y: int) -> int:
    if kind == "island":
        return 4 if (x + 2 * y) % 5 == 0 else 1
    if kind == "flat":
        return 1
    if kind == "upland":
        return 2 if (x + y) % 4 else 3
    if kind == "rugged":
        return 3 if (x * 3 + y * 5) % 5 < 2 else 2
    return 1 if (x + y) % 3 else 2


def transformed_point(origin_x: float, origin_y: float, x: int, y: int,
                      style: str, seed: int) -> tuple[float, float]:
    """Continuous vertex transform; adjacent provinces share exact coordinates."""
    if style == "flat":
        return origin_x + x, origin_y + y
    phase = seed * 0.71
    if style == "slanted":
        return (origin_x + x + 0.17 * y + 0.10 * math.sin(y * 0.31 + phase),
                origin_y + y + 0.07 * x + 0.08 * math.sin(x * 0.23 + phase))
    if style == "coastal":
        return (origin_x + x + 0.22 * math.sin(y * 0.19 + phase),
                origin_y + y + 0.18 * math.sin(x * 0.17 + phase))
    return (origin_x + x + 0.13 * math.sin(y * 0.27 + phase)
            + 0.06 * math.sin((x + y) * 0.11),
            origin_y + y + 0.14 * math.sin(x * 0.21 + phase)
            + 0.05 * math.sin((x - y) * 0.13))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--provinces", type=int, default=TARGET_PROVINCES)
    args = parser.parse_args()
    if args.provinces != TARGET_PROVINCES:
        parser.error("this fixture is fixed at exactly 7,000 provinces")

    work = args.output.parent / (args.output.name + "-source")
    work.mkdir(parents=True, exist_ok=True)
    features = []
    pid = 0
    styles = ("flat", "slanted", "coastal", "rugged", "slanted", "flat", "coastal")

    # Seven 30x30 landmasses: 6,300 provinces. Each has a distinct outline
    # style, terrain mix and orientation; the flat pair is a control region.
    for continent in range(CONTINENT_COUNT):
        ox = (continent % 4) * 42.0
        oy = (continent // 4) * 42.0
        style = styles[continent]
        seed = continent + 3
        widths = landmass_widths(seed)
        for y, width in enumerate(widths):
            start_x = -width // 2
            for local_x in range(width):
                x = start_x + local_x
                points = [
                    transformed_point(ox, oy, x, y, style, seed),
                    transformed_point(ox, oy, x + 1, y, style, seed),
                    transformed_point(ox, oy, x + 1, y + 1, style, seed),
                    transformed_point(ox, oy, x, y + 1, style, seed),
                ]
                ring = [[round(px, 6), round(py, 6)] for px, py in points]
                ring.append(ring[0])
                features.append({
                    "type": "Feature",
                    "properties": {"province_id": pid,
                                   "terrain_id": terrain_for(style, x, y),
                                   "region": f"landmass_{continent + 1}"},
                    "geometry": {"type": "Polygon", "coordinates": [ring]},
                })
                pid += 1

    # Seventy detached 2x5 island groups: 700 provinces. Each group is
    # separated by water-sized gaps and has mildly irregular/slanted borders.
    for island in range(ISLAND_GROUPS):
        gx = island % 10
        gy = island // 10
        ox = 190.0 + gx * 8.0
        oy = gy * 9.0 - 3.0
        style = "coastal" if island % 2 else "slanted"
        for y in range(2):
            for x in range(5):
                points = [
                    transformed_point(ox, oy, x, y, style, island + 29),
                    transformed_point(ox, oy, x + 1, y, style, island + 29),
                    transformed_point(ox, oy, x + 1, y + 1, style, island + 29),
                    transformed_point(ox, oy, x, y + 1, style, island + 29),
                ]
                ring = [[round(px, 6), round(py, 6)] for px, py in points]
                ring.append(ring[0])
                features.append({
                    "type": "Feature",
                    "properties": {"province_id": pid, "terrain_id": terrain_for("island", x, y),
                                   "region": f"island_group_{island + 1}"},
                    "geometry": {"type": "Polygon", "coordinates": [ring]},
                })
                pid += 1

    if pid != TARGET_PROVINCES:
        raise RuntimeError(f"expected {TARGET_PROVINCES} provinces, generated {pid}")

    source = work / "synthetic_geography_7000.geojson"
    terrains = work / "terrains.json"
    source.write_text(json.dumps({"type": "FeatureCollection", "features": features},
                                 separators=(",", ":")), encoding="utf-8")
    terrains.write_text(json.dumps({"terrains": [
        {"id": 1, "movement_cost": 100, "elevation": 0, "flags": 0, "rgba": "8DAA78FF"},
        {"id": 2, "movement_cost": 125, "elevation": 350, "flags": 0, "rgba": "A2A078FF"},
        {"id": 3, "movement_cost": 175, "elevation": 1100, "flags": 0, "rgba": "898B91FF"},
        {"id": 4, "movement_cost": 110, "elevation": 25, "flags": 0, "rgba": "B5B98AFF"},
    ]}), encoding="utf-8")

    summary = compile_package(source, terrains, args.output,
                              cell_width=10.0, cell_height=10.0, precision=6)
    if summary["provinces"] != TARGET_PROVINCES:
        raise RuntimeError("compiler returned an unexpected province count")
    print("Generated synthetic geography: " + json.dumps({
        **summary, "landmasses": CONTINENT_COUNT, "island_groups": ISLAND_GROUPS,
        "flat_control_landmasses": 2, "province_count": TARGET_PROVINCES,
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
