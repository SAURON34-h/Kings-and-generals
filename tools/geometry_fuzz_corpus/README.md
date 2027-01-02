# STGMAP02 geometry fuzz corpus

`stgmap02_seed_cases.json` contains small, reviewable regression seeds that run
before generated mutations in `tools/fuzz_stgmap02_geometry.py`.

- `valid: true` cases include an expected net polygon area. The fuzzer compiles
  the feature through LOD0 and LOD1 and checks signed outer-minus-hole area.
- `valid: false` cases must be rejected by the source validator with
  `CompileError`; unexpected exceptions are failures.
- Add a named seed whenever fuzzing discovers a regression. Keep the original
  failing input and add a minimized form where practical.
- The corpus is not a substitute for generated mutations or binary-reader
  libFuzzer coverage. It provides durable regression replay across CI runs.
