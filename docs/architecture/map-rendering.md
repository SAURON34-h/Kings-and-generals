# Native Map Rendering

## Rendering path

1. The C++ map dataset stores province rings, terrain metadata and ownership.
2. `MapMeshBuilder` triangulates each ring into an indexed fill mesh and a line list.
3. Kotlin owns the Android `GLSurfaceView` lifecycle and forwards surface callbacks through a narrow JNI bridge.
4. The C++ renderer uploads static vertex/index buffers and draws through OpenGL ES 3.0.

The Android UI does not own authoritative map geometry or simulation state.

## Current visual layer

The first renderer uses:
- Terrain-defined base colours.
- Subtle vertical shading.
- Terrain elevation offsets.
- Dark province outline lines.
- A dark sea/background colour.

This is a restrained 2.5D-style presentation built from 2D geometry. There are no 3D unit models.

## Geometry limitations

The current ear-clipping mesh builder treats every ring as an independent filled polygon. It supports concave simple polygons, but does not subtract holes or repair self-intersections. Ring winding is preserved by triangulation. Data authors should not repeat the first vertex at the end of a ring.

Province outline lines are drawn from every polygon ring. Ownership border records are available in the map core, but distinct political-border styling and shared-edge deduplication are not yet implemented.

## Lifecycle and performance

OpenGL resources are created, used and normally released on the GLSurfaceView render thread. If Android recreates the GL context, stale handles are abandoned before a new renderer is created. The map uses `RENDERMODE_WHEN_DIRTY` to avoid continuous redraws when nothing changes. Touch input provides pan and pinch-zoom controls; camera updates are dispatched to the GL render thread.

Mesh data is uploaded once per surface creation. The current renderer is a first implementation and has not been benchmarked on physical low-memory devices.
