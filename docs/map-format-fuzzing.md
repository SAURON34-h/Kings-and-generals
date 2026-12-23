# Map binary format fuzzing

The native map-format fuzzer exercises the bounded STGMAP02 manifest, STGTOP02 topology, STGCHK02 chunk and STGLYR01 catalog readers from one libFuzzer target. The chunk path derives expected identity/bounds and CRC metadata from each candidate input so structurally valid chunk seeds reach the record-validation code rather than failing only at the outer checksum gate.

## Local run

Use Clang with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
cmake -S engine -B build/fuzz -DCMAKE_CXX_COMPILER=clang++ -DSTRATEGOS_BUILD_FUZZERS=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/fuzz --target strategos_map_format_fuzzer --parallel 2
python3 tools/generate_format_fuzz_corpus.py
./build/fuzz/tests/fuzz/strategos_map_format_fuzzer build/fuzz/corpus -max_total_time=120 -max_len=65536 -timeout=5
```

The seed generator extracts the checked-in byte-exact golden vectors from the native reader tests. A crash is written to the artifact directory configured by the caller and should be reduced, fixed, and retained as a regression seed.

## Continuous run

The map-format fuzz workflow runs for pull requests to `main`, weekly, and on manual dispatch. It instruments the native core with ASan/UBSan, runs the fuzzer for two minutes, and uploads crash artifacts. This supplements, rather than replaces, deterministic golden-vector, mutation, truncation, and transactional-output tests.

## Scope

This covers the four currently implemented map/package readers. Future independent Province, Topology, Elevation, Terrain and Political payload formats must add their own golden vectors, mutation cases and fuzz entry points when their wire formats are introduced.
