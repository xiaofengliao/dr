# The dr programming language

The official name of the language is **dr**, written in lowercase. This repository contains the dr compiler, the assembler and **SimpleVM**, a C++ virtual machine for running dr programs.

The compiler translates dr source files (`.dr`) into text bytecode (`.s`). The assembler writes a binary package (`.b`) for SimpleVM. The assembler chooses **SVM9** for typed containers, enhanced timers, exception handlers and explicit garbage collection, **SVM8** for module and class values or class exports, **SVM7** for basic classes and **SVM6** for older programs.

dr supports [module and class values](#module-and-class-values), [classes and fields](#classes-and-fields), [constructors and methods](#constructors-and-methods), numeric and string operations, arrays, native functions and timers.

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

`examples/program.dr` is the entry module. The compiler recursively discovers its imports:

```text
program.dr
  -> math.dr
  -> metrics.dr -> math.dr
  -> native_api.dr
  -> timers.dr
  -> cycle_a.dr <-> cycle_b.dr
```

This example builds a single SVM6 package that preserves the individual modules.

Compare stdout with [tests/expected_output.txt](tests/expected_output.txt).

To run the same steps manually after `make` (with JIT tracing enabled):

```bash
./build/compiler examples/program.dr build/program.s
./build/assembler build/program.s build/program.b
SVM_JIT_TRACE=1 ./build/vm build/program.b
```

The sample repeatedly calls imported `math.dr::hot_mul`, so after the hot threshold you should see a stderr line similar to:

```text
[jit] compiled .../math.dr::hot_mul after 5 calls
```

## Numeric JIT

On x86-64 the VM starts compiling eligible functions at the fifth call. The [player example](examples/jit.dr) combines integer and double arithmetic, live globals, a branch, and writes to the current player's health. Two players use the same compiled method. A division by zero reaches the caller's dr exception handler.

```bash
./build/compiler examples/jit.dr build/jit.s
./build/assembler build/jit.s build/jit.b
SVM_JIT_TRACE=1 ./build/vm build/jit.b
SVM_JIT_DISABLE=1 ./build/vm build/jit.b
make jit-tests
```

Both modes print `45`, `82`, `double division by zero` and `7`. The trace goes to stderr. In the REPL, `:jit` shows how many calls entered machine code and how many failed an entry check.

Compilation covers numeric leaf functions, including methods on a known receiver. A function that allocates objects, calls another function, accesses containers or installs an exception handler runs in the interpreter. Its callees can still compile independently. See [JIT architecture](docs/ARCHITECTURE.md#numeric-jit) and the [benchmark instructions](tests/README.md#jit).

## Classes and fields

Declare a class at module scope. The fields are public and have fixed types.

```text
class Person {
    string name;
    int age;
}

int main() {
    Person p = new Person();
    p.name = "Alice";
    p.age = 18;
    Person alias = p;
    alias.age = alias.age + 1;
    print(p.age); // 19
    return 0;
}
```

Each `new Person()` allocates a distinct instance. Assignment, arguments and return values copy the reference. Two classes with identical fields still have different types.

| Field type | Initial value |
| --- | --- |
| `int`, `double` | Zero |
| `string` | Empty string |
| `int[]`, `double[]`, `string[]` | Fresh empty array |
| Another class or the same class | Null reference |

Class variables declared without an initializer also start as null references. Assign an instance before accessing fields. Dereferencing a null reference raises a VM error. There is no `null` literal yet.

Classes are private by default. Use `export class` to make a class available to importers and to name it in exported signatures. Native calls accept only `int`, `double` and `string`. Inheritance is unsupported. Arrays and maps can hold instances.

Run [the example](examples/classes.dr) and the class tests from the project root after `make`.

```bash
./build/compiler examples/classes.dr build/classes.s
./build/assembler build/classes.s build/classes.b
./build/vm build/classes.b
make class-tests
```

## Constructors and methods

```text
class Person {
    string name;
    int age;

    Person(string name, int age) {
        this.name = name;
        this.age = age;
    }

    int grow() {
        this.age = this.age + 1;
        return this.age;
    }
}

int main() {
    Person p = new Person("Alice", 18);
    print(p.grow()); // 19
    return 0;
}
```

- A constructor has the class name and no return type. Fields receive their defaults before the constructor runs. The constructor returns the new instance implicitly. If omitted, the class has a zero-argument default constructor.
- Each instance method declares a return type and returns a value. Use `this.age` for a field and `this.grow()` for a method on the current instance. You can mutate its fields or return `this` for chaining. Reassigning `this` is an error.
- Calls on explicitly named instance types are checked at compile time. Names must be unique within a class, including field and method names. Each class may define one constructor. Overloading and static methods are not supported.
- Calling a method on a null reference raises a VM error, even if the method does not read any fields.

Run [the complete example](examples/methods.dr) after `make`.

```bash
./build/compiler examples/methods.dr build/methods.s
./build/assembler build/methods.s build/methods.b
./build/vm build/methods.b
```

## Module and class values

The [counter library](examples/modules/counters.dr) exports a class, a live count and two functions. Its [entry module](examples/modules/main.dr) uses both import forms.

```dr
import * as counters from "./counters.dr";
import { Counter } from "./counters.dr";

object create(type factory, int start) {
    return new factory(start);
}

int main() {
    module lib = counters;
    type factory = lib.Counter;
    Counter a = create(factory, 10);
    Counter b = new Counter(20);
    object c = new lib.Counter(30);
    print(a.increment());  // 11
    print(lib.created);   // 3
    return 0;
}
```

| dr type | Value | Example |
| --- | --- | --- |
| `module` | Read-only view of a module's exports | `module lib = counters;` |
| `type` | A class that can be passed to `new` | `type factory = Counter;` |
| `object` | An instance of any dr class | `object x = new factory(7);` |
| `Counter` | An instance of this specific imported class | `Counter y = x;` |

These references can be stored in globals, locals and fields, passed as arguments and returned from functions. They default to null. Use `new (choose())(7)` if a function returns the class to construct. The VM checks the defining module and class when assigning an `object` to a named type. Two imports of one file share its initialized globals.

Run the complete example, which creates four counters and prints `11`, `20`, `30`, `40`, `4`, `4`.

```bash
./build/compiler examples/modules/main.dr build/values.s
./build/assembler build/values.s build/values.b
./build/vm build/values.b
```

## Dynamic containers, timers and exceptions

[game_loop.dr](examples/game_loop.dr) stores the same player in a party and an online registry. It catches a missing player, then schedules a method that restores health and cancels its own timer.

```bash
make
./build/compiler examples/game_loop.dr build/game_loop.s
./build/assembler build/game_loop.s build/game_loop.b
./build/vm build/game_loop.b
make game-tests
```

### Containers

```dr
Player[] party = [];
map<int, Player> online;
party.push(new Player("Alice"));
online[42] = party[0];
if (online.has(42)) {
    print(online[42].name);
}
```

An uninitialized container declaration creates a fresh empty container. Assignment and argument passing share it. Both container types support indexed reads and writes, `.length` and `.clear()`. Clearing returns the previous entry count.

| Operation | Result |
| --- | --- |
| `party.push(p)` | New length |
| `party.pop()` | Removed last element |
| `party.remove(i)` | Removed element, with following elements shifted left |
| `online.has(key)` | 1 for an existing key, otherwise 0 |
| `online.remove(key)` | 1 for a removed key, otherwise 0 |
| `online.keys()` | Independent array of keys in ascending order |

Map keys are `int` or `string`. Array elements and map values may be numbers, strings, instances, class values or module values. Nested container types are unsupported. Invalid indices, missing keys and popping an empty array raise catchable errors.

### Timers

```dr
int id = setInterval(player.recover, 1000, 2);
setTimeout(announce, 500, "Welcome");
clearInterval(id);
```

Delays are integer milliseconds. A timeout permits zero and an interval requires a positive delay. Both return a positive ID. Use `clearTimeout(id)` or `clearInterval(id)` to cancel. Either returns 1 on success and 0 if already cancelled or finished. Functions and bound instance methods accept arguments after the delay. Arguments are evaluated once at registration. References, including the receiver, continue to point to the same objects. An uncaught callback error is reported and stops that timer. Other tasks continue running.

### Exceptions

```dr
try {
    if (party.length > 5) { throw "party is full"; }
    print(online[42].name);
} catch (Error e) {
    print(e.message);
}
```

Use `catch (string message)` to receive the message directly. A catch binding is local to its block. Both forms support rethrowing with `throw`. The nearest active handler catches explicit throws and VM runtime errors across dr calls. A handler does not roll back mutations. An error escaping startup or `main` terminates the program. There is no `finally` clause or custom exception hierarchy.

## Garbage collection

SimpleVM automatically reclaims unreachable strings, instances, arrays and maps, including cycles. The first collection runs after about 256 KiB of managed allocations. All supported bytecode versions benefit from automatic collection. In dr, `gc()` requests a full collection and returns the number of objects it reclaimed. The REPL exposes `:heap` for statistics and `:gc` for a manual collection.

The [GC example](examples/gc.dr) links a player to a room whose party array points back to the player. It prints `0`, `10`, `3`, `0`. Removing the last registry entry makes all three objects collectible. The registry remains reachable.

```bash
make
./build/compiler examples/gc.dr build/gc.s
./build/assembler build/gc.s build/gc.b
SVM_GC_TRACE=1 ./build/vm build/gc.b
make gc-tests
```

A collection pauses the VM thread. See [heap and GC](docs/ARCHITECTURE.md#heap) for root lifetimes, memory estimates and stress testing.

## Remote REPL

```bash
make repl
```

Then in another terminal:

```bash
telnet 127.0.0.1 9000
```

See the [REPL guide](docs/REMOTE_REPL.md) and [demo commands](examples/repl_demo.txt).

## Modules in dr

```text
// math.dr
export int counter = 1;

export int mul(int a, int b)
{
    return a * b;
}
```

```text
// program.dr
import { counter, mul } from "./math.dr";
```

Read [the module guide](docs/MODULES.md) before studying the implementation. The important path is:

```text
src/compiler/compiler.cpp
  resolve/cache/build interfaces
      -> src/compiler/codegen.cpp
         emit module-local bytecode + imports/exports
      -> src/assembler/assembler.cpp
         serialize SVM6 through SVM9 ModuleRecords
      -> src/vm/vm.cpp
         load -> linkModules() -> evaluateModule()
```

## Numeric rules in dr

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
