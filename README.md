# SimpleVM SVM6

A small C++ bytecode VM built for learning real VM/runtime mechanisms rather than designing a production language.

This version is based on the previous Heap + FFI + libuv Event Loop + Baseline JIT + Remote REPL version and adds:

1. an **ESM-like static module system**;
2. multiplication and division;
3. a real `double` runtime type (including `double[]` and FFI double arguments/results).

## Dependencies

Ubuntu/Debian-style packages:

```bash
sudo apt install build-essential bison flex libffi-dev libuv1-dev libasmjit-dev
```

The JIT currently targets x86-64.

## Build and run

```bash
make clean
make
make run
```

`program.src` is the entry module. The compiler recursively discovers its imports:

```text
program.src
  -> math.src
  -> metrics.src -> math.src
  -> native_api.src
  -> timers.src
  -> cycle_a.src <-> cycle_b.src
```

The compiler emits one SVM6 module package; modules remain distinct inside the bytecode/binary.

Expected stdout is in `expected_output.txt`.

Enable JIT trace:

```bash
SVM_JIT_TRACE=1 ./vm program.b
```

The sample repeatedly calls imported `math.src::hot_mul`, so after the hot threshold you should see a stderr line similar to:

```text
[jit] compiled .../math.src::hot_mul after 5 calls
```

## Remote REPL

```bash
make repl
```

Then in another terminal:

```bash
telnet 127.0.0.1 9000
```

See `REMOTE_REPL.md`.

## Module syntax

```text
// math.src
export int counter = 1;

export int mul(int a, int b)
{
    return a * b;
}
```

```text
// program.src
import { counter, mul } from "./math.src";
```

Read `MODULES.md` before studying the implementation. The important path is:

```text
compiler.cpp
  resolve/cache/build interfaces
      -> codegen.cpp
         emit module-local bytecode + imports/exports
      -> assembler.cpp
         serialize SVM6 ModuleRecords
      -> vm.cpp
         load -> linkModules() -> evaluateModule()
```

## Numeric rules

```text
6 * 7       -> 42        (int)
7 / 2       -> 3         (int division)
7.0 / 2     -> 3.5       (double)
2.5 * 4     -> 10        (double)
```

`int -> double` is the only implicit numeric conversion. Array literals deliberately require one exact element type, e.g. `[1.0, 2.0]` for `double[]`.

## Runtime-only tests

The `tests/` directory contains hand-written SVM6 bytecode that bypasses Flex/Bison. This is useful for studying/testing assembler + linker + VM independently.

```bash
./assembler tests/core_runtime.s tests/core_runtime.b
./vm tests/core_runtime.b
```

## Local verification performed for this package

In the artifact environment I could compile-check `codegen.cpp`, `compiler.cpp`, `assembler.cpp`, `frontend.cpp` and `vm.cpp` (the external runtime APIs were syntax-checked with API-shape stubs because those dev packages are not installed there).

I also actually executed the SVM6 assembler + VM core using runtime stubs for two tests that do not call FFI/libuv/JIT machine code:

- two-module live binding + double arithmetic: `1, 2, 2, 10, 3, 3.5`;
- circular `A -> B -> A` module graph: `30`.

The full real Flex/Bison + libffi + libuv + AsmJit build still needs to be compiled on a machine with those development packages installed.
