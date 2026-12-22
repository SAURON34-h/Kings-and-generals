#!/usr/bin/env python3
"""Generate a deterministic 7,000-province synthetic-geography STGMAP01 phone asset."""
from __future__ import annotations

import argparse
import json
import math
import tempfile
from pathlib import Path

from map_compiler import compile_files

TARGET_PROVINCES = 7000
LANDMASS_COUNT = 7
LANDMASS_PROVINCES = 900
ISLAND_GROUP_COUNT = 70
ISLAND_PROVINCES = 10


def landmass_widths(seed: int) -> list[int]:
    widths = [
        30 + round(4.0 * math.sin(y * 0.37 + seed) +
                   3.0 * math.sin(y * 0.19 + seed * 0.7))
        for y in range(30)
    ]
    difference = LANDMASS_PROVINCES - sum(widths)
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


def transformed_point(origin_x: float, origin_y: float, x: int, y: int,
                      style: str, seed: int) -> tuple[float, float]:
    """Continuous vertex transform shared by all provinces in a landmass."""
    phase = seed * 0.71
    if style == "flat":
        return origin_x + x, origin_y + y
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


def terrain_for(style: str, x: int, y: int) -> int:
    if style == "flat":
        return 0
    if style == "upland":
        return 1 if (x + y) % 4 else 2
    if style == "rugged":
        return 2 if (x * 3 + y * 5) % 5 < 2 else 1
    if style == "island":
        return 3 if (x + 2 * y) % 5 == 0 else 0
    return 0 if (x + y) % 3 else 1


def add_province(features: list[dict], province_id: int, points,
                 terrain_id: int, region: str) -> None:
    ring = [[round(x, 6), round(y, 6)] for x, y in points]
    ring.append(ring[0])
    features.append({
        "type": "Feature",
        "id": province_id,
        "properties": {
            "province_id": province_id,
            "owner_id": (province_id * 17) % 24,
            "terrain_id": terrain_id,
            "flags": 0,
            "region": region,
        },
        "geometry": {"type": "Polygon", "coordinates": [ring]},
    })


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    features: list[dict] = []
    province_id = 0
    styles = ("flat", "slanted", "coastal", "rugged",
              "slanted", "flat", "coastal")

    # Each landmass has exactly 900 provinces, but row widths vary to create
    # irregular coastlines instead of seven rectangular blocks.
    for landmass, style in enumerate(styles):
        origin_x = (landmass % 4) * 46.0
        origin_y = (landmass // 4) * 46.0
        widths = landmass_widths(landmass + 3)
        for y, width in enumerate(widths):
            start_x = -width // 2
            for local_x in range(width):
                x = start_x + local_x
                points = [
                    transformed_point(origin_x, origin_y, x, y, style, landmass + 3),
                    transformed_point(origin_x, origin_y, x + 1, y, style, landmass + 3),
                    transformed_point(origin_x, origin_y, x + 1, y + 1, style, landmass + 3),
                    transformed_point(origin_x, origin_y, x, y + 1, style, landmass + 3),
                ]
                terrain = terrain_for(style, x, y)
                add_province(features, province_id, points, terrain,
                             f"landmass_{landmass + 1}")
                province_id += 1

    # Seventy detached island groups, ten provinces each.
    for island in range(ISLAND_GROUP_COUNT):
        group_x, group_y = island % 10, island // 10
        origin_x = 205.0 + group_x * 8.0
        origin_y = group_y * 9.0 - 3.0
        style = "coastal" if island % 2 else "slanted"
        for y in range(2):
            for x in range(5):
                points = [
                    transformed_point(origin_x, origin_y, x, y, style, island + 29),
                    transformed_point(origin_x, origin_y, x + 1, y, style, island + 29),
                    transformed_point(origin_x, origin_y, x + 1, y + 1, style, island + 29),
                    transformed_point(origin_x, origin_y, x, y + 1, style, island + 29),
                ]
                add_province(features, province_id, points,
                             terrain_for("island", x, y),
                             f"island_group_{island + 1}")
                province_id += 1

    if province_id != TARGET_PROVINCES or len(features) != TARGET_PROVINCES:
        raise RuntimeError(f"expected exactly {TARGET_PROVINCES} provinces, got {province_id}")

    terrains = [
        {"id": 0, "movement_cost": 100, "elevation": 0, "flags": 0, "rgba": 0x638B63FF},
        {"id": 1, "movement_cost": 130, "elevation": 350, "flags": 0, "rgba": 0xA2A078FF},
        {"id": 2, "movement_cost": 180, "elevation": 1100, "flags": 0, "rgba": 0x777F88FF},
        {"id": 3, "movement_cost": 220, "elevation": 25, "flags": 0, "rgba": 0xD0C28AFF},
    ]
    with tempfile.TemporaryDirectory(prefix="strategos-7000-") as tmp:
        root = Path(tmp)
        source, terrain_file = root / "map.geojson", root / "terrains.json"
        source.write_text(json.dumps({"type": "FeatureCollection", "features": features},
                                     separators=(",", ":")), encoding="utf-8")
        terrain_file.write_text(json.dumps(terrains), encoding="utf-8")
        summary = compile_files(source, terrain_file, args.output, precision=6)

    if summary["provinces"] != TARGET_PROVINCES:
        raise RuntimeError("generated map did not contain exactly 7,000 provinces")
    print("Generated synthetic geography: " + json.dumps({
        **summary,
        "landmasses": LANDMASS_COUNT,
        "island_groups": ISLAND_GROUP_COUNT,
        "flat_control_landmasses": 2,
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
