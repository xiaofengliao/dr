# Remote REPL for dr and SimpleVM debug console

Build and start:

```bash
make repl
```

Then:

```bash
telnet 127.0.0.1 9000
```

The REPL runs on the VM thread and uses the dr compiler’s lexer, parser and code generator. Enter dr code to evaluate it, or use commands beginning with `:` to inspect SimpleVM.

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

`:modules` is especially useful for studying the module linker: it shows each ModuleRecord, imports and evaluation state.

The console defaults to `127.0.0.1`. It has no authentication/TLS. Do not expose it to an untrusted network.


## Working with classes

The REPL sees classes declared in the entry module. It also accepts new classes one declaration at a time. Referenced classes must already exist, except for a self-reference.

```text
> class Counter { int value; Counter(int n) { this.value = n; } int inc() { this.value = this.value + 1; return this.value; } }
> Counter c = new Counter(41);
> c.inc()
42
> c.value
42
```

The REPL installs a class and its methods together. If compilation or bytecode analysis fails, correct the declaration and retry with the same class name.

Use `:globals` to see instance names and `:heap` to inspect the allocation count.
