# SimpleVM tests

## Six-round tour

Run `make tour` to follow the [dr walkthrough](../examples/tour/README.md) with JIT and GC tracing. `make tour-tests` compares [the expected output](tour_expected.txt) across the default VM, interpreter-only mode and GC stress mode. The normal run also checks the SVM9 header, three compiled functions and both collections. The [offline replay](../examples/tour/replay.html) records one execution and does not change when tests run.

## JIT

Run `make jit-tests` to compare stdout from interpreted and JIT-enabled runs of identical bytecode. The tests also check compilation traces, class and global state, integer overflow, floating-point edge cases, exception propagation, initialization guards, timer isolation and interpreter fallback. Set `DR_VM` to test an alternate VM binary.

For a repeatable numeric workload, compile once, then compare both modes on the same machine.

```bash
./build/compiler tests/jit_bench.dr build/jit_bench.s
./build/assembler build/jit_bench.s build/jit_bench.b
time SVM_JIT_DISABLE=1 ./build/vm build/jit_bench.b
time ./build/vm build/jit_bench.b
```

Both commands should print `50000`. The benchmark makes 100 calls of 20,000 simulation steps each. Use alternating runs and compare median wall time. Each process pays startup costs and the JIT-enabled run includes compilation and the first four interpreted calls. This test only measures a numeric loop.

## Garbage collection

Run `make gc-tests` for cycles, module globals, stacked calls, exception unwinding, timer captures, cancellation, a 50,000-node chain and automatic collection under allocation pressure. Set `DR_VM` to run the suite with a separately built VM. Run `SVM_GC_STRESS=1 make class-tests game-tests` to exercise existing programs under frequent collections.

## Game runtime

Run `make game-tests` to exercise SVM9 against the compiler, assembler and VM. The suite covers typed arrays and maps across modules, aliases, instance fields, nested exceptions, error propagation, bound timers, queued cancellation and isolation of failing intervals. Each VM run has a five-second timeout to catch leaked periodic timers.

## Class support

Run `make class-tests` from the repository root. The suite checks the compiler, assembler and VM together, including constructors, chained and recursive method calls, receiver checks, reference semantics, nested fields, module isolation, invalid declarations, null dereferences and compatibility across SVM6, SVM7 and SVM8. It also exercises live namespaces, class factories, imported fields and methods, same-named classes in separate modules, private exports, cyclic initialization and dynamic type errors.

## Runtime-only SVM6 tests

These text-bytecode files bypass Flex/Bison and are useful when studying the VM/assembler independently of the dr compiler frontend.

From the repository root, run `make runtime-tests` for both cases, or `make assembler vm` before running individual commands.

```bash
./build/assembler tests/core_runtime.s build/core_runtime.b
./build/vm build/core_runtime.b
```

Expected:

```text
1
2
2
10
3
3.5
```

Circular module graph:

```bash
./build/assembler tests/cycle_runtime.s build/cycle_runtime.b
./build/vm build/cycle_runtime.b
```

Expected:

```text
30
```
