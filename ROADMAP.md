undefined

## Organic 200-province map — active test fixture

- The 180-province and 7,000-province regular-grid maps are removed from active Android and native integration build paths.
- One deterministic 200-province Voronoi geography spans four disconnected landmasses with curved coasts and irregular multi-sided cells.
- One embedded lake/hole is included wholly within a chunk to exercise hole encoding and Android polygon triangulation.
- CI compiles the same GeoJSON to STGMAP01 for native mesh validation and STGMAP02 for package integration. Android packages only STGMAP02.
- This is synthetic test geography. Physical Android 9 / 2 GB profiling remains outstanding.
