# Android STGLYR01 asset integration

## Scope

Android APK assets are immutable, read-only package inputs. They do not use the POSIX active-generation pointer or the POSIX sink. The platform-neutral `LayerPayloadSource` and `PreflightLayerPackage` contracts are reused, with an Android NDK `AAssetManager` adapter.

## Current adapter

`AndroidAssetLayerPayloadSource` is implemented in `app/src/main/cpp/android_asset_layer_payload_source.*`.

- It opens only safe relative paths beneath a caller-supplied asset root.
- It permits one open stream at a time, matching the current sequential preflight implementation.
- Reads are forward-only and feed the shared verifier's fixed 8 KiB buffer directly.
- Missing assets return an unavailable stream; read errors are reported by the shared verifier.
- The source closes every asset through `Close` and closes any remaining asset in its destructor.
- It does not copy complete payloads into memory.

The JNI bridge `NativeBridge.nativePreflightStgLayerPackage` accepts a Java `AssetManager`, a bounded catalog byte array and an asset root. Catalog parsing is limited to 64 KiB. Current native support is deliberately restricted to Province data format v2.0 and an 8 MiB payload cap. A catalog containing unsupported layer formats is rejected by the strict catalog reader.

The returned integer array is:
- indices 0–3: catalog reader code, preflight code, layer count, catalog element index;
- then five values per catalog layer: layer kind, layer status, verification code, verified byte count low 32 bits and high 32 bits.

## Not yet integrated

- No STGLYR01 catalog is generated or packaged in the APK.
- Kotlin startup does not yet invoke the JNI preflight bridge.
- Verified payloads are not decoded into a runtime layer index and are not activated.
- The existing STGMAP02 Province renderer remains the active rendering path.
- Topology, Elevation, Terrain and Political formats/readers are not supported by this bridge yet.

The next step is to generate a deterministic Province-only STGLYR01 catalog from the compiler's STGMAP02 manifest, package it with the APK, invoke preflight off the UI thread, and compare the catalog's era-map identity with the STGMAP02 manifest before any activation work.
