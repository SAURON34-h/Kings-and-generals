# STGLYR01 transactional package publisher

## Purpose

`PublishLayerPackage` is the platform-neutral package assembly coordinator. It consumes an in-memory catalog description plus forward-only layer streams, computes each payload's SHA-256 while copying it to a staging sink, serializes the final catalog, writes the catalog last, and requests a single atomic commit.

## Bounded memory

Payloads are copied through the existing fixed 8 KiB verification buffer. No full layer payload is retained in memory. The catalog is bounded by the STGLYR01 64 KiB format cap. Each layer has an independent maximum byte limit.

## Dependency and optional-layer behavior

Layers are processed in deterministic dependency-first order. A missing, unreadable, invalid or over-limit optional layer is omitted. Optional dependants of a failed optional layer are also omitted without opening their streams. A required layer failure, or a required layer depending on an omitted layer, aborts the entire transaction.

## Transaction contract

The sink must stage all files separately from the currently published package. `CommitAtomically` must expose the complete new package as one replacement; `Abort` must discard staging and leave the previous package untouched. The catalog is written after all surviving payloads, so it never describes a payload that was not completely copied and hashed.

The publisher does not implement filesystem operations. A platform adapter must implement the sink contract using the platform's supported atomic publication primitive. If the adapter cannot guarantee atomic replacement, it must fail the commit rather than expose a partial package.

## Failure handling

Every successfully opened source stream is closed. A partial optional file is cancelled before the layer is omitted. Required-layer, sink, catalog serialization and commit failures abort the transaction. The result reports the failing layer and bytes copied before commit.

## Current limitations

- No filesystem-backed host sink or Android asset sink is included.
- Crash recovery, fsync/durability policy, temporary-directory cleanup and concurrent publisher coordination remain open.
- Payload format decoding and runtime layer activation are separate later stages.


## POSIX host sink

The host adapter stores immutable generations under `packages/<generation-id>/`. The `active.stglayer` file contains only the current process/time/counter-qualified generation ID. A new package becomes visible by renaming a fully written temporary pointer over `active.stglayer`; this is a same-filesystem POSIX atomic file replacement. The old generation is retained for readers that already resolved it.

Completed files are reopened with a writable, no-follow descriptor before fsync. The sink is host-only and is not built into Android. Android should load the prebuilt package assets. Stale staging directories and unreferenced generations are not yet garbage-collected; recovery/cleanup policy and reader-side pointer validation remain open.


## POSIX host package reader — next A0 step

Implement a reader that treats `active.stglayer` as untrusted input: accept only a bounded generation identifier with no separators, resolve only under `packages/`, load the bounded catalog, run the strict STGLYR01 reader, then preflight every payload digest before exposing the package as ready. Do not delete old generations without a reader lease/refcount or another safe reclamation policy.


## POSIX active package reader

The host reader accepts only a bounded numeric/hyphen generation ID ending in one newline. It resolves the package directory and catalog using descriptor-relative opens with no-follow semantics, parses the catalog within the 64 KiB format bound, then preflights every layer payload digest before returning a ready catalog. Nested payload path components are opened relative to the package directory without following symlinks. Optional layer failures remain isolated; a required-layer failure prevents the destination catalog from being updated.


The active package reader is now implemented for POSIX host builds. It validates the active pointer, parses the bounded catalog and preflights every payload digest before exposing the catalog. Android's packaged-asset source remains a separate integration step.


## Writer coordination and abandoned staging

The POSIX host sink obtains a non-blocking exclusive flock on `.publisher.lock` before staging. A second publisher cannot enter while the first transaction is active. After acquiring the lock, the sink removes abandoned `.staging-*` directories and `.active-*.tmp` pointer files left by interrupted attempts. Pointer temporaries are created exclusively with no-follow semantics and fsynced before atomic replacement.

Generation reclamation is coordinated by a process-shared `.generation-gc.lock` and per-generation `.reader-lease.lock`. Readers acquire the global lock shared while resolving the active pointer and then retain a shared per-generation flock in `PosixActivePackageResult::reader_lease`. Writers hold the global lock shared across publication. Garbage collection takes the global lock exclusively, then takes each inactive generation lease exclusively and non-blockingly before deletion. This lock order closes the pointer-resolution/lease-acquisition race. Generations from older package layouts without a lease marker are retained conservatively.


## Writer concurrency and crash cleanup

The POSIX host sink serializes publishers with a non-blocking flock. On startup under that lock, it removes abandoned staging directories and temporary active-pointer files. It intentionally retains old immutable generations because the code has no reader lease/refcount mechanism to prove that no process still uses them.


## Reader leases and safe generation reclamation

`ReadActiveLayerPackage` returns a `PosixActivePackageResult` that owns a shared reader lease. Keep that result (or its `reader_lease`) alive for as long as any code may open or read files from that generation. The reader first holds `.generation-gc.lock` shared while resolving `active.stglayer` and acquiring the generation's `.reader-lease.lock` shared, then releases the global lock. Publishers hold the global lock shared across the transaction so collection cannot race an in-progress publication. `CollectUnusedLayerPackageGenerations` takes the global lock exclusively, skips the active generation, and removes only inactive directories for which it can acquire the per-generation lease exclusively without waiting. Legacy generations without a lease marker are skipped. This is host POSIX tooling; Android packaged assets remain read-only.
