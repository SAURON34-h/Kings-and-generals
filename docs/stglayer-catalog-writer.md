# STGLYR01 deterministic writer

## Purpose

`StgLayerCatalogWriter` serializes a validated in-memory layer catalog into deterministic STGLYR01 v1 bytes. It is an offline compiler/build-time utility, not a runtime package writer.

## Validation

Before emitting bytes, the writer validates map-set/era-map/coordinate identity and revision, province count, descriptor identity, supported per-layer data-format versions, required Province, canonical layer IDs, safe unique relative paths, nonzero SHA-256 metadata and present acyclic dependencies.

## Determinism

Input entries may be supplied in any order. The writer normalizes them by stable layer kind and writes strings in a deterministic order: map-set ID, era-map ID, coordinate reference, then layer paths in layer-kind order. Reserved bytes are always zero. Sparse layer sets are supported.

Repeated writes of the same logical catalog must produce identical bytes. The writer builds into a temporary buffer and replaces the caller's destination only after successful serialization; failed writes preserve the original destination.

## Bounds

The serialized catalog is capped at 64 KiB, with no more than five layer records. The existing STGLYR01 v1 header and 64-byte record layout are preserved.

## Scope

The writer returns bytes only. It does not write files, open payload paths, compute payload hashes, publish package directories or perform atomic replacement. The compiler must provide the SHA-256 values after payload generation. Atomic package publication remains a separate implementation step.
