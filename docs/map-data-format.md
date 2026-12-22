# Initial Province Map Data Contract

The v0.1.0 map core accepts two arrays:

1. A contiguous array of province records.
2. A contiguous array containing all province neighbour IDs.

Each province record contains:

| Field | Meaning |
|---|---|
| id | Dense province ID; must equal its array index |
| owner_id | Owning country ID; zero is reserved for neutral/unassigned |
| adjacency_offset | Starting index in the adjacency array |
| adjacency_count | Number of neighbours |
| terrain_id | Scenario-defined terrain identifier |
| flags | Reserved bit flags for map metadata |

## Validation rules

- A map must contain at least one province.
- Province IDs must be dense and match record indices.
- Every adjacency range must fit inside the adjacency array.
- Neighbour IDs must refer to existing provinces.
- A province cannot be adjacent to itself.
- Neighbour lists must be sorted and contain no duplicates.
- Adjacency must be symmetric.

## Important limitation

This is an in-memory engine contract, not yet a scenario file format. Binary/JSON import, province geometry, coastlines, terrain assets, map projection and rendering will be designed in later map releases.
