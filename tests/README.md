# SimpleVM tests

## Class support

Run `make class-tests` from the repository root. The suite checks the compiler, assembler and VM together, including constructors, chained and recursive method calls, receiver checks, reference semantics, nested fields, module isolation, invalid declarations, null dereferences and SVM6 compatibility.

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
