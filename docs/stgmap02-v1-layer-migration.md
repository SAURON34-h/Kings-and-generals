# STGMAP02 v1 to independent-layer migration boundary

## Purpose and compatibility rule

STGMAP02 v1 is a legacy, readable Province-package format. Its embedded terrain data is a compatibility payload, not the target five-layer model. The v1 reader remains available for old maps and test fixtures. No v1 field may be silently repurposed, and no new independent-layer reader may infer new semantics from a v1 field without an explicit conversion rule.

The migration is a versioned package conversion, not an in-place reinterpretation.

## Legacy fields and their destinations

STGMAP02 v1 stores terrain IDs in province chunk fragment records. Its manifest also stores a terrain table containing terrain ID, movement cost, an integer elevation preset, flags and RGBA colour.

| Legacy v1 field | Target owner | Migration rule |
|---|---|---|
| Province IDs and province directory | Province | Preserve stable map-local IDs and exact map identity. |
| Province/chunk geometry and clipping | Province | Preserve geometry and chunk coverage; no terrain attributes remain in the new Province payload. |
| Province adjacency graph / movement-edge links | Province layer's province-topology data | Preserve existing adjacency and special-link semantics. Do not reinterpret these as rivers or physical-feature networks. |
| Fragment terrain ID | Terrain | Convert each legacy terrain assignment into an explicit Terrain-layer class reference over the same covered geometry. Preserve fragment-level coverage; do not collapse to one class per province unless the source proves the province is uniform. |
| Terrain table ID and RGBA | Terrain | Move class identity, material/appearance data and base movement modifiers into the independent Terrain schema. Scenario rules determine how those base modifiers become effective movement costs. |
| Terrain table movement_cost | Terrain class properties, interpreted by scenario movement rules | Preserve it as a base class movement modifier in the Terrain data. Effective movement cost is resolved by era/scenario policy (and later modifiers); it is never a Province or geometry property. |
| Terrain table elevation preset | No direct Elevation equivalent | Treat only as a legacy display/gameplay hint. It is not a physical height sample and must never be promoted into the Elevation layer as real elevation. |
| Terrain table flags | Explicit semantic owner | Each flag must be classified as Terrain material metadata or scenario-rule data. Unknown/ambiguous bits block conversion rather than being copied blindly. |
| Ownership, population and other mutable scenario state | Scenario systems | Keep outside all immutable physical map layers. |

The separate Topology layer represents physical-feature connectivity (rivers, tributaries, lakes and mountain-range networks). It is not a destination for the province adjacency graph already encoded by the legacy province-topology data.

The Elevation layer contains independently sourced continuous height data with an explicit vertical datum. A map without a real elevation source must omit or mark that layer unavailable; legacy terrain elevation presets are not a substitute.

## Target package boundary

A converted package is described by STGLYR01 and contains independently versioned layer payloads:

1. **Province (required):** stable IDs, province geometry, chunk/index data and province adjacency semantics. No terrain IDs, terrain colour table, terrain movement costs or elevation presets.
2. **Topology (optional until its payload format is implemented):** physical-feature networks and connectivity only.
3. **Elevation (optional until real height data exists):** continuous height samples/surfaces plus vertical datum.
4. **Terrain (optional until its payload format is implemented):** categorical surface/material classes and spatial coverage, independent of Province encoding.
5. **Political (scenario/runtime data):** ownership and political styling remain mutable and are not embedded in static Province geometry.

This document defines ownership and conversion constraints, not the binary layout of future layer payloads. Each layer needs its own format specification, reader, version-support table, size budget and tests before it can be activated.

## Identity and versioning

- If conversion preserves the exact province partition and geometry, retain the same era-map ID and era-map revision. The STGLYR01 catalog and individual layer data-format versions identify the new package representation.
- If province boundaries, IDs or partitioning change, publish a new era-map revision and explicit lineage transitions. Never disguise a geography change as a format-only migration.
- Province IDs remain dense and map-local within each immutable revision. They are not globally meaningful across eras.
- The v1 source package remains readable and immutable. Conversion writes a new package; it never edits the v1 files in place.
- A new reader may support both v1 and the independent-layer package, but the selection path must be explicit and version-checked. No fallback may reinterpret unsupported data as another format.

## Deterministic conversion requirements

The offline converter must:

1. Read and fully validate the v1 manifest, terrain table, province directory, topology and every referenced chunk before emitting output.
2. Reject missing terrain references, duplicate IDs, invalid flags without a declared mapping, corrupt chunks and inconsistent cross-file identity.
3. Preserve every province ID, province geometry, hole, adjacency edge and special movement link.
4. Preserve the exact spatial extent associated with each legacy fragment terrain ID when emitting Terrain coverage; report any precision loss explicitly.
5. Emit a mapping report from each legacy terrain ID to its new Terrain class ID and scenario-rule mapping.
6. Never derive Elevation samples from the legacy terrain elevation preset. Require a real elevation source for an Elevation layer.
7. Write deterministic payloads and a deterministic STGLYR01 catalog; hash every payload and publish only after required Province validation succeeds.
8. Produce a conversion report listing omitted optional layers, unmapped fields and any lossy transformations. Silent data loss is a hard failure.

## Acceptance tests before retiring v1 terrain coupling

- Identical v1 input and conversion options produce byte-identical independent-layer packages.
- Province IDs, map identity, geometry bounds, polygon holes and adjacency/special-link sets match the v1 source.
- Province payload schema contains no terrain ID/table, movement-cost field or elevation-preset field.
- Every legacy fragment terrain assignment has exactly one explicit Terrain mapping covering the same source geometry.
- Every legacy movement-cost value has an explicit Terrain-class mapping and documented scenario-rule interpretation; unknown values/flags fail conversion.
- No Elevation layer is emitted from terrain-table elevation presets alone.
- Corrupt or unsupported v1 data cannot produce a published package.
- STGLYR01 preflight verifies the converted payload digests before package readiness.
- A format-only conversion retains era-map identity/revision; a geometry change requires a new revision and lineage record.

## Current status

The ownership boundary and conversion rules are now defined. The converter, new Province payload format, Terrain/Elevation payload formats, Android package reader and runtime activation are not implemented. Keep STGMAP02 v1 intact until those implementations and acceptance tests exist.
