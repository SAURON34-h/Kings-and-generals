#!/usr/bin/env python3
"""Generate a deterministic 7,000-province STGMAP01 phone stress asset."""
import argparse
import json
import tempfile
from pathlib import Path
from map_compiler import compile_files

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    features = []
    for y in range(70):
        for x in range(100):
            pid = y * 100 + x
            features.append({
                "type": "Feature", "id": pid,
                "properties": {"province_id": pid, "owner_id": (pid * 17) % 24,
                               "terrain_id": (x // 13 + y // 11) % 4, "flags": 0},
                "geometry": {"type": "Polygon", "coordinates": [[
                    [x, y], [x + 1, y], [x + 1, y + 1], [x, y + 1]
                ]]}
            })
    terrains = [
        {"id": 0, "movement_cost": 100, "elevation": 0, "flags": 0, "rgba": 0x638B63FF},
        {"id": 1, "movement_cost": 130, "elevation": 2, "flags": 0, "rgba": 0xA2A078FF},
        {"id": 2, "movement_cost": 180, "elevation": 8, "flags": 0, "rgba": 0x777F88FF},
        {"id": 3, "movement_cost": 220, "elevation": 1, "flags": 0, "rgba": 0xD0C28AFF}
    ]
    with tempfile.TemporaryDirectory(prefix="strategos-7000-") as tmp:
        root = Path(tmp)
        source, terrain_file = root / "map.geojson", root / "terrains.json"
        source.write_text(json.dumps({"type": "FeatureCollection", "features": features}),
                          encoding="utf-8")
        terrain_file.write_text(json.dumps(terrains), encoding="utf-8")
        summary = compile_files(source, terrain_file, args.output, precision=6)
    if summary["provinces"] != 7000:
        raise RuntimeError("generated map did not contain exactly 7000 provinces")
    print(f"Generated {summary['provinces']} provinces, {summary['bytes']} bytes")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
