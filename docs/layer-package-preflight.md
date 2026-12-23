# STGLYR01 package preflight

## Purpose

Before a layer becomes active, the package loader must verify that its payload exists and matches the SHA-256 digest recorded in STGLYR01. This preflight pass verifies payloads without decoding them or changing renderer state.

## Platform boundary

`LayerPayloadSource` is the platform adapter. It opens a previously validated relative path and returns a source-owned `LayerPayloadStream`. The core preflight code closes each stream after verification. The adapter must not accept absolute paths or bypass `IsSafeLayerRelativePath`.

## Per-layer size limits

Callers provide a `LayerPayloadLimit` for each catalog layer. Limits are independent per layer, allowing Topology and Province payloads to have different caps. A zero-byte limit is valid for an empty payload.

## Required and optional failure policy

- Province must be present and required.
- A missing or corrupt required layer aborts preflight; the map is not ready.
- A missing or corrupt optional layer is recorded as unavailable/rejected and isolated from the other layers.
- All successfully opened streams are closed after verification.
- Preflight returns a per-layer result array and a package readiness code.

## Scope

Preflight verifies the full stream, its SHA-256 digest and its caller-supplied byte cap. It does not decode layer data, create GPU resources, mutate active simulation state or activate renderers. The next runtime stage consumes the ready plan and activates each verified layer using its format-specific reader.
