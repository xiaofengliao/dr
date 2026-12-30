# Modules in dr and SimpleVM bytecode

The **dr** language uses an **ESM-like static module system**. Each source file defines a module with explicit imports and exports.

## Source syntax

```text
// math.dr
export int counter = 1;

export int add(int a, int b)
{
    return a + b;
}
```

```text
// program.dr
import { counter, add } from "./math.dr";

int main()
{
    print(counter);
    print(add(10, 20));
}
```

### Namespaces and public classes

```dr
// items.dr
export class Item {
    int value;
    Item(int n) { this.value = n; }
}
export Item create(int n) { return new Item(n); }
```

```dr
// main.dr
import * as items from "./items.dr";
import { Item, create } from "./items.dr";

type select(module library) { return library.Item; }

int main() {
    type ctor = select(items);
    Item one = new ctor(1);
    Item two = create(2);
    object three = new items.Item(3);
    print(one.value + two.value + three.value);
    return 0;
}
```

A namespace holds the index of the linked module. Access through a namespace reads live exported globals, calls exported functions and native functions, and obtains exported class values. Exported functions can also serve as callbacks, as in `setTimeout(items.done, 0)` when `done` takes no parameters. Assigning to a namespace member is forbidden. An exported instance's public fields remain mutable.

Use a named import to declare variables with a specific class name. The compiler checks that class's fields, method signatures and constructor. Use `object` for a value that may hold instances of different classes. Member access on `module` or `object`, and construction through `type`, are checked by the VM. A class reference identifies its defining module and class slot. A class with the same spelling in another module has a distinct identity.

### Current limits

- Module specifiers use file paths.
- Named imports keep their original names. A namespace import requires an alias.
- Export lists, re-exports and dynamic `import()` are unsupported.
- Only the entry module may define `main`.

## 1. Resolve

`src/compiler/compiler.cpp` resolves an import relative to the importing source file and canonicalizes the path.

```text
/project/main.dr + ./math.dr
             |
             v
/project/math.dr
```

The canonical path is the module identity. The compiler caches it, so the same file reached through multiple dependency paths becomes one source `ModuleRecord`.

## 2. Build the module graph

The compiler parses each module independently. It does **not** concatenate source text.

```text
program.dr
   |----> math.dr
   |----> metrics.dr ----> math.dr
   |----> timers.dr
   `----> cycle_a.dr <----> cycle_b.dr
```

A first pass records exported interfaces. A second pass type-checks/compiles each module using those interfaces. This permits circular dependency graphs because symbol discovery does not require module execution.

## 3. Bytecode versions

SVM6 omits the class table. SVM7 includes one table per module, possibly empty. A table entry stores the class name and ordered field names and types. Type code `C:Person` names a local or imported class in the module defining the signature.

SVM8 keeps the SVM7 table and adds value type codes `M` (module), `T` (class) and `O` (any class instance). Binding kind `C` identifies a class export or named class import. A namespace import uses kind `M` and the imported name `*`. The assembler selects the version automatically.

SVM9 adds typed array and map records. The text codes `A:C:Player`, `K:C:Player` and `V:C:Player` describe `Player[]`, `map<int, Player>` and `map<string, Player>`. Primitive arrays keep the original codes. The binary descriptor for each new container includes the element type. The VM checks instance types against the module that created the container.

The textual and binary formats contain distinct modules:

```text
Module
  id
  initFunction
  mainFunction
  classes[]   (SVM7 through SVM9)
  globals[]
  imports[]
  exports[]
  natives[]
  functions[]
```

`build/program.b` is therefore a module package/container, not one flattened function table.

## 4. Link

At VM load time, `linkModules()` resolves namespace imports to the target module and named imports to individual exports.

```text
main import "counter"
        |
        v
ImportBinding
  targetModule = math
  targetIndex  = global slot 0
```

Named bindings use `targetModule + targetIndex` after linking. A namespace member is looked up by name in the target export table at runtime.

Cross-module bytecodes include:

```text
CALL_IMPORT
LOAD_IMPORT_GLOBAL
PUSH_IMPORT_FUNCTION
PUSH_IMPORT
GET_MEMBER
INVOKE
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

So callbacks, timers, interpreter calls and JIT dispatch can distinguish `a.dr::foo` from `b.dr::foo` even when both use local slot 0.

The timer table stores a `FunctionAddress` and captured arguments for each ID. The event queue carries the IDs.
