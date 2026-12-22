# Map Data Format — STGMAP01

The map core uses a compact little-endian binary container. The reader consumes a byte span; platform-specific file access remains outside the simulation core.

## Header

| Field | Type | Meaning |
|---|---:|---|
| Magic | 8 bytes | ASCII `STGMAP01` |
| Version | u16 | Currently 1 |
| Reserved | u16 | Reserved for future use |
| Province count | u32 | Number of province records |
| Adjacency count | u32 | Number of neighbour IDs |
| Terrain count | u32 | Number of terrain definitions |
| Shape count | u32 | Number of province shape records |
| Ring count | u32 | Number of polygon rings |
| Vertex count | u32 | Number of 2D vertices |

## Record layout

All integers and IEEE-754 floats are little-endian.

- Province: id u32, owner u32, adjacency offset u32, adjacency count u16, terrain id u16, flags u32.
- Adjacency: neighbour province ID u32.
- Terrain: id u16, movement cost u16, elevation i16, flags u16, packed RGBA u32.
- Province shape: province ID u32, ring offset u32, ring count u16, flags u16.
- Ring: vertex offset u32, vertex count u32, flags u32.
- Vertex: x float32, y float32.

## Geometry conventions

A province can contain multiple polygon rings, allowing disconnected islands or pieces. Every ring contains at least three finite 2D points. Ring winding and hole semantics are reserved for the renderer/data-authoring layer; the current loader preserves ring order and flags without interpreting them.

Province shape records are ordered by dense province ID. Terrain definitions are sorted by terrain ID. Province adjacency remains sorted, unique and symmetric. Province ownership can be changed at runtime without rebuilding geometry or adjacency.

## Loading and validation

The reader rejects unsupported versions, malformed counts, truncated input, trailing bytes and invalid geometry/graph references. Counts are capped to avoid unbounded allocations from malformed input. Loading is transactional: the destination is replaced only after all validation succeeds.

The byte format is versioned. Future incompatible changes require a new version and migration strategy.

## Current scope

This release provides the in-memory binary reader and validated data structures. It does not yet provide a map authoring tool, compression, polygon triangulation, spatial index, province hit testing or visual rendering. Those are separate layers.
