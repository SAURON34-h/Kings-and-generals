#!/usr/bin/env python3
"""Generate and compile a deterministic 7,000-province STGMAP02 stress package."""
from __future__ import annotations
import argparse, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from stgmap02_compiler import compile_package
def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--columns", type=int, default=100)
    parser.add_argument("--rows", type=int, default=70)
    args = parser.parse_args()
    if args.columns < 2 or args.rows < 2 or args.columns * args.rows > 100_000:
        parser.error("grid must be at least 2x2 and contain at most 100,000 provinces")
    work = args.output.parent / (args.output.name + "-source")
    work.mkdir(parents=True, exist_ok=True)
    features = []
    for y in range(args.rows):
        for x in range(args.columns):
            pid = y * args.columns + x
            features.append({"type":"Feature","properties":{"province_id":pid,"terrain_id":1},
                "geometry":{"type":"Polygon","coordinates":[[
                    [x,y],[x+1,y],[x+1,y+1],[x,y+1],[x,y]]]}})
    source, terrains = work / "stress.geojson", work / "terrains.json"
    source.write_text(json.dumps({"type":"FeatureCollection","features":features},
                                 separators=(",",":")), encoding="utf-8")
    terrains.write_text(json.dumps({"terrains":[{"id":1,"movement_cost":100,
        "elevation":0,"flags":0,"rgba":"71869AFF"}]}), encoding="utf-8")
    summary = compile_package(source, terrains, args.output,
                              cell_width=10.0, cell_height=10.0, precision=6)
    if summary["provinces"] != args.columns * args.rows:
        raise RuntimeError("compiler returned an unexpected province count")
    print("Generated stress package: " + json.dumps(summary, sort_keys=True))
    return 0
if __name__ == "__main__":
    raise SystemExit(main())