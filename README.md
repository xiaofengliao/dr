# SimpleVM SVM6

A small C++ bytecode VM built for learning real VM/runtime mechanisms rather than designing a production language.

This version is based on the previous Heap + FFI + libuv Event Loop + Baseline JIT + Remote REPL version and adds:

1. an **ESM-like static module system**;
2. multiplication and division;
3. a real `double` runtime type (including `double[]` and FFI double arguments/results).

## Project layout

| Directory | Contents |
| --- | --- |
| `src/compiler/` | Compiler driver, AST, Flex/Bison grammar, frontend and code generator shared with the REPL |
| `src/assembler/` | Text bytecode assembler |
| `src/vm/` | Interpreter, JIT, FFI, event loop and REPL |
| `examples/` | Sample modules, native library source and REPL demo |
| `tests/` | Hand-written runtime tests and expected sample output |
| `docs/` | [Architecture](docs/ARCHITECTURE.md), [modules](docs/MODULES.md) and [remote REPL](docs/REMOTE_REPL.md) |
| `build/` | Generated files, objects, executables, shared library and bytecode. Removed by `make clean`. |

## Dependencies

Ubuntu/Debian-style packages:

```bash
sudo apt install build-essential bison flex libffi-dev libuv1-dev libasmjit-dev
```

The build uses GNU Make 4.3 or newer for grouped Bison outputs. The JIT targets x86-64.

## Build and run

Run the commands from the repository root. The sample loads `./build/libnative_test.so` relative to the working directory.

```bash
make clean
make
make run
```

`examples/program.src` is the entry module. The compiler recursively discovers its imports:

```text
program.src
  -> math.src
  -> metrics.src -> math.src
  -> native_api.src
  -> timers.src
  -> cycle_a.src <-> cycle_b.src
```

The compiler emits one SVM6 module package; modules remain distinct inside the bytecode/binary.

Compare stdout with [tests/expected_output.txt](tests/expected_output.txt).

To run the same steps manually after `make` (with JIT tracing enabled):

```bash
./build/compiler examples/program.src build/program.s
./build/assembler build/program.s build/program.b
SVM_JIT_TRACE=1 ./build/vm build/program.b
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

See the [REPL guide](docs/REMOTE_REPL.md) and [demo commands](examples/repl_demo.txt).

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

Read [the module guide](docs/MODULES.md) before studying the implementation. The important path is:

```text
src/compiler/compiler.cpp
  resolve/cache/build interfaces
      -> src/compiler/codegen.cpp
         emit module-local bytecode + imports/exports
      -> src/assembler/assembler.cpp
         serialize SVM6 ModuleRecords
      -> src/vm/vm.cpp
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
make runtime-tests
```

See [tests/README.md](tests/README.md) for individual commands and expected output.
