# dr language guide

[Project home](../README.md) · [Quick start](../README.md#quick-start) · [Modules](MODULES.md) · [Runtime architecture](ARCHITECTURE.md)

A dr program starts in an entry module with an `int main()` function. The compiler follows imports from that file. SimpleVM initializes module globals before calling `main`, then dispatches pending timers. Run the commands below from the repository root after `make`.

- [Numbers](#numbers)
- [Classes and fields](#classes-and-fields)
- [Constructors and methods](#constructors-and-methods)
- [Module and class values](#module-and-class-values)
- [Containers](#containers) · [Timers](#timers) · [Exceptions](#exceptions)
- [Native functions](#native-functions)
- [Garbage collection](#garbage-collection) · [Numeric JIT](#numeric-jit)

## Numbers

```text
6 * 7       -> 42        (int)
7 / 2       -> 3         (int division)
7.0 / 2     -> 3.5       (double)
2.5 * 4     -> 10        (double)
```

`int -> double` is the only implicit numeric conversion. Array literals require a single element type, such as `[1.0, 2.0]` for `double[]`.

## Classes and fields

Declare a class at module scope. Fields are public and have fixed types.

```dr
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
| Array or map | Fresh empty container |
| Another class or the same class | Null reference |

Class variables declared without an initializer also start as null references. Assign an instance before accessing fields. Dereferencing a null reference raises a VM error. There is no `null` literal yet.

Classes are private by default. Use `export class` to make a class available to importers and to name it in exported signatures. Native calls accept only `int`, `double` and `string`. Inheritance is unsupported. Arrays and maps can hold instances.

Run [the example](../examples/classes.dr) and the class tests.

```bash
./build/compiler examples/classes.dr build/classes.s
./build/assembler build/classes.s build/classes.b
./build/vm build/classes.b
make class-tests
```

## Constructors and methods

```dr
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

Run [the complete example](../examples/methods.dr) with these commands.

```bash
./build/compiler examples/methods.dr build/methods.s
./build/assembler build/methods.s build/methods.b
./build/vm build/methods.b
```

## Module and class values

Save the following example next to `examples/modules/counters.dr` so its relative imports resolve. The [library](../examples/modules/counters.dr) exports a class, a live count and two functions.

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

These references can be stored in globals, locals and fields, passed as arguments and returned from functions. They default to null. Use `new (choose())(7)` if a function returns the class to construct. The VM checks the defining module and class when assigning an `object` to a named type. Two imports of one file share its initialized globals. See [module resolution and live bindings](MODULES.md).

The [full example](../examples/modules/main.dr) adds one more counter. It creates four counters and prints `11`, `20`, `30`, `40`, `4`, `4`.

```bash
./build/compiler examples/modules/main.dr build/values.s
./build/assembler build/values.s build/values.b
./build/vm build/values.b
```

## Dynamic containers, timers and exceptions

[game_loop.dr](../examples/game_loop.dr) stores the same player in a party and an online registry. It catches a missing player, then schedules a method that restores health and cancels its own timer.

```bash
./build/compiler examples/game_loop.dr build/game_loop.s
./build/assembler build/game_loop.s build/game_loop.b
./build/vm build/game_loop.b
make game-tests
```

### Containers

The next three snippets show statements inside a function. They use the [game loop](../examples/game_loop.dr) player class.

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
Player player = new Player("Alice");
player.timer = setInterval(player.recover, 1000, 1);
int once = setTimeout(player.recover, 500, 1);
clearTimeout(once);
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

## Native functions

Declare the dr signature, shared library and C symbol together. This declaration matches the function in [native_test.cpp](../examples/native_test.cpp).

```dr
native int add(int a, int b) from "./build/libnative_test.so" symbol "native_add";

int main() {
    print(add(7, 8)); // 15
    return 0;
}
```

Use C linkage (`extern "C"` in C++) and match the signature exactly. dr passes `int`, `double` and `string` as 32-bit integers, doubles and null-terminated strings. Keep returned string storage valid until the VM copies it. A relative library path starts at the process working directory. Native calls run synchronously on the VM thread.

See [native declarations](../examples/native_api.dr) and the [FFI implementation](ARCHITECTURE.md#ffi).

## Garbage collection

SimpleVM automatically reclaims unreachable strings, instances, arrays and maps, including cycles. The first collection runs after about 256 KiB of managed allocations. All supported bytecode versions benefit from automatic collection. In dr, `gc()` requests a full collection and returns the number of objects it reclaimed. The REPL exposes `:heap` for statistics and `:gc` for a manual collection.

The [GC example](../examples/gc.dr) links a player to a room whose party array points back to the player. It prints `0`, `10`, `3`, `0`. Removing the last registry entry makes all three objects collectible. The registry remains reachable.

```bash
./build/compiler examples/gc.dr build/gc.s
./build/assembler build/gc.s build/gc.b
SVM_GC_TRACE=1 ./build/vm build/gc.b
make gc-tests
```

A collection pauses the VM thread. See [heap and GC](ARCHITECTURE.md#heap) for root lifetimes, memory estimates and stress testing.

## Numeric JIT

On x86-64 the VM starts compiling eligible functions at the fifth call. The [player example](../examples/jit.dr) combines integer and double arithmetic, live globals, a branch, and writes to the current player's health. Two players use the same compiled method. A division by zero reaches the caller's dr exception handler.

```bash
./build/compiler examples/jit.dr build/jit.s
./build/assembler build/jit.s build/jit.b
SVM_JIT_TRACE=1 ./build/vm build/jit.b
SVM_JIT_DISABLE=1 ./build/vm build/jit.b
make jit-tests
```

Both modes print `45`, `82`, `double division by zero` and `7`. The trace goes to stderr. In the REPL, `:jit` shows how many calls entered machine code and how many failed an entry check.

Compilation covers numeric leaf functions, including methods on a known receiver. A function that allocates objects, calls another function, accesses containers or installs an exception handler runs in the interpreter. Its callees can still compile independently. See [JIT architecture](ARCHITECTURE.md#numeric-jit) and the [benchmark instructions](../tests/README.md#jit).
