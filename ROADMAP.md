undefined

## Organic 200-province map — active test fixture

- The 180-province and 7,000-province regular-grid maps are removed from active Android and native integration build paths.
- One deterministic 200-province Voronoi geography spans four disconnected landmasses with curved coasts and irregular multi-sided cells.
- One embedded lake/hole is included wholly within a chunk to exercise hole encoding and Android polygon triangulation.
- CI compiles the same GeoJSON to STGMAP01 for native mesh validation and STGMAP02 for package integration. Android packages only STGMAP02.
- This is synthetic test geography. Physical Android 9 / 2 GB profiling remains outstanding.


## STGMAP02-only Android renderer and cache-aware taps

- Android initializes the native renderer from STGMAP02 manifest bounds and no longer loads or retains the full STGMAP01 dataset or mesh.
- Province picking distinguishes an undecoded visible chunk (-2) from a real no-province result (-1). Android retries the latest tap after visible chunk loading completes.
- Android reads only the 200-province organic STGMAP02 asset path. The old 180/7,000 grid maps are not used by the Android build.
- Physical device memory, frame pacing and tap-response profiling remain required.


## Legacy STGMAP01 fixture note

- STGMAP01 remains only as a native mesh compatibility test; its v1 polygon format/renderer does not encode or subtract holes.
- The organic STGMAP01 test asset is generated from the same 200 province outlines with the one lake ring omitted. The active Android STGMAP02 package retains the lake and exercises the hole-capable compiler/renderer.
- STGMAP01 is not loaded by Android.


## Legacy grid fixture removal

- Removed the bundled 180-province STGMAP01 sample and the unused 180/7,000-province grid fixture sources/generators from the repository.
- Active map tests now generate the deterministic organic 200-province Voronoi fixture. Android packages the STGMAP02 build, including its embedded lake hole.


## Organic map compiler test correction

- The compiler integration test now supplies all four terrain definitions used by the generated 200-province geography. This fixes a test-harness fixture mismatch; runtime terrain validation remains strict.
