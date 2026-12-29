# Remote REPL / VM debug console

Build and start:

```bash
make repl
```

Then:

```bash
telnet 127.0.0.1 9000
```

The REPL runs on the VM thread and reuses the normal lexer/parser/code generator.

Examples:

```text
> 1 + 2 * 3
7

> 7.0 / 2
3.5

> int x = 10;
> x = x * 4;
> x
40
```

Entry-module imports are visible too, so with the included sample:

```text
> counter
3
> mul_double(2.5, 4)
10
```

A dynamically defined function is appended to the entry module and can still become JIT-hot:

```text
> int twice(int x) {
... return x * 2;
... }
> twice(10)
20
```

Debug commands:

```text
:modules
:heap
:frames
:functions
:natives
:jit
:globals
:tasks
:quit
:shutdown
```

`:modules` is especially useful for studying the SVM6 linker: it shows each ModuleRecord, imports and evaluation state.

The console defaults to `127.0.0.1`. It has no authentication/TLS. Do not expose it to an untrusted network.
