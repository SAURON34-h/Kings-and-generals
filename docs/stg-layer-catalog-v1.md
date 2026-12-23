# STGLYR01 — Versioned layer catalog format

**Status:** v1 metadata reader and regression tests. Separate from the fixed STGMAP02 Province manifest.

## Purpose

STGLYR01 binds independently stored map layers to one immutable map-set/era-map identity. It is metadata only: the reader does not open or decode layer payloads. Province is required; Elevation, Terrain, Topology and Political entries may be optional until their runtime readers exist.

## Binary layout

All integers are little-endian. The total file is capped at 64 KiB. Trailing bytes are rejected.

### 68-byte header

| Field | Type | Meaning |
|---|---:|---|
| Magic | 8 bytes | ASCII `STGLYR01` |
| Format version | u16 | `1` |
| Header bytes | u16 | `68` |
| Flags | u32 | Zero in v1 |
| Layer count | u32 | 1–5 |
| Province count | u32 | 1–4,000,000 |
| Era-map revision | u32 | Nonzero immutable revision |
| Map-set, era-map and coordinate-reference strings | u32/u16 each | Offsets relative to string table, followed by zero reserved u16 |
| Records offset | u32 | Exactly 68 |
| String-table offset | u32 | Immediately after all 64-byte records |
| String-table size | u32 | Ends exactly at file end |
| Total size | u32 | Exact file size |

Identity strings are non-empty, at most 128 bytes, and contain no control bytes or NUL.

### 64-byte layer record

| Field | Type | Meaning |
|---|---:|---|
| Layer kind | u8 | 1 Province, 2 Topology, 3 Elevation, 4 Terrain, 5 Political |
| Flags | u8 | Bit 0 = required; all other bits zero |
| Descriptor schema major/minor | u16/u16 | Descriptor schema version |
| Data format major/minor | u16/u16 | Independent version for this layer payload |
| Dependency mask | u32 | Bit N means dependency on layer kind N+1 |
| Manifest path offset/length | u32/u16 | Relative to string table |
| Reserved | u16 | Zero |
| Payload SHA-256 | 32 bytes | Expected digest of the referenced layer payload |
| Reserved | 10 bytes | Zero |

Records are sorted by increasing layer kind and may not repeat a kind. Province must be present and required. Dependencies may reference only present layers, may not include the layer itself, and must form an acyclic graph.

## Path and integrity rules

Every layer path is safe and relative. Reject absolute paths (including drive-letter paths), colons, backslashes, NUL, empty segments, `.` and `..` segments, and duplicate paths. Validate before any future package-opening operation. The v1 reader never opens paths.

Every payload digest must be nonzero. STGLYR01 stores the expected SHA-256 but its metadata reader does not open payloads. A streaming, allocation-free SHA-256 helper and a bounded `LayerPayloadStream` verifier are implemented. The verifier hashes in 8 KiB chunks, enforces a caller-supplied maximum byte count and rejects digest mismatches; package activation must still open the safe catalog path and call the verifier before activation.

## Compatibility

The reader receives the supported data-format major/minor table from layer readers. A layer major must match exactly and its minor must not exceed that reader's maximum supported minor. Unsupported formats reject the catalog before activation. Older minor versions are accepted under the backward-compatible minor-version policy.

## Bounds and failure behavior

- Maximum catalog size: 64 KiB; maximum layers: five; maximum province count: 4,000,000.
- Identity strings: 128 bytes; layer paths: 1,024 bytes.
- Check all section offsets, lengths and record extents before access, using subtraction-based bounds checks before any addition that could overflow on 32-bit Android.
- Parse into a temporary object; failed reads preserve the caller's destination.
- No filesystem access, decompression, GPU work or allocation based on unchecked counts.

## Deferred

Integration of the SHA-256 helper into package activation, atomic package publication, package activation, shared IO scheduling, runtime layer caches and renderer integration remain separate tasks.
