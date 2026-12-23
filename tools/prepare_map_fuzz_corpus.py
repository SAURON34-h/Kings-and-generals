#!/usr/bin/env python3
"""Prepare valid binary seeds for the map-reader libFuzzer smoke/nightly job."""
from __future__ import annotations
import argparse
import shutil
from pathlib import Path

def main() -> int:
    parser=argparse.ArgumentParser()
    parser.add_argument("--package-dir",type=Path,required=True)
    parser.add_argument("--output-dir",type=Path,required=True)
    args=parser.parse_args()
    package=args.package_dir
    manifest=package/"map.stgmap2"
    topology=package/"topology.stgt"
    catalog=package/"layers.stglayer"
    chunks=sorted((package/"chunks"/"l0").glob("*.stgc"))
    required=(manifest,topology,catalog)
    missing=[str(path) for path in required if not path.is_file()]
    if missing or not chunks:
        parser.error("package is missing required fuzz seeds: "+", ".join(missing or ["LOD0 chunks"]))
    args.output_dir.mkdir(parents=True,exist_ok=True)
    for name,source in (("manifest",manifest),("topology",topology),("catalog",catalog),("chunk0",chunks[0])):
        shutil.copyfile(source,args.output_dir/name)
    print(f"Prepared four binary-reader seeds in {args.output_dir}")
    return 0

if __name__=="__main__":
    raise SystemExit(main())
