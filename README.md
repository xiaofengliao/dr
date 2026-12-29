# The dr programming language

The official name of the language is **dr**, written in lowercase. This repository contains the dr compiler, the assembler and **SimpleVM**, a C++ virtual machine for running dr programs.

The compiler translates dr source files (`.src`) into text bytecode (`.s`). The assembler writes a binary package (`.b`) for SimpleVM. Programs with class declarations use **SVM7**. Other programs keep the **SVM6** format.

dr supports static modules, [classes and fields](#classes-and-fields), [constructors and methods](#constructors-and-methods), numeric and string operations, arrays, native functions and timers.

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

This example builds a single SVM6 package that preserves the individual modules.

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

Classes are module-local. They can appear in private globals and function signatures. Exported signatures and native calls cannot expose class types. Inheritance and arrays of instances are not supported.

Run [the example](examples/classes.src) and the class tests from the project root after `make`.

```bash
./build/compiler examples/classes.src build/classes.s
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
- Calls resolve statically. Names must be unique within a class, including field and method names. Each class may define one constructor. Overloading and static methods are not supported.
- Calling a method on a null reference raises a VM error, even if the method does not read any fields.

Run [the complete example](examples/methods.src) after `make`.

```bash
./build/compiler examples/methods.src build/methods.s
./build/assembler build/methods.s build/methods.b
./build/vm build/methods.b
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

## Modules in dr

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
         serialize SVM6 or SVM7 ModuleRecords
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
