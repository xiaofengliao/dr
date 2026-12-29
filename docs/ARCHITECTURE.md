# SimpleVM architecture (SVM6 / SVM7)

[运行时类图与源码导读（中文）](VM_CLASSES.md)

SimpleVM runs programs written in **dr**. The diagram follows a dr program from source modules to a bytecode package and then through the runtime.

```text
dr source modules (.src)
     |
 Flex/Bison -> AST
     |
 module resolver + interface pass
     |
 CodeGenerator
     |
 textual bytecode
     |
 assembler
     |
 SVM6 / SVM7 binary module package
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
| ObjString/ObjArray/ObjInstance   FunctionAddress  |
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

The VM requests large host-memory blocks and performs aligned bump-pointer allocation within them. Strings, arrays, class instances and their backing storage live in that VM-managed heap.

There is intentionally no GC in this teaching version. Blocks are reclaimed when the VM heap is reset/destroyed.

## Class instances

The compiler resolves a class to its module-local index and each field to a zero-based slot in declaration order. The [shared bytecode definitions](../src/bytecode.h) keep the type tags and opcodes consistent across the compiler, assembler and VM.

| Instruction | Stack before → after | Action |
| --- | --- | --- |
| `NEW_OBJECT i` | ∅ → instance | Allocate an `ObjInstance` with default field values from class layout `i`. |
| `PUSH_NULL` | ∅ → null | Initialize an unassigned class reference. |
| `CHECK_RECEIVER i` | instance → instance | Verify that the receiver is non-null and belongs to class `i` in the current module. |
| `GET_FIELD n` | instance → value | Read field slot `n`. |
| `SET_FIELD n` | instance, value → ∅ | Write field slot `n`. |

`ObjInstance` stores module and class indices plus a pointer to contiguous `Value` slots. Indices remain valid when the REPL adds a class and the layout vector grows. The VM checks the receiver and slot bounds on every access. The compiler checks field types. Functions with these opcodes run in the interpreter.

### Instance calls

The compiler stores constructors and methods in the module function table with qualified names such as `Person.<init>` and `Person.grow`. It registers all the signatures before compiling bodies, so methods may call each other regardless of declaration order.

For `new Person("Alice", 18)`, the VM allocates a default-initialized instance, then passes that instance and the two arguments to the constructor via `CALL`. The constructor ends with `LOAD 0` and `RETURN`. A class with no explicit constructor only needs `NEW_OBJECT`.

For `p.grow()`, the compiler evaluates `p` once, emits `CHECK_RECEIVER`, evaluates any explicit arguments, then emits `CALL` with the statically resolved function index. The first local holds `this`. Instances store only their own field values and layout indices. All instances of a class share the compiled method bodies.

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

`libuv` detects timers/TCP readiness. libuv callbacks enqueue VM work; dr callbacks execute later on the VM thread with run-to-completion semantics.

Timer callbacks store module-qualified `FunctionAddress` values, so imported callbacks and callbacks defined in other modules work correctly.

## REPL

The remote REPL uses the same Flex/Bison/AST/CodeGenerator pipeline as dr source files. It executes in the entry module and can see that module's local symbols and already-linked imports.

The linked module graph is intentionally immutable from the REPL in this version: adding an `import` interactively is rejected. This avoids inventing a second dynamic module model on top of the static ESM-like system.
