> **Legacy documentation:** This page records the original STGMAP01 authoring/compiler pipeline. It is not the active Android runtime pipeline. Android now uses STGMAP02; see [STGMAP02 compiler and runtime pipeline](stgmap02-compiler.md). The old STGMAP01 reader/compiler remain host-side compatibility tools only.

# Strategos Maximum Map Generation Pipeline

## Research findings

The public Hearts of Iron IV modding format separates province identity from map appearance and gameplay metadata. Its map data includes a province-ID bitmap plus a definition table; terrain appearance, elevation, rivers and vegetation are separate layers. Adjacency and special crossings are represented separately, and larger strategic/supply groupings are not the same thing as province geometry. This is a useful content-authoring pattern, not a requirement to copy HOI4's raster format.

Public EU5 map-data research points to a location-index bitmap with location metadata stored separately. A community renderer snapshot converts one game-data version into a compressed location bitmap, location metadata, river lines and a separate starting-owner mapping. Its source files can change between game-data versions, so snapshots must be regenerated when source data changes. This illustrates the same separation: stable location identity/topology versus presentation layers and scenario state.

For Strategos, the useful common principles are:

1. Give every province a stable numeric identity.
2. Keep province geometry and adjacency separate from mutable ownership and scenario state.
3. Treat terrain, rivers, elevation, labels, political borders and other visual information as independently replaceable layers.
4. Convert editable authoring data into a compact runtime asset before the game starts.
5. Validate the whole map before it reaches Android; invalid geography must fail in the build pipeline, not crash a player's save.

## Chosen Strategos architecture

### Editable source

The first supported source is a GeoJSON FeatureCollection in projected game-map coordinates. Each feature represents one province and has:

- province_id: permanent, dense numeric ID beginning at zero.
- owner_id: scenario starting owner; defaults to unowned (0).
- terrain_id: reference to a terrain definition.
- flags: optional province flags.
- geometry: Polygon or MultiPolygon.

MultiPolygon supports disconnected islands belonging to one province. Coordinates must already be projected into a flat 2D map coordinate system. Do not feed longitude/latitude directly and expect the renderer to perform cartographic projection.

Terrain definitions live in a separate JSON file. This keeps terrain rules and colours out of the province geometry source and allows a later era/scenario to select a different terrain table without redrawing geography.

The source should be maintained in a GIS/topology-aware editor. Shared province boundaries must use matching vertices and matching edge segments. The compiler snaps coordinates to a configurable decimal precision (default six places) when it builds the adjacency graph. It does not guess that two nearby lines are neighbours.

### Offline compilation

Run:

    python3 tools/map_compiler.py \
      --input assets/maps/examples/mini_world.geojson \
      --terrains assets/maps/examples/terrains.json \
      --output build/maps/mini_world.stgmap

The compiler:

- verifies the GeoJSON structure, province and terrain IDs, coordinate ranges, polygon rings and engine count limits;
- rejects polygon holes because the current triangulator does not yet subtract them;
- derives symmetric province adjacency from identical shared edge segments after precision snapping;
- sorts adjacency and terrain records deterministically;
- writes the existing little-endian STGMAP01 format consumed by MapBinaryReader;
- writes through a temporary file and replaces the target only after compilation succeeds.

The Python tool is an offline build dependency only. It is not bundled into Android.

### Runtime and memory strategy

STGMAP01 is the first content pipeline, not the final large-world streaming design. The current native reader loads the complete dataset and the current mesh builder creates a complete map mesh. That is acceptable for small test maps, but it must not be treated as proven safe for a dense global map on 2 GB RAM.

The next production milestones are:

1. Add STGMAP02 with a compact global province/terrain/adjacency directory and independently loadable spatial chunks.
2. Generate multiple geometry levels of detail (coarse overview, regional, close-up), preserving the same province IDs across levels.
3. Load and upload only visible chunks plus a small neighbour margin; evict distant geometry under an explicit byte budget.
4. Keep ownership, diplomacy, economy and other changing map modes in compact per-province arrays or GPU lookup textures, rather than baking them into static geometry.
5. Add a province spatial index and picking data so selection does not require scanning every polygon.
6. Benchmark actual peak resident memory and frame time on the target 2 GB Android device before setting final map resolution or province count.

Do not solve map scale by simply increasing the monolithic STGMAP01 limits. A tiled asset format, LOD and bounded runtime cache are architectural requirements.

## Current limitations

- The compiler requires dense IDs because the current engine core indexes province records by ID. Keep an external permanent ID registry and append new IDs; do not recycle or renumber them in a released scenario.
- Shared-border adjacency currently requires matching edge segments. Source topology must be noded and snapped consistently in the authoring editor.
- Polygon holes are rejected until the renderer supports them correctly.
- Special sea crossings, canals, straits, impassable connections and transport links are not inferred from geometry. They will be separate graph-edge metadata in a later schema.
- This compiler does not import proprietary EU5 or HOI4 asset files; it defines an independent source pipeline for Strategos.

## Research references

- HOI4 map files and province/terrain/adjacency structure: https://github.com/klimPaskov/Agentic-HOI4-Modding/blob/main/hoi4_wiki/map_modding.md
- EU5 community map renderer and versioned location-bitmap snapshot description: https://github.com/RoberTnf/eu5-map
- EU5 modding/map research overview (community paper, not official documentation): https://github.com/Takeido/EU5-Die-Moderne/blob/main/EU5%20Modern%20Day%20Mod/docs/design/Europa_Universalis_V_Modding_Paper.md


## Larger development fixture

The repository includes a 180-province synthetic region in
`assets/maps/examples/large_region_180.geojson`. It has one irregular main
landmass and three small island clusters, four terrain definitions, and four
starting owners. It exists to exercise compiler scale, adjacency generation,
binary loading, and mesh construction. It is deliberately not presented as
real-world geography. Replace it with topology-clean, properly licensed
geodata only after the chunked format and import pipeline are ready.
