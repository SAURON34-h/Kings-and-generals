# STGMAP02 — Chunked Map Package Design

## Goals

STGMAP02 replaces the monolithic STGMAP01 runtime assumption with a package that can be indexed cheaply and streamed in bounded pieces. It is designed for Android devices with 2 GB RAM. The design borrows the separation of province identity, visual layers, terrain, adjacency and scenario state seen in public grand-strategy map pipelines; it does not copy proprietary game formats or assets.

The first implementation must remain backwards compatible: STGMAP01 stays readable for fixtures and small maps. STGMAP02 is a new format and must have its own reader and validation tests.

## Package layout

A compiled map is a directory/package containing:

- `map.stgmap2`: compact manifest and stable province directory.
- `topology.bin`: global adjacency and special graph-edge metadata.
- `chunks/<lod>/<x>_<y>.stgc`: independently loadable geometry chunks.
- Elevation, Terrain, Hydrography and Political are separate versioned layer packages/catalog entries. They are not embedded in Province geometry chunks.

Android should open the manifest first, then request only chunk files needed by the camera. Chunk files should be independently compressed by the APK/package system. Do not make one compressed monolithic asset and then attempt arbitrary seeking inside it.

## Manifest contents

The Province manifest contains:

1. Eight-byte magic `STGMAP02`, format version and feature flags.
2. Coordinate reference identifier and projected world bounds.
3. A stable province directory keyed by permanent `ProvinceId`. It stores compact scenario-independent identity and static references; mutable ownership and economy values remain in scenario/save state.
4. The v1 terrain table. This is a legacy compatibility table; it is not the final independent Terrain or Elevation layer.
5. A chunk directory. Each entry includes LOD, integer grid coordinate, world-space bounds, relative asset path, encoded byte length, decoded byte length, and content checksum.
6. A topology reference and counts for validation.

Province IDs are permanent across all LODs and all chunks. IDs are appended, never recycled or renumbered after a published scenario uses them.

## Chunk geometry

A chunk contains geometry for one spatial cell and one LOD. Each province fragment carries the stable province ID. A province may have fragments in multiple chunks because it crosses grid boundaries. Chunk boundaries must be clipped during offline compilation, not at runtime.

Each chunk stores local vertex coordinates, ring/triangle data and a compact per-fragment range table. In STGMAP02 v1, a fragment also carries a provisional terrain ID. Preserve this for v1 compatibility, but the final Terrain layer must be spatially independent and must not be encoded as a province attribute. Chunk geometry is immutable. Ownership, selection, supply overlays and other frequently changing state must not be baked into the chunk.

A province that appears at several LODs retains exactly the same ID. Coarser LODs simplify geometry but must preserve a usable province footprint and a mapping to the same province ID. The compiler must reject an LOD fragment that references an unknown province.

## LOD and visibility

Initial LOD bands should be configurable rather than hardcoded to a particular phone resolution:

- Overview: low vertex count, intended for zoomed-out world view.
- Regional: medium detail.
- Close: detailed province borders for local interaction.

The camera selects one LOD per visible region, with hysteresis to prevent rapid switching near thresholds. A small one-cell neighbour margin avoids visible seams while panning. Adjacent chunks at the same LOD must share consistent clipped boundary coordinates.

Do not load all LODs simultaneously. Do not retain all chunk meshes in GPU memory.

## Runtime memory budgets

The streaming layer must expose configurable byte budgets and report current use. Initial conservative defaults for a 2 GB device target:

- Decoded CPU chunk cache: 24 MiB.
- GPU geometry cache: 32 MiB.
- In-flight chunk decode/upload staging: 8 MiB.
- Keep the manifest and compact province/topology tables resident; measure their actual size separately.

These are initial caps, not claims about total application memory or universal optimal values. Eviction must be deterministic least-recently-used, must never evict a chunk currently referenced by a render frame, and must release GPU buffers on the GL thread. Loading and decoding happen off the render thread; GL upload happens on the context-owning thread.

The runtime must gracefully show a lower-detail parent chunk or background while a requested chunk is loading. A failed chunk must not corrupt the rest of the map. Cache pressure must cause eviction or lower-detail fallback, not unbounded allocation.

## Topology and gameplay state

The STGTOP02 topology file stores global province adjacency independently from geometry. This is Province graph topology, not physical elevation, terrain or hydrography. Later it will support typed edges such as land, sea, strait, canal, river crossing and impassable connection. Geometric contact alone must not infer special movement rules.

Mutable simulation state is stored in dense arrays indexed by stable province ID or in a dedicated ID-to-slot mapping if sparse IDs are introduced. Rendering consumes compact per-province overlays/lookup buffers so ownership changes do not require rebuilding static geometry.

## Offline compiler responsibilities

The compiler performs:

- projection validation and world-bounds calculation;
- topology validation and stable-ID checks;
- spatial clipping and chunk assignment;
- geometry simplification for each configured LOD;
- duplicate-fragment and seam checks;
- per-chunk size and checksum generation;
- deterministic output ordering and atomic package publication.

The source GIS data remains authoritative. Never edit compiled chunk binaries by hand. Polygon holes, multipolygons, coastlines and shared boundaries must be handled by a topology-aware preprocessing stage before triangulation. Until holes are supported end-to-end, reject them explicitly rather than silently filling them.

## Implementation sequence

1. Add a format specification and test vectors.
2. Add a compiler mode that emits a manifest and chunk files for the synthetic fixture.
3. Add a C++ manifest reader with strict count, path, bounds and checksum validation.
4. Add chunk decoding and tests, including cross-chunk province fragments and LOD identity.
5. Add a bounded CPU chunk cache.
6. Add Android asset streaming and a bounded GL-thread upload/eviction layer.
7. Add camera-driven visibility/LOD selection and seam tests.
8. Profile on the actual 2 GB handset before increasing province counts or detail.

## Non-goals for the first version

- No custom compression codec; use independently compressed package assets initially.
- No runtime polygon clipping or simplification.
- No mutable political/economic values inside static geometry.
- No guarantee of a specific global province count until real data, geometry density and device profiling establish it.
- No full 3D terrain requirement. The current renderer can remain a 2.5D-styled 2D map while streaming architecture is built.

## Acceptance criteria

STGMAP02 is not complete until:

- the manifest can be loaded without loading geometry chunks;
- a requested chunk can be loaded and validated independently;
- province IDs match across all LODs and cross-cell fragments;
- corrupt/missing chunks fail locally and safely;
- the CPU and GPU caches enforce hard byte budgets;
- camera movement loads visible chunks plus margin and evicts distant chunks;
- automated tests cover boundaries, LOD identity, corruption, eviction and deterministic output;
- Android debug CI passes, followed by physical-device memory and frame-time profiling.


## Layer separation migration note

STGMAP02 v1 currently bundles a terrain ID into each province fragment and stores a terrain definition table in its manifest. That table includes preset elevation and movement-cost values. This is a transitional prototype, not the target architecture: a terrain ID attached to an entire province cannot represent terrain variation inside a province, and a terrain preset is not a continuous elevation surface. Keep the v1 reader compatible. A separately versioned layer catalog must point to independent Elevation and Terrain packages, while movement costs move to scenario/rules data. Do not silently reinterpret v1 fields or add further physical-layer data to the Province package.
