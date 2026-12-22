> **Legacy compatibility note:** The MapBinaryReader/STGMAP01 loading path described below is not used by Android. Its reader and mesh-builder sources are retained for host-side compatibility tests and excluded from Android builds. Android uses the bounded STGMAP02 chunk pipeline documented in [stgmap02-compiler.md](stgmap02-compiler.md).

# Low-memory map pipeline

## Ownership transfer

MapBinaryReader validates the STGMAP01 header and exact payload size before allocating any count-derived arrays. After decoding, it transfers the vectors into MapDataset::LoadOwned instead of copying them into a second set of vectors.

ProvinceMap::LoadOwned and MapDataset::LoadOwned validate candidate data before swapping it into the live object. A failed load therefore leaves the previously loaded dataset intact. Span-based Load APIs remain available for callers that do not own their source buffers.

## Memory accounting

ProvinceMap::MemoryBytes and MapDataset::MemoryBytes report vector capacity multiplied by element size. MapRenderMesh::MemoryBytes reports fill vertex, fill index and boundary index capacities.

These are useful payload-capacity estimates, not exact process RSS: allocator metadata, temporary vectors, GL driver allocations, textures, Kotlin heap objects and GPU-side copies are not included.

## Indexed province outlines

Province fill vertices are reused by province boundary line indices. The old mesh stored two full MapRenderVertex records for every boundary edge; the indexed mesh stores two 32-bit indices per edge. The renderer draws outlines with glDrawElements(GL_LINES, ...).

The reduction applies to CPU mesh storage and uploaded boundary data. It does not remove the fill vertex/index buffers or the GPU's own allocation overhead.

## Reproducible graph benchmark

strategos_map_benchmark constructs a deterministic 100,000-province chain graph, validates it through the move-owned API, and runs one million adjacency queries. CI executes it and prints load time, query time and adjacency memory.

Benchmark numbers are runner-specific and are not a 7,000-province game performance guarantee. Actual map geometry, renderer buffers, Android heap pressure and low-end device behaviour still require profiling on representative hardware.
