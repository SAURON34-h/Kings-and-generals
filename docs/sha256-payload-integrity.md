# Streaming SHA-256 payload integrity

## Purpose

STGLYR01 layer records carry an expected 32-byte SHA-256 digest for each layer payload. This module provides the platform-independent hashing primitive needed to verify those bytes before package activation.

## API

- `Sha256Hasher::Update(span)` accepts payload fragments incrementally.
- `Sha256Hasher::Finalize(digest)` completes the hash after the final fragment.
- `ComputeSha256(span)` hashes an in-memory buffer.
- `VerifySha256(span, expected)` compares the calculated digest with the catalog value using an accumulated XOR comparison.

## Memory and platform behavior

The hasher uses a fixed 64-byte block buffer and eight 32-bit state words. It performs no heap allocation and is independent of Android/JNI APIs. Package loaders should read payloads in bounded chunks and feed each chunk to `Update`; do not load an entire large layer solely to hash it.

Input length is limited to the maximum byte count representable by SHA-256's 64-bit bit-length field. Updates after finalization are rejected.

## Verification

Native tests cover the standard SHA-256 vectors for empty input, `abc`, a multi-block NIST message and one million `a` bytes. They also compare incremental updates against one-shot hashing and verify mismatch rejection.

## Integration status

The primitive is implemented and tested, but STGLYR01 package activation does not yet call it. Payload mismatch rejection, atomic package publication and package activation remain open. Do not claim catalog payload integrity until the loader verifies each referenced payload against its stored digest before activation.
