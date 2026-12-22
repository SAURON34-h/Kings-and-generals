# Strategos Maximum

A modular, native Android grand-strategy simulation engine.

## Project goals

- Native Android application with a Kotlin presentation layer and a C++20 simulation core.
- Architecture designed for constrained Android devices, with a 2 GB RAM device as an important optimisation target.
- 2D unit counters and sprites; a 2.5D-style map built with layered 2D rendering, terrain shading, elevation cues and lighting.
- Data-driven scenarios and replaceable simulation rules across different historical eras.
- Clean module boundaries, explicit ownership, testable core logic and profiling-led optimisation.

## Engineering standards

1. Keep simulation rules independent of Android UI code.
2. Prefer compact, contiguous data structures for large simulation collections.
3. Avoid unnecessary allocations, duplicated logic and unbounded caches.
4. Use stable identifiers and versioned data schemas.
5. Define narrow interfaces between modules; avoid hidden cross-module dependencies.
6. Keep era-specific rules and content in data/configuration where practical, not hardcoded into generic engine code.
7. Add tests and profiling evidence before claiming correctness or performance improvements.
8. Document architectural decisions and compatibility changes.

## Repository layout

- `app/`: native Android application, JNI bridge and OpenGL ES renderer.
- `engine/core/`: platform-independent province graph, map data, geometry and mesh generation.
- `engine/tests/native/`: host-side native tests.
- `docs/`: architecture, data contracts and build instructions.

Planned systems such as economy, population, politics, military and diplomacy will be added as independent modules when their foundations are ready.

## Build requirements

- Android Studio
- JDK 17
- Android SDK 35
- Android NDK
- CMake 3.22.1
- Gradle 8.9 (used by Android Gradle Plugin 8.7.3)
- Android device with OpenGL ES 3.0 support

Open the repository in Android Studio and sync the Gradle project. Install any missing SDK, NDK or CMake components through SDK Manager. The Android app currently targets API 23 and supports `armeabi-v7a` and `arm64-v8a`.

## Native core tests

```sh
cmake -S engine -B build/native -DSTRATEGOS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --parallel 2
ctest --test-dir build/native --output-on-failure
```

GitHub Actions runs the native core test suite on foundation, map and renderer branches and on pull requests targeting main.

## Current implementation

- **v0.1.0 foundation:** native Android shell, JNI integration and province adjacency graph.
- **v0.2.0 map data:** terrain definitions, province polygon rings, binary map loading, ownership updates and ownership border extraction.
- **v0.3.0 renderer foundation:** concave polygon triangulation, native OpenGL ES 3.0 rendering, terrain colour/elevation shading and province outlines.
- **STGMAP02 manifest and topology readers:** v0.5.0 manifest reader and v0.6.0 STGTOP02 topology reader are merged to `main`; chunk payload reader and runtime streaming remain pending.
- **v0.7.0 map correctness:** zoom/aspect-aware panning, north-up geographic orientation, pre-allocation STGMAP01 payload validation and visible load errors are merged.
- **v0.8.0 low-memory map pipeline (merged):** move-owned map loading, capacity-based memory accounting, indexed province boundary buffers and a reproducible native graph benchmark.
- **v0.8.1 map display correction (merged):** fixed inverted map/viewport aspect correction, aligned camera pan limits with the renderer, corrected touch-drag scaling and added portrait/wide aspect regression tests. Native and Android CI passed.

The renderer displays the bundled STGMAP01 demonstration map with north-up latitude mapping, aspect-preserving viewport fitting, zoom-scaled pan limits and visible map-load errors. Polygon holes remain unsupported and are rejected by both supported compilers; hole subtraction, scenario file selection, map authoring tools, province hit testing, political border styling and full production map assets remain future work.

Native core tests and the Android debug build run in CI. The graph benchmark is a repeatable desktop CI workload, not evidence of 7,000-province performance on a 2 GB Android handset; physical-device profiling remains required.
