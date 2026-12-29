# Modules in dr and SimpleVM bytecode

The **dr** language uses an **ESM-like static module system**. Each source file defines a module with explicit imports and exports.

## Source syntax

```text
// math.src
export int counter = 1;

export int add(int a, int b)
{
    return a + b;
}
```

```text
// program.src
import { counter, add } from "./math.src";

int main()
{
    print(counter);
    print(add(10, 20));
}
```

Supported simplifications:

- file-path module specifiers only;
- named imports only;
- no import aliases;
- no `export { ... }` lists or re-exports;
- no dynamic `import()`;
- only the entry module may define `main`.

These simplify syntax/ecosystem rules while preserving the runtime mechanisms worth studying.

## 1. Resolve

`src/compiler/compiler.cpp` resolves an import relative to the importing source file and canonicalizes the path.

```text
/project/main.src + ./math.src
             |
             v
/project/math.src
```

The canonical path is the module identity. The compiler caches it, so the same file reached through multiple dependency paths becomes one source `ModuleRecord`.

## 2. Build the module graph

The compiler parses each module independently. It does **not** concatenate source text.

```text
program.src
   |----> math.src
   |----> metrics.src ----> math.src
   |----> timers.src
   `----> cycle_a.src <----> cycle_b.src
```

A first pass records exported interfaces. A second pass type-checks/compiles each module using those interfaces. This permits circular dependency graphs because symbol discovery does not require module execution.

## 3. Module records in SVM6 and SVM7

Classes are local to a module. If any module declares a class, the assembler writes SVM7 and includes a class table in every module, possibly empty. A table entry stores the class name, field count and ordered pairs of field names and types. Type code `C:Person` encodes an instance tag followed by the name `Person` in the binary. SVM6 omits the table and keeps its original type codes.

The textual and binary formats contain distinct modules:

```text
Module
  id
  initFunction
  mainFunction
  classes[]   (SVM7 only)
  globals[]
  imports[]
  exports[]
  natives[]
  functions[]
```

`build/program.b` is therefore a module package/container, not one flattened function table.

## 4. Link

At VM load time, `linkModules()` resolves every import to an exported binding:

```text
main import "counter"
        |
        v
ImportBinding
  targetModule = math
  targetIndex  = global slot 0
```

Names are used during link. Normal execution uses `targetModule + targetIndex`; it does not repeatedly hash the string `"counter"`.

Cross-module bytecodes include:

```text
CALL_IMPORT
LOAD_IMPORT_GLOBAL
PUSH_IMPORT_FUNCTION
```

This is the important ESM-like idea: a static binding is established before evaluation.

## 5. Module globals and live bindings

Each module owns a separate global environment:

```text
math.globals[0]    -> counter
main.globals[...]  -> unrelated slots
```

An imported global is not copied. `LOAD_IMPORT_GLOBAL` follows the linked binding and reads the target module's slot every time.

Therefore:

```text
print(counter);       // 1
bump_counter();       // math.counter becomes 2
print(counter);       // 2
```

This demonstrates a live binding.

Assignments to an imported binding are rejected by the compiler. Mutating an object reached through a binding (for example an imported array's element) is still allowed, analogous to ESM's read-only binding versus mutable referenced object.

## 6. Instantiate/link versus evaluate

All modules/functions/globals/imports/exports are loaded and linked before any module initializer runs.

Then evaluation follows dependencies:

```text
NEW -> EVALUATING -> EVALUATED
```

Every source-level top-level global declaration is compiled into a hidden per-module `__module_init__` function.

This keeps module construction/linking separate from executing initialization code.

## 7. Cycles and TDZ-like behavior

For `A -> B -> A`, when evaluation reaches A a second time and sees `EVALUATING`, it does not recursively create/load A again.

Global slots start uninitialized. Reading a local/imported global before its module initializer has stored the value throws:

```text
imported binding accessed before initialization
```

This is a deliberately small analogue of ESM temporal-dead-zone behavior in cyclic initialization.

## 8. Function identity is module-qualified

A runtime function reference is:

```cpp
struct FunctionAddress {
    uint32_t moduleIndex;
    uint32_t functionIndex;
};
```

So callbacks, timers, interpreter calls and JIT dispatch can distinguish `a.src::foo` from `b.src::foo` even when both use local slot 0.

This is also why the event loop remains compatible with modules: timer tasks store a `FunctionAddress`, not a global flat function index.
