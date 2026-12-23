# Bounded fair map-layer IO scheduler

## Scope

LayerWorkScheduler is the shared bounded queue for asynchronous map-layer IO work. It is deliberately separate from the layer caches: each layer retains its own cache, byte budget and failure status.

## Dispatch contract

- Work is keyed by (layer, key); a key cannot be queued twice or requeued while its previous request is in flight.
- The default total pending limit is 64 requests, including the active request.
- Each layer may own at most 32 pending requests by default. The per-layer limit is configurable and cannot exceed the global limit.
- Dispatch uses round-robin selection across Province, Topology, Elevation, Terrain and Political queues.
- A request's quota and de-duplication key are released by complete, regardless of success or failure.
- The Android dispatcher executes one request at a time on its bounded worker. Exceptions are isolated to that request and the dispatcher continues. The worker performs asset IO and native CPU decode/cache insertion only; it never performs GL calls.
- When Province requests hit their quota, later visible chunks are reconsidered after each completion, so a full queue does not permanently drop visible work. Failed chunks are suppressed for the current visible-set pass and retried when a fresh viewport scheduling pass occurs, avoiding an immediate infinite retry loop.

## Current integration

The Android Province chunk loader now uses this scheduler. The other four layer queues are available but have no payload readers or runtime producers yet. Rendering remains owned by the OpenGL ES render thread. A completed IO/cache insertion requests a render; the GL thread uploads at most one missing chunk per frame, and the native draw result requests another frame while cached visible chunks remain. The independent GPU cache enforces its own byte budget, so CPU work cannot directly issue GL calls or bypass GPU capacity. This is the bounded IO-to-GL handoff for the active Province pipeline; the generic layer queue already reserves all five layer kinds.

## Verification

Kotlin unit tests cover round-robin fairness, global and per-layer quotas, queued/in-flight de-duplication, quota release after a failed task, and empty-queue behavior.

## Remaining work

- Add bounded, cancellable request priorities and lifecycle-aware shutdown semantics.
- Connect real Topology, Elevation, Terrain and Political producers as their formats/readers are implemented.
- Add future layer producers and render passes as their independent payload readers become available; they must use the same queue and retain per-layer failure/cache isolation.
- Profile queue wait time, load latency, memory and frame-time on the physical 2 GB target device.
