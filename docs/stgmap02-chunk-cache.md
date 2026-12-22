# STGCHK02 decoded CPU chunk cache

`StgMap02ChunkCache` is a thread-safe, byte-bounded cache for decoded
`StgMap02ChunkData` payloads. It is a reusable runtime primitive; it does not
perform file I/O, decompression, camera visibility queries or GL uploads.

## Budget semantics

The cache accounts the capacities of the decoded fragment, ring and vertex
vectors. This deliberately measures retained geometry payload capacity, not
allocator bookkeeping, hash-map overhead, process RSS, Java heap or GPU memory.
A configured budget is a hard upper bound on the accounted payload bytes.

## Lifetime and eviction

`Get(index)` returns a shared-pointer lease. While a caller holds that lease,
the cache cannot evict or replace the corresponding entry. An insertion first
rejects a chunk larger than the complete budget, then evicts least-recently-used
unleased entries until the new payload fits. If all possible victims are leased,
the insertion fails without disturbing those entries.

`Erase(index)` succeeds only for an unleased entry.
`ClearUnleased()` removes every unleased entry and preserves active leases.
The class serializes its operations with a mutex; callers should still keep
leases short to avoid cache pressure.

## Integration constraints

- Perform disk reads and chunk decoding away from the render thread.
- Insert only fully validated chunks from `StgMap02ChunkReader`.
- Keep a lease for the duration of CPU-side preparation/use; release it when no
  longer needed so LRU eviction can reclaim the payload.
- GPU residency needs a separate cache and GL-context-thread destruction policy.
- Do not treat this cache budget as a total application-memory guarantee.
