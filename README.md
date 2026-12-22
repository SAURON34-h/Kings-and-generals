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

## Planned architecture

- `app/`: native Android application and platform integration.
- `engine/core/`: simulation lifecycle, time and shared primitives.
- `engine/map/`: province topology, terrain, ownership and map queries.
- `engine/economy/`: configurable economic models and resource systems.
- `engine/population/`: demographics, classes and employment.
- `engine/politics/`: governments, laws and administration.
- `engine/military/`: units, logistics and combat simulation.
- `engine/diplomacy/`: relations, treaties and alliances.
- `docs/`: architecture, data formats and development standards.

The exact module layout may evolve as implementation begins, but module responsibilities and dependency direction must remain explicit.

## Development roadmap

1. Foundation and map core.
2. Province data, terrain, adjacency and map interaction.
3. 2.5D map presentation and performance profiling.
4. Configurable economy.
5. Population, politics, military and diplomacy.
6. Integration, save compatibility, testing and optimisation.

## Status

The repository is the home of the Strategos Maximum engine. Features are considered implemented only when source code, tests and documentation are committed. Performance claims require measurements on representative Android hardware.
