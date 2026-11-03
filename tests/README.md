# Runtime-only SVM6 tests

These text-bytecode files bypass Flex/Bison and are useful when studying the VM/assembler independently of the language frontend.

```bash
./assembler tests/core_runtime.s tests/core_runtime.b
./vm tests/core_runtime.b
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
./assembler tests/cycle_runtime.s tests/cycle_runtime.b
./vm tests/cycle_runtime.b
```

Expected:

```text
30
```
