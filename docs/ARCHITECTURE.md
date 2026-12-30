# SimpleVM architecture (SVM6 / SVM7 / SVM8 / SVM9)

[运行时类图与源码导读（中文）](VM_CLASSES.md)

SimpleVM runs programs written in **dr**. The diagram follows a dr program from source modules to a bytecode package and then through the runtime.

```text
dr source modules (.dr)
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
 SVM6 / SVM7 / SVM8 / SVM9 binary module package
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
| ObjString/ObjContainer/ObjInstance   Timers      |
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
MODULE   -> moduleIndex
CLASS    -> { moduleIndex, classIndex }
```

`double` is therefore a real runtime primitive, not a string/object workaround.

## Heap

SimpleVM uses a single-threaded, non-moving mark-and-sweep collector. `VMHeap` owns separate lists for strings, instances, arrays and maps. Removing a node destroys its C++ backing storage. References to survivors keep their original addresses. Modules, class layouts, functions and JIT code are owned separately by the VM.

### Roots and traversal

At an instruction boundary the VM visits these roots.

- Initialized globals in every module, including persistent REPL bindings.
- Local slots in every active frame, plus operand slots below that frame’s stack pointer. A local may keep an object alive until the slot is overwritten or its frame returns.
- Arguments of every active timer, including bound receivers. Queued jobs reference the same timer records by ID. A one-shot callback copies its arguments into a frame before the timer is removed.

The collector marks each object on first discovery. An iterative worklist follows instance fields, array elements and map values. Map keys own their integer or string data directly. Cycles and deeply linked objects require no C++ recursion. The sweep releases unreachable nodes and clears the mark bits on survivors.

### Scheduling and diagnostics

Automatic GC runs between instructions, after estimated allocation since the previous collection reaches the larger of 256 KiB and the last live heap estimate. Allocation during one instruction can exceed this budget. Growth of arrays and insertion of map entries also count. A full collection pauses dr execution and timer dispatch. The SVM9 instruction `COLLECT_GARBAGE` implements `gc()` and pushes the count of reclaimed objects. The REPL can also collect between commands.

No collection runs inside an instruction. This protects temporary values during construction, container operations and synchronous FFI calls. Native functions may borrow input strings only for the duration of the call. They must copy any data retained longer. The numeric JIT allocates no dr objects. Its leaf calls have no GC points.

Set `SVM_GC_TRACE=1` for per-collection statistics on stderr. Set `SVM_GC_STRESS=1` to collect at the next instruction boundary after any managed allocation. Stress mode changes the counts returned by explicit collections. Heap byte estimates include object sizes, string contents, instance and array capacities, map entries and string keys. They exclude allocator overhead, list and tree links, JIT code, native resources and other process memory.

## Class instances

The compiler resolves a class to its module-local index and each field to a zero-based slot in declaration order. The [shared bytecode definitions](../src/bytecode.h) keep the type tags and opcodes consistent across the compiler, assembler and VM.

| Instruction | Stack before → after | Action |
| --- | --- | --- |
| `NEW_OBJECT i` | ∅ → instance | Allocate an `ObjInstance` with default field values from class layout `i`. |
| `PUSH_NULL` | ∅ → null | Initialize an unassigned class reference. |
| `CHECK_RECEIVER i` | instance → instance | Verify that the receiver is non-null and belongs to class `i` in the current module. |
| `GET_FIELD n` | instance → value | Read field slot `n`. |
| `SET_FIELD n` | instance, value → ∅ | Write field slot `n`. |

`ObjInstance` stores module and class indices plus a pointer to contiguous `Value` slots. Indices remain valid when the REPL adds a class and the layout vector grows. The VM checks the receiver and slot bounds on every access. The compiler checks field types. The JIT can access numeric fields on a verified receiver. Allocation and general object operations run in the interpreter.

### Instance calls

The compiler stores constructors and methods in the module function table with qualified names such as `Person.<init>` and `Person.grow`. It registers all the signatures before compiling bodies, so methods may call each other regardless of declaration order.

For `new Person("Alice", 18)`, the VM allocates a default-initialized instance, then passes that instance and the two arguments to the constructor via `CALL`. The constructor ends with `LOAD 0` and `RETURN`. A class with no explicit constructor only needs `NEW_OBJECT`.

For `p.grow()`, the compiler evaluates `p` once, emits `CHECK_RECEIVER`, evaluates any explicit arguments, then emits `CALL` with the statically resolved function index. The first local holds `this`. Instances store only their own field values and layout indices. All instances of a class share the compiled method bodies.

### Module and class values in SVM8

Module and class references fit into the existing tagged union. They refer to VM-owned tables and require no heap allocation. An instance still lives on the VM heap.

| Instruction | Stack before → after | Action |
| --- | --- | --- |
| `PUSH_CLASS i` | ∅ → class | Form a reference to local class slot `i`. |
| `PUSH_IMPORT i` | ∅ → module or class | Read a linked namespace or class import. |
| `GET_MEMBER name` | receiver → value | Read an export or public instance field. |
| `SET_MEMBER name` | instance, value → ∅ | Check and update a field in its defining module. |
| `SET_DYNAMIC_INDEX` | array, index, value → ∅ | Validate an element write through a dynamic member. |
| `CONSTRUCT n` | class, n arguments → instance | Allocate and invoke the defining constructor, if present. |
| `INVOKE n name` | receiver, n arguments → result | Call an exported function, native function or instance method. |
| `CHECK_TYPE code` | value → checked value | Check a dynamic result against a declared type and widen integers to doubles where required. |

The compiler copies the public layout and method signatures of named class imports into its symbol table. Execution uses the defining module's layout and method bodies. For a dynamic call, the VM validates the arguments against that module's signature before entering the function. An imported class name in a signature resolves through that module's own imports.

### SVM9 containers and error handling

An `ObjContainer` carries a type descriptor and the index of its defining module. `ObjArray` uses contiguous, growable value storage. `ObjMap` stores integer or string keys by value. The VM checks container identity even when empty, so a mutable array of one class cannot be passed as an array of another. `NEW_CONTAINER` reads an element count and type code. `CONTAINER_CALL` reads an argument count and method name. Dynamic access through a module or object uses the same implementation via `INVOKE` and `GET_MEMBER`.

`TRY_BEGIN` saves the catch target and operand stack depth in the current frame. Stack analysis includes a second path to the catch block with one extra value for the message. `TRY_END` drops the handler on normal execution. `THROW` or a VM runtime error unwinds frames to the closest handler, restores its saved depth, pushes the message and resumes there. A return releases the frame and its handlers together.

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

## Numeric JIT

[The x86-64 compiler](../src/vm/jit.h) handles leaf functions returning `int` or `double`. The default threshold is five calls, including calls through imports and timer callbacks. Entry points and module initializers remain interpreted. No bytecode format change is required.

| Supported operations | Implementation |
| --- | --- |
| Numeric constants, locals, conversion and arithmetic | 32-bit integer operations and scalar SSE2 double operations, with signed integer promotion for mixed expressions |
| Signed division | Widen to 64 bits before division and narrow the result, matching the interpreter for `INT_MIN / -1` |
| Comparison, branches and loops | Signed integer comparison or ordered floating-point comparison, with native jumps |
| Numeric globals | Read and write local bindings, and read named imports through the linked target slot |
| Numeric instance fields | Read and write the verified method receiver's fields |

### Analysis and entry checks

`JitPlan::analyze` propagates types through the reachable control-flow graph after stack-depth verification. Operand types must agree at joins. A local whose incoming types differ becomes unknown until the next definite store. Loading an unknown local or encountering an unsupported instruction keeps the function interpreted. Analysis is bounded to 16,384 instructions and a conservative four-million-slot state budget.

At every native entry, `prepare` checks arguments, receiver identity, field tags and global initialization and types. It resolves addresses anew because REPL declarations can relocate globals and different calls may target different objects. A failed check selects the interpreter before any stores occur. Machine code embeds slot indices only. Failed code generation disables further attempts for that function.

### Execution and exceptions

Compiled code receives `FrameData*` and a table of validated `Value*` slots. The argument vector holds the locals and the VM reuses a numeric operand stack. No interpreter frame is pushed. Types inferred during analysis let the emitter skip intermediate tag writes. A successful call writes a tagged result to slot zero, sets `sp` to one and returns a success status.

Integer zero and both signed floating-point zeros return separate error statuses. The VM raises the corresponding runtime error after leaving machine code. A caller's `catch` or the timer error boundary handles it. Earlier stores remain visible and are never replayed. Native code cannot allocate dr objects, enter the VM recursively or suspend for collection.

Set `SVM_JIT_DISABLE=1` to run the interpreter alone or `SVM_JIT_TRACE=1` to see compilation and compilation failures. The REPL reports per-function entry counts with `:jit`.

## FFI

The VM owns type metadata and Value <-> C conversion. `libffi` handles machine ABI details. FFI types now include:

```text
int32
 double
const char* / string
```

## Event loop

`libuv` detects timers/TCP readiness. libuv callbacks enqueue VM work; dr callbacks execute later on the VM thread with run-to-completion semantics.

A timer owns a module-qualified `FunctionAddress`, the captured arguments and an optional receiver in argument slot zero. Only its ID enters the ready queue. Cancelling removes the ID from the live timer table, so even queued callbacks can be skipped. Each callback starts in its own frame. An uncaught runtime error cancels that timer and leaves the event loop available to other tasks.

Networking and persistence can use native libraries through the existing C ABI. Synchronous FFI calls block the VM thread. Asynchronous completion from another thread would require a safe event queue and a bridge back into the VM. This timer API does not provide that bridge.

## REPL

The remote REPL uses the same Flex/Bison/AST/CodeGenerator pipeline as dr source files. It executes in the entry module and can see that module's local symbols and already-linked imports.

The linked module graph is intentionally immutable from the REPL in this version: adding an `import` interactively is rejected. This avoids inventing a second dynamic module model on top of the static ESM-like system.
