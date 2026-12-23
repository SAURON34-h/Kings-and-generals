# Independent map-layer descriptor and runtime contract

**Status:** In-memory descriptor, memory-budget, visibility, render-order and lifecycle contracts. Serialized catalog parsing and renderer integration remain future work.

## Five independent layers

1. **Province:** polygon geometry, map-local province IDs, borders and adjacency.
2. **Elevation:** continuous height samples/surfaces, vertical datum, relief and elevation-derived landforms.
3. **Terrain:** categorical surface classes/materials such as plains, forest, desert, tundra and wetlands. Terrain classification is not elevation.
4. **Hydrography:** connected river networks, tributaries, river mouths, lakes and other water features.
5. **Political:** mutable ownership and political styling/borders.

Mountain ranges are primarily represented by elevation shape plus terrain classification. Named range metadata may be attached as explicit geographic features, but must not duplicate or overwrite elevation/terrain source data. Province boundaries must not split river networks or other continuous physical features.

## Descriptor identity

Each descriptor carries its layer kind, descriptor schema major/minor, map-set ID, immutable era-map ID/revision, coordinate-reference ID, that layer's own data-format major/minor, and province count for map-local reference validation.

All descriptors in one map set agree on map-set ID, era-map ID/revision, coordinate reference and province count. Each layer can evolve its own data format independently. Descriptor schema major 1 is supported; minor evolution may add optional fields only. Unknown major versions are rejected.

The descriptor is separate from the fixed STGMAP02 manifest header. The current implementation does not consume reserved STGMAP02 bytes.

## Cross-layer references

References use the pair (era_map_id, province_id). A non-province layer reference is rejected if its era-map ID differs from the active Province descriptor or its province ID is outside the map-local province count. Numeric IDs are not globally unique across eras.

## Memory budgets

Each layer owns its own CPU cache, GPU cache and staging budget. A shared budget plan validates that the sum of layer allocations does not exceed aggregate CPU, GPU and staging caps. It does not merge caches or imply that the current Province runtime already uses future allocations for other layers.

Budgets are explicit byte counts. Zero allocations are valid for layers not yet implemented. No defaults are declared optimal; actual values must be tuned from measured device use.

## Rendering and visibility contract

Back-to-front passes: Province base/land coverage → Elevation relief → Terrain surface classification → Hydrography → Province borders/interaction geometry → Political ownership/borders → interaction highlights/UI markers. Province visibility controls both its base and border passes.

The in-memory render schedule omits hidden layers while preserving this order. Android currently renders only the Province layer; this contract does not claim that other renderers exist.

## Independent lifecycle

Each layer has its own lifecycle: Unloaded → Loading → Ready, with failure/retry and eviction transitions. A layer failure must not force unrelated layers to fail. Contract tests validate legal transitions and independent visibility/scheduling, not actual asynchronous loading of future layers.

## Not yet implemented

- Serialized catalog schema, parser/writer, checksums/content hashes and atomic package publication.
- Format-specific readers and compatibility matrices for Elevation, Terrain, Hydrography and Political.
- Real shared asynchronous IO scheduler and GL renderer integration.
- Actual per-layer caches and Android visibility controls.
- Elevation, Terrain, Hydrography and Political runtime data/renderers.
