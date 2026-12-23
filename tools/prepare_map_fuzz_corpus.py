#!/usr/bin/env python3
"""Prepare valid binary seeds for the map-reader libFuzzer smoke/nightly job."""
from __future__ import annotations
import argparse
import shutil
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from stgmap02_compiler import MANIFEST_HEADER,CHUNK_DIR_REC

def main() -> int:
    parser=argparse.ArgumentParser()
    parser.add_argument("--package-dir",type=Path,required=True)
    parser.add_argument("--output-dir",type=Path,required=True)
    args=parser.parse_args()
    package=args.package_dir
    manifest=package/"map.stgmap2"
    topology=package/"topology.stgt"
    catalog=package/"layers.stglayer"
    required=(manifest,topology,catalog)
    missing=[str(path) for path in required if not path.is_file()]
    if missing:
        parser.error("package is missing required fuzz seeds: "+", ".join(missing))
    raw=manifest.read_bytes()
    fields=MANIFEST_HEADER.unpack_from(raw)
    chunk_count=fields[6]
    directory_offset=fields[14]
    if chunk_count<1:
        parser.error("manifest has no chunk records")
    first=CHUNK_DIR_REC.unpack_from(raw,directory_offset)
    path_offset,path_length=first[9],first[10]
    path_table_offset=directory_offset+chunk_count*CHUNK_DIR_REC.size
    relative=(raw[path_table_offset+path_offset:path_table_offset+path_offset+path_length]).decode("utf-8")
    chunk=package/relative
    if not chunk.is_file():
        parser.error("manifest's first chunk payload is missing")
    args.output_dir.mkdir(parents=True,exist_ok=True)
    for name,source in (("manifest",manifest),("topology",topology),("catalog",catalog),("chunk0",chunk)):
        shutil.copyfile(source,args.output_dir/name)
    print(f"Prepared four binary-reader seeds in {args.output_dir}")
    return 0

if __name__=="__main__":
    raise SystemExit(main())
