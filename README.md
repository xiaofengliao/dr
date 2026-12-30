# The dr programming language

**English** · [简体中文](README.zh-CN.md)　|　[Quick start](#quick-start) · [Language guide](docs/LANGUAGE.md) · [Examples](#examples) · [Architecture](docs/ARCHITECTURE.md) · [Contributing](#contributing)

![dr toolchain — the compiler reads .dr files, the assembler packages .s instructions, and SimpleVM runs .b bytecode](docs/toolchain.svg)

**dr** is a statically typed programming language for event-driven programs. Write game rules in dr, keep state in objects, and call native libraries for services such as networking and storage.

This repository contains the **dr compiler**, **bytecode assembler**, and **SimpleVM**, a C++17 runtime. You can read the instructions the compiler emits, run them in the interpreter, and watch hot numeric methods compile to x86-64 machine code.

## Quick start

Build on **Linux x86-64** with GNU Make 4.3 or newer. On Debian or Ubuntu, install the build tools and development libraries first.

```bash
sudo apt install git build-essential flex bison libasmjit-dev libffi-dev libuv1-dev
git clone https://github.com/xiaofengliao/simple_virtual_machine.git
cd simple_virtual_machine
make -j4
make run
```

`make run` compiles [examples/program.dr](examples/program.dr) and its imports into a single package. The demo calls a native library and schedules two timers. The last lines of [standard output](tests/expected_output.txt) show when the callbacks run.

```text
== event loop ==
sync start
sync end
fast timer
slow timer
```

JIT diagnostics go to standard error. Run commands from the repository root so the demo can load `./build/libnative_test.so`.

## Your first dr program

Save this as `countdown.dr` in the repository root. Each tick schedules the next call on the same object.

```dr
class Countdown {
    int remaining;

    int tick() {
        print(this.remaining);
        this.remaining = this.remaining - 1;
        if (this.remaining > 0) {
            setTimeout(this.tick, 1000);
        }
        return this.remaining;
    }
}

int main() {
    Countdown clock = new Countdown();
    clock.remaining = 3;
    clock.tick();
    return 0;
}
```

```bash
./build/compiler countdown.dr build/countdown.s
./build/assembler build/countdown.s build/countdown.b
./build/vm build/countdown.b
```

The program prints `3` immediately. By the time it prints `2` and `1` at one-second intervals, `main` has returned. Each pending timer keeps the `Countdown` instance reachable. After the last tick, the event loop has no work left and the process exits.

## Examples

To run another example, replace `countdown.dr` in the compiler command with any entry file below. The assembler and VM commands stay the same.

| Entry file | What to look for |
| --- | --- |
| [examples/modules/main.dr](examples/modules/main.dr) | Pass a class to a factory. Two imports share the same live counter. |
| [examples/game_loop.dr](examples/game_loop.dr) | Find a player in a map, handle an offline player, and stop a healing timer at full health. |
| [examples/gc.dr](examples/gc.dr) | Remove one registry entry to reclaim a player, a room, and an array that reference each other. |
| [examples/jit.dr](examples/jit.dr) | Two players share a compiled method. A dr handler catches division by zero in native code. |
| [examples/tour/main.dr](examples/tour/main.dr) | Follow six rounds of scoring from source to heap objects in the [walkthrough](examples/tour/README.md) (中文). |

## Inside SimpleVM

- **Modules and types.** Imports share initialized state. A `module` exposes live exports, a `type` holds a class, and `new` creates an independent instance. See [modules and linking](docs/MODULES.md).
- **Memory.** A tracing mark-and-sweep collector reclaims unreachable strings, instances, arrays, and maps, including cycles. Collection pauses the VM thread. See [heap and GC](docs/ARCHITECTURE.md#heap).
- **Execution.** The interpreter starts each program. From the fifth call, eligible numeric leaf functions can run as machine code. Failed entry checks fall back to the interpreter. See [numeric JIT](docs/ARCHITECTURE.md#numeric-jit).
- **Native extensions.** dr calls C ABI functions through libffi. Compare the [dr declarations](examples/native_api.dr) with the [C++ implementation](examples/native_test.cpp).

**Server use.** The runtime is experimental. libuv dispatches work on a single VM thread. A blocking native call or an infinite loop stalls every callback. Keep I/O nonblocking and handle errors inside recurring callbacks. An uncaught error cancels that timer, which can leave the process with no work.

### Inspect a running program

Run `make repl`, then connect from a second terminal with `telnet 127.0.0.1 9000`. The console evaluates dr in the demo's entry module. Try `counter` to read an imported global, `:heap` to inspect allocations, `:jit` to inspect compiled functions, and `:shutdown` to stop the VM.

The [debug console](docs/REMOTE_REPL.md) allows code execution without authentication or encryption. Keep it on loopback.

## Contributing

Start with the [architecture overview](docs/ARCHITECTURE.md) or the [runtime class diagram](docs/VM_CLASSES.md) (中文). Follow a change through the [grammar](src/compiler/parser.y), [code generator](src/compiler/codegen.cpp), [bytecode definitions](src/bytecode.h), [assembler](src/assembler/assembler.cpp), and [VM](src/vm/vm.cpp).

For a bug report, include a minimal `.dr` file, the command you ran, and the expected and actual output. For a behavior change, add a regression case and run the relevant [test suites](tests/README.md).

```bash
make all build/program.b
make class-tests game-tests gc-tests jit-tests runtime-tests
./build/vm build/program.b | diff -u tests/expected_output.txt -
```

See the [JIT benchmark](tests/README.md#jit) for a reproducible comparison with the interpreter.
