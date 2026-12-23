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

The verifier is implemented and tested, but STGLYR01 package activation does not yet call it. The future package loader must open each catalog path through a platform asset source, stream and verify the complete payload, then parse/activate the layer. A mismatch must prevent activation and remain isolated to that layer.
