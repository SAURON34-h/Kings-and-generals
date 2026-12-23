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

- Native Android application: Kotlin shell, C++20 core, JNI and OpenGL ES 3.0 renderer.
- **STGMAP02 is the only Android runtime map format.** The app loads its manifest and streams chunk geometry through bounded CPU/GPU caches.
- The active development fixture is a deterministic 200-province organic map across two landmasses. It is synthetic test geography, not a production world map.
- Province picking, selection outlines, asynchronous chunk reads and pinch-zoom focus anchoring use the STGMAP02 runtime.
- LOD0 and LOD1 currently represent different spatial chunk sizes, not genuine geometric simplification.
- The five-layer architecture is planned as independently stored Province, Elevation, Terrain, Hydrography and Political layers. The implementation order is strict: Province, then Elevation, Terrain, Hydrography and Political, with an exit gate between each.
- STGMAP02 v1 still contains legacy per-province terrain IDs and a bundled terrain table. These are compatibility fields, not the final Terrain/Elevation architecture; the new versioned layer catalog will externalize them.
- **STGMAP01 compatibility:** its reader, compiler and regression fixtures remain available to host-side native builds only. The STGMAP01 reader and legacy mesh builder are excluded from Android builds; there is no STGMAP01 JNI loading path.

Native CI and Android debug CI verify builds and automated tests. They do not replace profiling on the target Android 9 / 2 GB handset. No measured device memory or frame-time guarantee is claimed.
