#!/usr/bin/env python3
"""Extract the checked-in byte-exact binary vectors into a libFuzzer seed corpus."""
from __future__ import annotations
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCES = {
    "manifest": ROOT / "engine/tests/native/map/stgmap02_manifest_reader_tests.cpp",
    "topology": ROOT / "engine/tests/native/map/stgtop02_topology_reader_tests.cpp",
    "chunk": ROOT / "engine/tests/native/map/stgmap02_chunk_reader_tests.cpp",
    "catalog": ROOT / "engine/tests/native/map/map_layer_catalog_reader_tests.cpp",
}
PATTERN = re.compile(r'golden\\s*=\\s*"([0-9a-fA-F]+)"')

def main() -> int:
    output = ROOT / "build/fuzz/corpus"
    output.mkdir(parents=True, exist_ok=True)
    for name, source in SOURCES.items():
        matches = PATTERN.findall(source.read_text(encoding="utf-8"))
        if not matches:
            raise SystemExit(f"no golden vector found in {source}")
        for index, encoded in enumerate(matches):
            if len(encoded) % 2:
                raise SystemExit(f"odd-length golden vector in {source}")
            (output / f"{name}-{index}").write_bytes(bytes.fromhex(encoded))
    print(f"Generated {len(list(output.iterdir()))} binary fuzz seeds in {output}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
