# STGMAP02 compiler

The offline compiler is `tools/stgmap02_compiler.py`. It is separate from the
existing STGMAP01 compiler so current Android assets and tests remain unchanged.

## Build a package

```sh
python3 tools/stgmap02_compiler.py \
  --input assets/maps/examples/large_region_180.geojson \
  --terrains assets/maps/examples/large_region_180.terrains.json \
  --output build/maps/large_region_180.stgmap2 \
  --cell-width 4 --cell-height 4
```

The output directory contains `map.stgmap2`, `topology.stgt`, and independent
`chunks/l0/*.stgc` and `chunks/l1/*.stgc` files. LOD 0 uses the configured
cell size; LOD 1 uses twice that cell size. These are spatial grouping levels,
not yet geometrically simplified LOD meshes. Runtime selection and simplification
remain future work.

## Implemented validation

- Dense stable province IDs, terrain references, finite coordinates and valid
  non-degenerate rings.
- Polygon holes rejected.
- Deterministic little-endian manifest, directed topology and chunk records.
- CRC-32 for topology payload and every complete chunk file.
- Deterministic chunk ordering, relative package paths and per-province fragment
  identity across cells and LODs.
- Convex polygon clipping against cell rectangles.
- Concave rings wholly inside one cell are retained. A concave ring crossing a
  cell boundary is rejected with a clear error. This deliberate limitation
  prevents silent production of invalid/disconnected rings until a robust
  polygon clipping implementation is added.
- Package generation is offline Python tooling; Python is not an Android runtime
  dependency.

## Current limitations

This milestone does **not** implement the C++ STGMAP02 reader, Android asset
streaming, asynchronous I/O, CPU/GPU caches, camera visibility, province picking,
or simplified geometry. STGMAP01 remains the only runtime-readable format until
the native reader and integration tests are complete. The compiler has automated
tests in `tools/tests/test_stgmap02_compiler.py`; CI is the authoritative
execution environment for this repository change.

## Era-map identity

Province IDs in each compiled package are map-local. Compile each historical era partition as its own immutable package/revision. The current compiler does not emit an era catalog or lineage file; use the separate STGLINE01 authoring/validation contract documented in `docs/stgline01-lineage-spec.md`. Do not treat matching numeric IDs across packages as province continuity.
