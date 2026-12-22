# STGMAP02 camera-visible chunk selection

## Camera bounds
`ComputeCameraVisibleBounds` applies the inverse of the map renderer's transform:
aspect correction, normalized camera pan and zoom. It returns the visible map-space
rectangle. The result is deliberately not clipped to map bounds because camera
views can extend beyond the map when letterboxing or at world edges.

## Chunk selection
`StgMap02ChunkSelector::Build` validates the regular grid metadata in a parsed
STGMAP02 manifest and pre-indexes manifest chunk-directory indices by
(LOD, grid_x, grid_y). Each LOD maintains its own cell dimensions and lookup.

`SelectVisibleChunks` converts camera world bounds into grid coordinates,
intersects the view with the manifest world bounds, and returns only populated
cells. When enabled, it expands the cell range by one grid cell in each
direction, including diagonals, to reduce gaps during camera movement. The
returned indices are stable and sorted by manifest directory index.

Invalid rectangles, unsupported LODs, duplicate grid coordinates and
non-regular chunk-bound metadata are rejected. Views fully outside the map
return an empty result.

## Current integration boundary
This is a native selection primitive and CTest validates it against the
compiler-generated 7,000-province STGMAP02 package. Android does not yet load
STGMAP02, so the selector is not yet driving actual file reads, decoded CPU
cache population, asynchronous worker jobs or OpenGL uploads. The Android stress
app continues to use the 7,000-province STGMAP01 fixture.
