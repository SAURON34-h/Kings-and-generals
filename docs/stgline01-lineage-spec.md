# STGLINE01 — Era-map province lineage

**Status:** Version 1 authoring/validation contract. This is a separate file from STGMAP02 geometry and topology. The validator is implemented in `tools/era_map_lineage.py`; runtime migration is not implemented.

## Purpose and identity

Each map is an immutable era-map revision. Province IDs are dense and local to one map. A province reference is always scoped by the map reference; equal numeric IDs in different maps are unrelated without a lineage record.

A lineage file describes one directed transition between two exact map revisions. It does not itself decide how game systems migrate state. Population, ownership, buildings, claims and other systems must apply their own deterministic policies to validated lineage.

## JSON format

A document has these top-level fields:

- `format`: exactly `STGLINE01`
- `version`: integer 1
- `source_map`: `map_id`, positive integer `revision`, non-negative `province_count`
- `target_map`: same fields
- `transitions`: array of relation records

Example:

```json
{
  "format": "STGLINE01",
  "version": 1,
  "source_map": {"map_id": "medieval", "revision": 1, "province_count": 2},
  "target_map": {"map_id": "modern", "revision": 1, "province_count": 3},
  "transitions": [
    {"relation": "split", "source_ids": [0], "target_ids": [0, 1],
     "allocations": [
       {"source_id": 0, "target_id": 0, "weight": 0.7},
       {"source_id": 0, "target_id": 1, "weight": 0.3}
     ]},
    {"relation": "unchanged", "source_ids": [1], "target_ids": [2]}
  ]
}
```

## Relations and cardinality

| Relation | Source IDs | Target IDs |
|---|---:|---:|
| unchanged | exactly 1 | exactly 1 |
| renamed | exactly 1 | exactly 1 |
| split | exactly 1 | 2 or more |
| merged | 2 or more | exactly 1 |
| partition_changed | 1 or more | 1 or more |
| created | empty | exactly 1 |
| removed | exactly 1 | empty |

IDs must be unique within each record and in range for the corresponding map's declared province count. Duplicate transition records reject. A lineage file may omit provinces with no known mapping; scenario migration must treat those as unresolved rather than guessing.

## Optional allocation weights

An optional `allocations` array contains `source_id`, `target_id`, and `weight`. Each pair may occur once per transition. Both IDs must be listed in that transition. Weights must be finite and in (0,1], and weights for each source province within that record must sum to 1 within 1e-6. These are generic allocation hints only; they are not automatically suitable for every state system. A target may receive allocations from multiple sources in a merger.

## Validation

Run:

```sh
python3 tools/era_map_lineage.py path/to/transition.json
```

The validator checks format/version, map identity, map revision, province ID ranges, relation cardinality, duplicate IDs/records, and allocation references and sums. It does not validate historical correctness, geometry overlap, complete coverage, or state-migration policy. Those require scenario authoring and later engine-level tests.
