# STGCAT01 — Era-map catalog

**Status:** Version 1 catalog descriptor and offline validator. This catalog is not yet consumed by the Android runtime.

## Purpose

A catalog enumerates immutable era-map package revisions available to a scenario or mod. Each entry declares a map-local province count, coordinate-system identifier, package-relative path and SHA-256 content digest. The catalog is the authority for map identity; geometry chunks do not infer era identity from numeric province IDs.

## JSON structure

- `format`: exactly `STGCAT01`
- `version`: integer 1
- `era_maps`: non-empty array of immutable map revisions
  - `map_id`: stable non-empty string
  - `revision`: positive integer
  - `province_count`: 1..4,000,000
  - `coordinate_system`: stable coordinate-system identifier
  - `package_path`: safe package-relative path to the STGMAP02 package
  - `content_sha256`: lowercase 64-character SHA-256 digest for the complete package content, calculated by the packaging pipeline
- `lineage`: optional array of directed transition references
  - `source_map_id`, `source_revision`
  - `target_map_id`, `target_revision`
  - `path`: safe package-relative path to the STGLINE01 document

Example:

```json
{
  "format": "STGCAT01",
  "version": 1,
  "era_maps": [
    {
      "map_id": "medieval",
      "revision": 1,
      "province_count": 7000,
      "coordinate_system": "strategos-world-v1",
      "package_path": "maps/medieval/r1",
      "content_sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
    }
  ],
  "lineage": []
}
```

## Validation and limitations

Run `python3 tools/era_map_catalog.py path/to/catalog.json`.

The validator checks identity uniqueness, counts, coordinate-system labels, SHA-256 syntax, safe relative paths, and lineage references to declared map revisions. It does not read package contents, recompute package hashes, verify that a referenced STGLINE01 file matches its catalog endpoints, or load maps. Those checks belong in the future packaging tool and native runtime. The catalog can list multiple historical map sizes; 7,000 is a target, not a required count for every era.
