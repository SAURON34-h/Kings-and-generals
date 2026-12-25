# STGMAP02 Binary Specification — Draft 2

**Status:** STGMAP02 manifest version 3 is the current compiler output. Version 2 manifests remain readable as legacy packages with CRC-32-only chunk integrity. Version 3 adds a SHA-256 digest to every chunk-directory record; the runtime verifies both CRC-32 and SHA-256 before parsing a chunk. STGTOP02 and STGCHK02 payload layouts are unchanged. Independent Province, Topology, Elevation and Terrain payloads remain separately specified; see `docs/stgmap02-v1-layer-migration.md`.
**Byte order:** Little-endian for all integers and IEEE-754 values.
**Alignment:** Packed records; no implicit padding. Readers must use checked arithmetic before computing offsets or allocating.
**Integrity:** CRC-32/ISO-HDLC (the common reflected CRC-32; polynomial 0xEDB88320, init/xorout 0xFFFFFFFF) plus SHA-256 for every chunk in manifest version 3. Both cover the complete chunk file bytes. Version 2 has CRC-32 only.

## 1. Package layout

A package is a directory or Android asset namespace for exactly one immutable era-map revision. The package's era-map identity is currently supplied by an external scenario/catalog descriptor; the 80-byte manifest header below does not encode that identity. Do not infer identity from province IDs or filesystem order. See `docs/era-map-identity.md` and `docs/stgline01-lineage-spec.md`.

A package is a directory or Android asset namespace:

- `map.stgmap2` — manifest, province directory, terrain table and chunk directory.
- `topology.stgt` — global province graph, independent of geometry.
- `chunks/l<lod>/<x>_<y>.stgc` — independently loadable geometry chunks.

Paths are UTF-8 relative asset paths using forward slashes. Absolute paths, empty segments, `.`, `..`, backslashes, NUL bytes and duplicate normalized paths are invalid. Package readers must resolve paths only within the package root.

## 2. Manifest: map.stgmap2

### 2.1 Fixed header (80 bytes)

| Offset | Type | Field | Rules |
|---:|---|---|---|
| 0 | char[8] | magic | ASCII `STGMAP02` |
| 8 | u16 | version | 2 |
| 10 | u16 | header_bytes | 80 |
| 12 | u32 | feature_flags | Unknown required bits reject |
| 16 | u32 | province_count | 1..4,000,000 for initial implementation |
| 20 | u32 | terrain_count | 1..65,536 |
| 24 | u32 | chunk_count | 1..1,000,000 |
| 28 | u32 | reserved | Must be zero |
| 32 | f64 | world_min_x | Finite |
| 40 | f64 | world_min_y | Finite |
| 48 | f64 | world_max_x | Finite and greater than min_x |
| 56 | f64 | world_max_y | Finite and greater than min_y |
| 64 | u64 | province_dir_offset | Absolute file offset |
| 72 | u32 | terrain_table_offset | Absolute file offset |
| 76 | u32 | chunk_dir_offset | Absolute file offset |

All sections must be in-bounds, non-overlapping, and in canonical order: header, province directory, terrain table, chunk directory, UTF-8 path table. No trailing bytes are permitted. Exact section lengths are derived from the counts and record sizes below. The parser must reject integer overflow before range checks.

### 2.2 Province directory (8 bytes per province)

| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | province_id |
| 4 | u32 | static_flags |

Records are sorted by province_id and IDs are dense from zero within this one era-map package in version 2. Province IDs are map-local: the same numeric ID in another era-map package is a different province unless an explicit lineage document relates them. Within one immutable map revision, IDs are append-only and never recycled or renumbered. A changed province partition requires a new era-map revision. Ownership, population, economy and other scenario state are not stored here.

### 2.3 Terrain table (12 bytes per terrain)

| Offset | Type | Field |
|---:|---|---|
| 0 | u16 | terrain_id |
| 2 | u16 | movement_cost |
| 4 | i16 | elevation |
| 6 | u16 | flags |
| 8 | u32 | rgba (RRGGBBAA) |

Terrain IDs are unique and sorted ascending. Province and chunk terrain references must resolve to an entry.

### 2.4 Chunk directory (48 bytes in version 2; 80 bytes in version 3)

| Offset | Type | Field | Rules |
|---:|---|---|---|
| 0 | u8 | lod | 0=close, 1=regional, 2=overview |
| 1 | u8 | flags | Unknown required bits reject |
| 2 | u16 | reserved | Zero |
| 4 | i32 | grid_x | Signed integer cell coordinate |
| 8 | i32 | grid_y | Signed integer cell coordinate |
| 12 | f32 | min_x | Finite |
| 16 | f32 | min_y | Finite |
| 20 | f32 | max_x | Finite and greater than min_x |
| 24 | f32 | max_y | Finite and greater than min_y |
| 28 | u32 | path_offset | Offset within path table |
| 32 | u16 | path_bytes | UTF-8 byte count, 1..1024 |
| 34 | u16 | reserved2 | Zero |
| 36 | u32 | encoded_bytes | Exact file length |
| 40 | u32 | decoded_bytes | Exact decoded length; bounded before allocation |
| 44 | u32 | crc32 | CRC-32 of complete chunk file |
| 48 | byte[32] | sha256 | SHA-256 of complete chunk file; present only in manifest version 3 |

Chunk keys (lod, grid_x, grid_y) and paths must be unique. Entries are sorted by lod, grid_y, grid_x. Bounds must be contained within world bounds, allowing only a documented float32 rounding tolerance. Both versions store uncompressed chunk files; encoded_bytes must equal decoded_bytes. Version 2 uses 48-byte records and CRC-32 only. Version 3 uses 80-byte records and requires a 32-byte SHA-256 digest after the CRC field. Readers must continue accepting version 2 but must reject a version 3 record with missing or truncated digest bytes. Compression can be introduced only through a versioned feature flag and explicit codec metadata.

## 3. Topology: topology.stgt

### 3.1 Header (32 bytes)

| Offset | Type | Field |
|---:|---|---|
| 0 | char[8] | magic = ASCII `STGTOP02` |
| 8 | u16 | version = 2 |
| 10 | u16 | header_bytes = 32 |
| 12 | u32 | province_count |
| 16 | u32 | directed_edge_count |
| 20 | u32 | edge_record_bytes = 12 |
| 24 | u32 | ring_flags (bit 0 = hole; other bits reserved) |
| 28 | u32 | crc32 of edge payload |

### 3.2 Directed edge records (12 bytes each)

| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | from_province_id |
| 4 | u32 | to_province_id |
| 8 | u8 | edge_type |
| 9 | u8 | flags |
| 10 | u16 | cost_modifier (100 = neutral) |

Edge types: 0 land, 1 sea, 2 strait, 3 canal, 4 river_crossing, 5 impassable. Version 2 stores directed edges; ordinary land adjacency is emitted in both directions. Self-edges, duplicate directed pairs with identical type, invalid province IDs and unknown edge types reject. Special links are authored explicitly and are never inferred from geometric contact. Edge records are sorted by from ID, to ID, type.

## 4. Chunk file: .stgc

### 4.1 Header (48 bytes)

| Offset | Type | Field |
|---:|---|---|
| 0 | char[8] | magic = ASCII `STGCHK02` |
| 8 | u16 | version = 2 |
| 10 | u8 | lod |
| 11 | u8 | flags |
| 12 | i32 | grid_x |
| 16 | i32 | grid_y |
| 20 | f32 | min_x |
| 24 | f32 | min_y |
| 28 | f32 | max_x |
| 32 | f32 | max_y |
| 36 | u32 | fragment_count |
| 40 | u32 | ring_count |
| 44 | u32 | vertex_count |

### 4.2 Fragment records (20 bytes each)

| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | province_id |
| 4 | u16 | terrain_id |
| 6 | u16 | flags |
| 8 | u32 | first_ring |
| 12 | u16 | ring_count |
| 14 | u16 | reserved (zero) |
| 16 | u32 | reserved2 (zero) |

Each fragment belongs to exactly one province and one chunk. A province crossing cells has multiple fragments with the same province_id. Multiple disconnected polygon parts may be represented by multiple fragments. Each fragment begins with an outer ring (flags 0); following rings with flag bit 0 set are holes associated by containment with the smallest enclosing outer ring.

### 4.3 Ring records (12 bytes each)

| Offset | Type | Field |
|---:|---|---|
| 0 | u32 | first_vertex |
| 4 | u32 | vertex_count |
| 8 | u32 | flags (zero in version 2) |

Each ring has at least three vertices. Ring ranges must be in-bounds and non-overlapping; every ring is referenced by exactly one fragment. Every vertex is used by exactly one ring.

### 4.4 Vertex records (8 bytes each)

Two float32 values: x, y. Coordinates are stored in world coordinates in version 2. They are clipped to the chunk's closed bounds by the offline compiler. Adjacent chunks must use bit-identical coordinates along shared grid boundaries after canonical snapping. No runtime clipping is allowed.

Chunk sections occur in canonical order: header, fragment records, ring records, vertex records. File length must equal 48 + 20*fragment_count + 12*ring_count + 8*vertex_count, checked with overflow-safe arithmetic.

## 5. Spatial grid and LOD conventions

The compiler receives explicit `cell_width`, `cell_height`, and world-coordinate origin options. Grid coordinates are:
`grid_x = floor((x - origin_x) / cell_width)`,
`grid_y = floor((y - origin_y) / cell_height)`.
Cells are half-open for ownership of non-boundary points: [min,max) on each axis, except the outermost world edge which is included. Clipped polygon boundary vertices may lie on either adjacent cell's shared edge and must be snapped to the same canonical float32 value.

LOD identifiers are stable: 0 close, 1 regional, 2 overview. LOD thresholds are runtime configuration, not embedded display pixel assumptions. The first compiler milestone may emit only LOD 0 and 1; it must not claim overview support until simplification and province-preservation tests exist.

## 6. Validation and compatibility

- All file sizes, offsets, counts and multiplication/addition operations are checked before reading or allocation.
- All float values and bounds must be finite; min must be strictly less than max.
- Unknown required feature flags, unsupported versions, nonzero reserved fields, invalid UTF-8, path traversal, duplicate keys and trailing bytes reject.
- Every fragment province and terrain reference must exist in the manifest.
- Topology province_count must equal manifest province_count.
- CRC is verified before parsing chunk payloads.
- Version 3 additionally verifies the full-file SHA-256 digest before parsing; CRC-32 is retained for fast accidental-corruption checks and compatibility.
- A bad chunk fails locally; it must not invalidate unrelated chunks.
- STGMAP01 remains a separate supported format. No implicit conversion or reinterpretation is permitted.
- The compiler writes into a temporary package and publishes atomically only after all files and cross-file references validate.

## 7. Required test vectors before implementation is considered complete

1. Minimal one-province, one-chunk package with known byte offsets and CRC.
2. Two adjacent provinces split across a chunk boundary with bit-identical shared clipped coordinates.
3. One disconnected-island province represented by fragments in separate chunks with one stable ID.
4. Same province represented at LOD 0 and LOD 1 with stable identity.
5. Reject truncated header, overflowing counts, overlapping sections, trailing bytes, invalid path traversal, unknown terrain/province references and CRC mismatch.
6. Identical source/options produce byte-identical manifest, topology and chunk files.
7. Concave polygon crossing a cell boundary must either be clipped into valid disconnected pieces by a robust algorithm or rejected with a clear compiler error; it must never be silently emitted as a self-intersecting ring.
