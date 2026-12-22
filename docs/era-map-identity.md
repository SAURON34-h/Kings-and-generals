# Era-specific province maps and identity

**Status:** Architecture contract for the production map pipeline. The current STGMAP02 compiler and runtime do not yet implement era packages or province lineage.

## 1. Scale and era requirements

Strategos Maximum targets approximately **7,000 provinces in a typical full-world era map**. This is a planning target, not a hard format limit. Some eras may contain fewer or more provinces. Province boundaries, counts, and administrative divisions may change substantially between eras.

The engine must not assume that province 412 in one era is the same geographic or political unit as province 412 in another era. A map is a versioned historical dataset, not a single timeless polygon layer.

## 2. Identity model

Use three distinct identity levels:

1. **Map-set identity** — identifies a coherent geography family and coordinate/projection convention.
2. **Era-map identity** — identifies one exact province partition and topology for a specific era or scenario date. It has a stable immutable map ID and content revision/hash.
3. **Province identity** — a dense, map-local ID used for compact arrays and geometry lookup inside that era map.

The canonical runtime key is (era_map_id, province_id). Province IDs are unique only inside their era map. Reusing numeric ID 412 in two era maps is valid and does not imply continuity.

Within one immutable era-map revision, province IDs are append-only and never recycled. If a map is revised after publication, publish a new map revision rather than silently changing the meaning of an existing save's province IDs.

## 3. Historical lineage

Where historical continuity matters, provide an explicit optional lineage dataset between two era maps. It relates source provinces to destination provinces using typed relations:

- unchanged / renamed;
- split;
- merged;
- partition changed;
- created;
- removed.

A transition record references both map IDs and their local province IDs. Split/merge records may contain multiple source or destination provinces and optional normalized area/population allocation weights. Weights are migration hints, not universal truth: scenario authors may override them for ownership, population, buildings, claims, and other state.

Never infer lineage solely from overlapping polygons at runtime. GIS overlap can propose candidates during offline authoring, but historical transitions need review and explicit validation.

## 4. Scenario state and transitions

- Ownership, population, economy, buildings, claims, and military state are keyed by the active era-map province IDs and stored separately from static map geometry.
- A scenario declares its active era-map ID and revision.
- Save files record that exact map identity and revision. Loading a save with a mismatched map must fail clearly or use an explicit migration; it must not silently reinterpret province IDs.
- An era transition is a deterministic simulation operation: resolve a validated lineage mapping, migrate each supported state system according to its own policy, then activate the destination map.
- Each system owns its migration policy. For example, population may be distributed by weights, ownership may use scenario-authored rules, and buildings may be transferred, downgraded, or removed.
- If no lineage exists, the transition requires explicit scenario rules. Do not guess.

## 5. STGMAP02 package layout

Keep one immutable package per era-map revision, for example:

- maps/<map-set>/<era-map-id>/<revision>/map.stgmap2
- maps/<map-set>/<era-map-id>/<revision>/topology.stgt
- maps/<map-set>/<era-map-id>/<revision>/chunks/l<lod>/<x>_<y>.stgc

The manifest should eventually carry a stable map identifier, schema revision, coordinate-system identifier, and content hash. The current 80-byte draft header does not contain these fields; do not overload reserved bytes without a versioned specification change. A package catalog/descriptor can carry this metadata until a compatible manifest revision is designed.

Lineage belongs in a separate versioned transition file, not in geometry chunks. Topology remains local to one era map.

## 6. 7,000-province performance implications

7,000 province records are not, by themselves, the main memory risk. Polygon vertex count, coastline complexity, chunk duplication, triangulated GPU buffers, labels, and simultaneous resident LODs dominate. Keep the design chunked and measure actual bytes.

- Never load all era maps at startup.
- Load only the active era map's manifest/topology and camera-relevant geometry chunks.
- Keep simulation arrays compact and map-local; do not allocate a full state array for every era.
- Retain only the active era plus any explicitly required transition metadata.
- Use bounded CPU/GPU caches and asynchronous chunk loading.
- Test dense urban/coastline regions and worst-case chunks, not just average province counts.
- Treat 7,000 as a target scale for validation, not proof of 2 GB device compatibility.

## 7. Required tests before era-map support is complete

1. Two era maps with different province counts and partitions load independently.
2. The same local numeric province ID in two maps resolves to distinct keys.
3. A split transition maps one source province to multiple destination provinces.
4. A merge transition maps multiple source provinces to one destination province.
5. Missing, duplicate, cross-map, or invalid lineage references reject.
6. Save metadata detects a map ID/revision mismatch.
7. State migration is deterministic and system-specific.
8. Switching eras does not retain geometry chunks from inactive maps beyond configured cache policy.
9. A generated stress map around 7,000 provinces validates package size, topology, chunk counts, load time, memory and renderer behaviour.

## 8. Current implementation gap

The current STGMAP02 draft compiler still requires dense IDs from zero and produces one package per invocation, which is suitable for map-local IDs. It does not yet write map identity metadata, lineage, or era catalogs. The native STGMAP02 reader and runtime streaming are also not implemented. These are explicit future tasks, not existing features.
