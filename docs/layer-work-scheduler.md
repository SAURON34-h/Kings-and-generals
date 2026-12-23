# Bounded fair map-layer IO scheduler

## Dispatch contract

- Work is keyed by (layer, key); a key cannot be queued twice or requeued while its previous request is in flight.
- Default total pending limit is 64, including active work; each layer defaults to 32 pending requests.
- Dispatch rotates across Province, Topology, Elevation, Terrain and Political queues.
- HIGH/NORMAL/LOW priority is applied within each layer. A bounded high-priority burst prevents lower-priority work in that layer from starving.
- Viewport changes cancel queued and in-flight requests that are no longer relevant. Queued requests release quota immediately; active requests retain quota until the worker observes cancellation and completes.
- Cancellation tokens are checked between bounded asset-read steps and before native cache insertion. Cancellation is not reported as a load failure.
- Shutdown rejects new work and cancels queued/active tokens. Completion is identity-checked and idempotent, so stale completion cannot release a newly enqueued request that reused a key.
- The Android dispatcher executes one request at a time on a single bounded worker. Exceptions are isolated to one request.

## IO-to-GL handoff

1. The worker reads and validates a chunk, then inserts decoded data into the byte-bounded native CPU cache. It makes no GL calls.
2. The GL render thread consumes visible CPU-cache entries. NativeMapRenderer::DrawStgMap02 builds/uploads at most one missing GPU chunk per frame; the GPU cache has a separate byte budget and eviction policy.

The bounded CPU cache is the staging queue between IO/decode and rendering. Future layer producers must use the same scheduler quotas and layer-owned bounded staging before GL-thread composition.

## Current integration

- Province chunk loads use HIGH priority and obsolete viewport work is cancelled.
- The other four layer queues and their cancellation/priority contracts are ready, but their formats/readers/producers remain future work.
- This closes the shared scheduler foundation, not the other four layer runtimes/render passes.

## Verification

Kotlin tests cover fairness, quotas, de-duplication, priority ordering/starvation prevention, queued/in-flight cancellation, shutdown, failure completion and stale duplicate completion.
