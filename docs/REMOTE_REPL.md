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

The `:jit` command reports whether each function is eligible and compiled. `native_runs` counts entries into generated code, including calls that raise a division error. `guard_misses` counts calls redirected to the interpreter by argument, receiver or binding checks. Reloading the VM with `SVM_JIT_DISABLE=1` disables compilation.

Debug commands:

```text
:modules
:heap
:gc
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

The REPL sees local classes, imported classes and namespace bindings in the entry module. New imports still require recompiling the entry file. With the [counter example](../examples/modules/main.dr) loaded, try `module m = counters;`, `type ctor = m.Counter;`, `Counter c = new ctor(3);` and `c.increment()` in sequence. It also accepts new classes one declaration at a time. Referenced classes must already exist, except for a self-reference.

```text
> class Counter { int value; Counter(int n) { this.value = n; } int inc() { this.value = this.value + 1; return this.value; } }
> Counter c = new Counter(41);
> c.inc()
42
> c.value
42
```

The REPL installs a class and its methods together. If compilation or bytecode analysis fails, correct the declaration and retry with the same class name.

Use `:globals` to see instance names and `:heap` to inspect managed object counts.


## Inspecting timers and containers

Use `:tasks` to inspect active timers and queued callbacks. Use `:heap` for object counts, estimated bytes, collection count, cumulative objects reclaimed and the current allocation budget. Counts can include objects awaiting collection. Use `:gc` to run a full collection and see how many objects it freed. Persistent REPL globals stay reachable until reassigned. `:shutdown` cancels active timers and closes the console.

```text
> map<int, string> players;
> players[7] = "Alice";
> players.keys()
[7]
> try { print(players[9]); } catch (Error e) { print(e.message); }
map key not found: 9
```
