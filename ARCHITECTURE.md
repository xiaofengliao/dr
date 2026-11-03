# SimpleVM architecture (SVM6)

The project goal is to make a small runtime whose important mechanisms are structurally similar to production language runtimes.

```text
source modules
     |
 Flex/Bison -> AST
     |
 module resolver + interface pass
     |
 CodeGenerator
     |
 SVM6 textual bytecode
     |
 assembler
     |
 SVM6 binary module package
     |
     v
+----------------------- VM -----------------------+
| ModuleRegistry / linker / evaluator              |
|                                                   |
| Interpreter <------ shared Value/Frame ABI ---- JIT|
|      |                                            |
| Runtime services                                 |
|   Heap allocator   FFI(libffi)   EventLoop(libuv)|
|      |                                |           |
| ObjString/Array                  FunctionAddress  |
|                                                   |
| Remote REPL + debug console (entry module)       |
+---------------------------------------------------+
```

## Value representation

The interpreter/JIT-visible value has an explicit tag and union payload:

```text
INT      -> int32
DOUBLE   -> double
OBJECT   -> Obj*
FUNCTION -> { moduleIndex, functionIndex }
```

`double` is therefore a real runtime primitive, not a string/object workaround.

## Heap

The VM requests large host-memory blocks and performs aligned bump-pointer allocation within them. Strings, arrays, string character buffers and array element storage live in that VM-managed heap.

There is intentionally no GC in this teaching version. Blocks are reclaimed when the VM heap is reset/destroyed.

## Number execution

Bytecode now contains:

```text
PUSH_DOUBLE
MUL
DIV
TO_DOUBLE
```

Arithmetic rules:

- `int op int` stays `int` for `+ - * /` (`/` truncates toward zero);
- if either operand is `double`, arithmetic returns `double`;
- `>` accepts int/double and returns int `0/1`;
- assignment/argument/return conversion supports implicit `int -> double` only;
- `double[]` is supported;
- array literals intentionally require all elements to have exactly one element type.

## Baseline JIT

The x86-64 baseline JIT continues to share the interpreter's `FrameData` and `Value` layout. It currently handles the deliberately small pure-int subset:

```text
PUSH LOAD STORE ADD SUB MUL GT JMP JMP_IF_FALSE RETURN
```

`double`, division, globals/imports, objects, FFI and event-loop operations remain interpreted/runtime-helper territory. This is intentional tiering, not a second VM.

## FFI

The VM owns type metadata and Value <-> C conversion. `libffi` handles machine ABI details. FFI types now include:

```text
int32
 double
const char* / string
```

## Event loop

`libuv` detects timers/TCP readiness. libuv callbacks enqueue VM work; language callbacks execute later on the VM thread with run-to-completion semantics.

Timer callbacks store module-qualified `FunctionAddress` values, so imported callbacks and callbacks defined in other modules work correctly.

## REPL

The remote REPL uses the same Flex/Bison/AST/CodeGenerator pipeline as normal source. It executes in the entry module and can see that module's local symbols and already-linked imports.

The linked module graph is intentionally immutable from the REPL in this version: adding an `import` interactively is rejected. This avoids inventing a second dynamic module model on top of the static ESM-like system.
