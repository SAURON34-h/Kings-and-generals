# Engine Architecture

## Layers

### Android application

The Android layer owns lifecycle integration, input, display surfaces, platform services and application navigation. It must not contain simulation rules.

### Native engine

The C++20 engine owns simulation state and deterministic domain logic. It is divided into modules with explicit interfaces. The Android layer communicates with it through a narrow JNI boundary; JNI must not become a general-purpose object graph.

### Data and scenarios

Scenario definitions should be data-driven. Generic engine code must not assume a particular era's currency, political institutions, resource list or unit roster.

## Initial dependency direction

- Android app -> JNI bridge -> engine API.
- Engine modules -> shared core types and event contracts.
- Shared core must not depend on Android classes or rendering code.
- Rendering consumes presentation data; it must not own authoritative simulation state.

## Memory and performance rules

- Use compact identifiers for entities and stable indices where appropriate.
- Prefer contiguous storage for large collections.
- Avoid per-frame heap allocation.
- Keep asset loading bounded and release unused assets.
- Update simulation systems at appropriate frequencies rather than recalculating everything every frame.
- Profile on representative low-memory devices before selecting more complex optimisations.

## Initial map representation

Province records are stored contiguously. Adjacency lists are stored in a separate contiguous array, with each province record holding an offset and count. Province IDs are dense and match record indices in this first implementation.

This representation avoids one heap allocation per province. The initial map core validates sorted, unique, symmetric adjacency before accepting a map.
