# Low-Memory Optimisation and Measurement

## Implemented memory reductions

- Province records and adjacency IDs use contiguous vectors.
- Binary map parsing transfers ownership of decoded arrays into the dataset rather than copying every array a second time.
- Map mesh province outlines reference the existing fill vertices through a compact index buffer; boundary vertex positions and colours are not duplicated.
- The renderer uploads static mesh buffers once per GL surface creation.
- Static maps use `RENDERMODE_WHEN_DIRTY`, avoiding continuous frame rendering when the camera and map are unchanged.

## Memory accounting

`ProvinceMap::MemoryBytes()`, `MapDataset::MemoryBytes()` and `MapRenderMesh::MemoryBytes()` report the capacity-based payload size of their owned vectors.

These figures do not include allocator metadata, object headers, temporary allocations, JNI/Java heap, driver allocations or GPU copies. They are useful for comparing data layouts, not substitutes for Android process memory measurements.

## Synthetic benchmark

The native benchmark constructs a 100,000-province line graph and runs one million adjacency queries. CI prints:
- province count,
- native vector payload bytes,
- graph load time,
- query count and successful query count,
- query time.

### Recorded CI sample

One GitHub Actions Linux run reported:

| Measurement | Result |
|---|---:|
| Provinces | 100,000 |
| Province + adjacency vector capacity | 2,800,000 bytes |
| Graph load | 1,156 microseconds |
| Adjacency queries | 1,000,000 |
| Successful queries | 1,000,000 |
| Query time | 4,710 microseconds |

Benchmark results are runner-specific. They are not an Android performance guarantee.

## 2 GB RAM target

A 2 GB device is a design target, not a claim that every scenario size will fit. Before setting production province limits, measure:
- Android process PSS and native heap,
- Java/Kotlin heap,
- graphics memory and texture/buffer residency,
- peak memory while loading a map,
- frame time while panning and zooming,
- memory after repeated scenario changes.

Test on the actual low-memory device and keep a documented memory budget for map data, render meshes, assets, simulation state and temporary load buffers.
