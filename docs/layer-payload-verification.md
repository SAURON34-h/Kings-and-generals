# Bounded layer payload verification

## Purpose

STGLYR01 catalog entries carry an expected SHA-256 digest. The package loader must verify the entire payload before activating a layer. This module provides the bounded streaming verification step without requiring the payload to be resident in memory.

## Stream contract

`LayerPayloadStream::Read(destination, bytes_read)` is forward-only:

- `kData`: returns between 1 and `destination.size()` bytes.
- `kEnd`: returns zero bytes and means the complete stream has ended.
- `kError`: indicates an IO failure.

Zero-progress data reads, oversized read counts and an end status with nonzero bytes are rejected.

## Verification

`VerifyLayerPayloadDigest` reads through an 8 KiB fixed buffer, feeds each fragment to `Sha256Hasher`, enforces a caller-supplied maximum byte count and compares the final digest with the catalog value. It continues to EOF even when the configured limit is reached by probing one byte, so trailing data cannot be silently ignored.

The verifier performs no heap allocation. The stream adapter owns the actual file/asset access and must open only a path that has already passed STGLYR01 safe-relative-path validation.

## Failure behavior

- Read errors return `kReadError`.
- Malformed or zero-progress stream responses return `kInvalidReadResult`.
- A payload exceeding the caller's cap returns `kSizeLimitExceeded`.
- A different SHA-256 value returns `kDigestMismatch`.
- Empty payloads are valid if the expected digest is the SHA-256 of empty input and the maximum size is zero or greater.

## Integration boundary

A bounded preflight layer is now implemented on top of the verifier. It opens only safe catalog paths through a platform-supplied source, verifies complete streams before activation, aborts on required-layer failures and isolates missing/corrupt optional layers. It does not decode or activate layer payloads; the renderer/runtime must consume the returned ready plan and then load verified layers.
