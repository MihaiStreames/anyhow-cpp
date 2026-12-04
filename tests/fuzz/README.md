# Fuzzing

`fuzz_anyhow.cpp` is a stateful [libFuzzer](https://llvm.org/docs/LibFuzzer.html) harness. It reads the input as a stream of opcodes (push frames, add context, copy/move, round trips through `Expected<T>`, `map` / `and_then` / `value_or`, the `ANYHOW_*` macros, `ScopeGuard`, ...). It applies them to one `Failure` and checks it against a reference model (`std::deque` frames, `std::vector` context) after every step.

One binary is built per `ANYHOW_MAX_FRAMES` value: `1` (smallest buffer, every push evicts), `16` (the default) and `300` (past 255, where a narrow `count` would wrap).

Requires clang with the libFuzzer runtime (on Ubuntu: `libclang-rt-<ver>-dev`). Linux is the supported platform; on Windows, use WSL or Docker.

## Run

```sh
cmake --preset fuzz && cmake --build --preset fuzz
ctest --preset fuzz   # replay the committed corpus once per binary

mkdir -p work
./build-fuzz/tests/fuzz/anyhow-fuzz-16 work tests/fuzz/corpus -max_len=512 -timeout=10 -max_total_time=300
```

Pass `work/` first so new inputs land there and the committed corpus stays untouched. A crash writes `crash-<hash>`; rerun the binary with that file as the only argument to reproduce it.

Other sanitizer sets go through `ANYHOW_FUZZ_SANITIZERS` (default `fuzzer,address,undefined`), e.g. `-DANYHOW_FUZZ_SANITIZERS=fuzzer,memory`. MSan only gives clean results with an MSan-instrumented libc++.

## Corpus

`corpus/` is shared by all binaries and stays minimal. After a fuzzing session, merge new inputs into it, keeping only those that reach new edges:

```sh
./build-fuzz/tests/fuzz/anyhow-fuzz-300 -merge=1 -use_counters=0 -max_len=512 tests/fuzz/corpus work
```

When a release adds API, add opcodes for it here.
