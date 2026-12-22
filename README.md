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

- `app/`: native Android application and platform integration.
- `engine/core/`: platform-independent simulation primitives and map graph.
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

Open the repository in Android Studio and sync the Gradle project. Install any missing SDK, NDK or CMake components through SDK Manager. The Android app currently targets API 23 and supports `armeabi-v7a` and `arm64-v8a`.

## Native core tests

The C++ core tests can be built without Android Studio or the Android NDK:

```sh
cmake -S engine -B build/native -DSTRATEGOS_BUILD_TESTS=ON
cmake --build build/native --config Release
ctest --test-dir build/native --output-on-failure
```

A GitHub Actions workflow runs these tests on pushes to the foundation branch and pull requests targeting main.

## Current implementation

**Foundation v0.1.0 (in development)** establishes:

- Android application shell and JNI bridge.
- C++20 native engine library.
- Compact province records and contiguous adjacency storage.
- Validation for province IDs, adjacency ranges, neighbour IDs, duplicate/unsorted neighbours and symmetric adjacency.
- Native tests for valid maps and invalid data.

This is an initial engine foundation, not a finished map renderer or complete game. Province geometry, map assets, scenario import, rendering, save/load and gameplay systems are not implemented yet.

No performance claim is made until the engine is built and profiled on representative Android hardware, including a 2 GB RAM device.
