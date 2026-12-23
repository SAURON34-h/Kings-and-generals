# Generated STGLYR01 catalog for the Android fixture

The Android Gradle build generates `layers.stglayer` beside the organic fixture's `map.stgmap2` manifest. The generator is `tools/generate_stglayer_catalog.py`.

The current catalog contains one required Province entry:
- Map set: `synthetic-fixtures`
- Era map: `organic-200-v1`
- Revision: 1
- Coordinate reference: `local-planar-v1`
- Province data format: 2.0
- Payload path: `map.stgmap2`
- Digest: SHA-256 of the exact generated STGMAP02 manifest

The generator validates the STGMAP02 v2 header and obtains the province count from that header rather than duplicating the count in build configuration. It enforces the 8 MiB Province manifest limit used by Android preflight and emits deterministic little-endian STGLYR01 v1 bytes.

Kotlin reads the catalog with a 64 KiB cap and runs native AAssetManager preflight on a daemon background thread before constructing the map renderer. If the catalog or required Province manifest digest fails, map startup is stopped and a fatal package-verification message is shown. On success, Kotlin reads the same immutable manifest asset with an 8 MiB cap and passes those bytes into the existing STGMAP02 renderer. This gates renderer startup on catalog/preflight success, but does not mean chunks were preloaded, decoded into a new independent Province layer runtime, or activated. The existing STGMAP02 renderer remains authoritative.

The identity strings are explicit synthetic-fixture metadata. They do not claim real-world geography or geodetic CRS semantics. The STGMAP02 v1 manifest does not itself encode era-map identity; the catalog digest binds this catalog entry to the exact manifest bytes.


## Startup gate

The app now verifies the packaged STGLYR01 catalog and its required Province manifest payload before constructing the GL map renderer. Preflight runs off the UI thread. A failure stops map startup; success passes the same APK manifest asset to the existing STGMAP02 index/renderer. This is a verification gate only: the current STGMAP02 reader still owns manifest/chunk decoding and rendering.
