# Map Layer Contract — A0

**Status:** Architecture contract plus partial C++ in-memory validation. Serialized descriptors and runtime package enforcement are not yet implemented.
**Applies to:** Every immutable era-map package and the Android map renderer.

## 1. Canonical layer identities

| ID | Layer | Owns | Must not own |
|---:|---|---|---|
| 1 | Province | Province polygons, province-local IDs, borders, adjacency and province interaction geometry | Ownership, elevation samples, terrain categories |
| 2 | Topology | Connected physical-feature graphs and feature relationships (river networks, tributaries, junctions, lake connections, mountain-range connectivity) | Height values, terrain classification, political state |
| 3 | Elevation | Height samples/tiles, vertical datum metadata, relief source values | Terrain category IDs, province partition geometry |
| 4 | Terrain | Surface classes, terrain catalog, visual styles and data-driven terrain rule properties | Source elevation values, province ownership |
| 5 | Political | Ownership and political-state overlays keyed by stable province identity | Static province, topology, elevation or terrain geometry |

The renderer may batch draw calls, but storage, schemas, caches, ownership and mutation boundaries remain independent.

## 2. Shared map descriptor

A versioned map descriptor is the only shared root contract. It identifies era-map ID and immutable revision; coordinate reference/projection and world bounds; stable province identity namespace; each layer's canonical ID, schema major/minor version, required/optional status, package-relative manifest path, content digest and declared feature flags; explicit cross-layer dependencies and compatible schema ranges; and per-layer decoded CPU/GPU cache budgets plus maximum in-flight staging bytes.

The C++ `MapDescriptor` currently validates the in-memory identity, canonical layer IDs, required Province layer, package-relative manifest paths, duplicate IDs/paths, supported required major versions, required feature flags and declared CPU/GPU/staging budgets. It does not yet parse serialized descriptor bytes, verify content digests, enforce minor/patch compatibility or validate a complete dependency graph. Package activation must not be considered protected until those steps are implemented.

The descriptor must be validated before loading layer payloads. Paths are package-relative and traversal-safe. Duplicate layer IDs, duplicate paths, unsupported required major versions, invalid digests, incompatible dependencies and budget overflow reject the descriptor.

## 3. Compatibility policy

- Major version changes may alter required fields or semantics and require an explicit reader/migration.
- Minor version changes may add only backward-compatible optional fields/features.
- Patch revisions may correct implementation defects without changing serialized meaning.
- Unknown required feature bits reject. Unknown optional features may be ignored only when explicitly marked optional.
- A reader never guesses a schema from a filename, layer order or payload size.
- Missing required layers reject package activation. Missing optional layers produce an explicit unavailable-layer state; they are not silently fabricated.
- Cross-layer references are validated against the exact era-map ID and revision. Numeric province IDs from different era maps are not interchangeable.
- A layer update must not invalidate or rebuild unrelated layer assets unless its declared dependency graph requires it.

## 4. Cross-layer reference rules

- Every layer manifest binds to one exact era-map ID and map revision.
- Province references use the pair (era_map_id, province_id); never province ID alone across map revisions.
- Topology features may cross province boundaries. Any province association is a reference, not a clipping instruction.
- Elevation uses the shared coordinate reference and explicit vertical datum/sampling semantics.
- Terrain may reference elevation-derived values and topology features through typed IDs, but may not duplicate or mutate source elevation.
- Political state references province identity and is mutable scenario data; it must not be baked into static layer packages.
- Renderer resources are derived caches, never authoritative cross-layer references.

## 5. Runtime lifecycle and memory

Each layer exposes a narrow lifecycle contract: validate descriptor → open manifest → request visible data → decode off render thread → upload on GL-owning thread → publish immutable render snapshot → evict only unleased cache entries. A layer failure is isolated; unrelated valid layers remain available.

Each layer has independently enforceable CPU, GPU and in-flight staging budgets. Shared scheduling coordinates priorities and back-pressure but cannot transfer ownership or silently exceed a layer's budget. Diagnostics must distinguish payload capacity from process RSS and GPU-driver memory.

## 6. Composition contract

Default visual composition is: elevation base/relief → terrain surface styling → topology feature overlays → province fills/borders → political ownership/borders → interaction highlights, labels and UI markers.

Visibility and opacity are per-layer controls. A hidden layer must not be decoded solely for rendering, unless a declared dependent computation explicitly requires it. Interaction picking resolves province identity independently of visual overlay order.

## 7. Required A0 verification

- [~] In-memory descriptor validation rejects duplicate, traversal, incompatible required major/features and over-budget declarations. Serialized parsing and truncation tests remain open.
- [~] Native tests cover supported required schemas, optional unsupported major versions and required unsupported features. Full major/minor/patch compatibility matrix remains open.
- Cross-layer references reject wrong era-map IDs/revisions, unknown province IDs and incompatible coordinate/datum declarations.
- Layer failure isolation leaves unrelated layer state intact.
- Render-order and visibility tests verify deterministic composition without merging ownership.
- Lifecycle tests cover cancellation, context recreation, low-memory eviction and bounded staging.
- Tests use synthetic fixtures only; real-world geography remains deferred.
