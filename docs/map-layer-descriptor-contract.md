# Independent map-layer descriptor contract

**Status:** In-memory descriptor and validation contract. Serialized catalog parsing and runtime integration are not implemented yet.

## Purpose

Province geometry, physical geography and political state are independently stored and versioned, but must refer to the same immutable era-map identity and coordinate space. This descriptor is a small catalog-level envelope; it does not modify the fixed STGMAP02 manifest header or consume its reserved bytes.

## Descriptor fields

Each layer descriptor carries:

- Layer kind: Province, Geography or Political.
- Descriptor schema major/minor.
- Map-set ID.
- Era-map ID and immutable revision.
- Coordinate-reference ID.
- The layer's own data-format major/minor.
- Province count for the referenced era map.

Each layer keeps its own data-format version. A Geography format revision must not force a Province or Political format revision.

## Compatibility rules

- Descriptor schema major 1 is supported. An unknown major is rejected.
- Minor revisions are backward-compatible only when new fields are optional and can be ignored by older readers.
- Required-field changes, changed field meaning or incompatible identity semantics require a new major.
- A layer's data-format major is validated by that layer's own reader. The shared descriptor validator does not pretend to know the supported versions of future Geography or Political readers.
- STGMAP02's current fixed manifest remains unchanged. A serialized catalog must be versioned separately.

## Layer-set validation

A coherent layer set:
- contains exactly one Province descriptor;
- contains no more than one descriptor of each layer kind;
- has non-empty map-set, era-map and coordinate-reference identifiers;
- uses one matching era-map ID/revision, map-set ID, coordinate reference and province count across all descriptors;
- uses non-zero descriptor/data-format versions and a non-zero province count.

Geography and Political descriptors may be absent while those layers are not implemented. A Province descriptor is mandatory.

## Cross-layer references

Any province reference from Geography or Political data is map-local and must be interpreted as the pair (era_map_id, province_id). Validation rejects:
- a reference whose era-map ID differs from the Province descriptor;
- a province ID greater than or equal to the Province descriptor's province count.

Numeric province IDs must never be treated as globally unique across eras.

## Not yet implemented

- Serialized catalog schema, reader, checksum/content-hash validation and atomic package publication.
- Per-layer data-format compatibility tables in the corresponding readers.
- Layer-specific CPU/GPU/staging memory budgets and shared renderer scheduling.
- Runtime Geography and Political layers, render-order integration, visibility controls and lifecycle tests.
