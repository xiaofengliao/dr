# SimpleVM 运行时类图

本项目的编程语言正式命名为 **dr**，两个字母均小写。SimpleVM 是运行 dr 程序的虚拟机，可读取 SVM6、支持类布局的 SVM7，支持模块值和类值的 SVM8，以及新增动态容器、定时器、异常处理和手动回收指令的 SVM9 字节码。

[放大查看 SVG](vm-classes.svg) · [打开 vm.cpp](../src/vm/vm.cpp) · [示例入口](../examples/program.dr)

![SimpleVM 核心类图。VM 持有模块、调用帧、JIT 引擎和堆。每个调用帧引用一个函数，帧中的 FrameData 指向局部变量和操作数栈。](vm-classes.svg)

实心菱形在持有者一端，空心三角指向父类。实线箭头表示指针引用，虚线箭头表示使用或创建。图中的连线描述静态关系，执行顺序从 [main()](../src/vm/vm.cpp#L3343) 看起。

1. [VM::load()](../src/vm/vm.cpp#L504) 读取二进制包，建立模块索引，链接导入，准备原生函数，并分析每个函数的栈深和 JIT 资格。
2. [VM::run()](../src/vm/vm.cpp#L696) 先[递归初始化模块](../src/vm/vm.cpp#L935)，再为入口函数压入调用帧，交给 [executeFrames()](../src/vm/vm.cpp#L1384) 解释执行。入口函数返回后进入事件循环。

## 跟一次函数调用

在 [program.dr 的循环](../examples/program.dr#L53) 里，`total` 从 1 开始，连续六次调用 [hot_mul(total, 2)](../examples/math.dr#L9)。默认开启 JIT 时，这六次调用共用 **一个 Function**，前四次创建解释器帧，后两次执行机器码。

| 对象 | 两次调用之间保留什么 |
| --- | --- |
| [Function](../src/vm/vm.cpp#L362) | 模块保存的指令、累计调用次数和编译后的机器码入口。 |
| [Frame](../src/vm/vm.cpp#L429) | 每次解释执行独立创建，包含指令位置、局部变量和操作数栈，返回时弹出。 |
| [FrameData](../src/vm/vm.cpp#L349) | 解释器和 JIT 共用的存储布局。`locals` 和 `stack` 分别指向局部存储和操作数栈，`sp` 记录当前栈深。 |

[executeCallImport()](../src/vm/vm.cpp#L1857) 通过模块索引和函数索引找到目标，再由 [invokeFunction()](../src/vm/vm.cpp#L1808) 增加调用计数并选择执行方式。

- **第 1 至 4 次**，解释器执行乘法，依次返回 2、4、8、16。
- **第 5 次**，计数达到[阈值 5](../src/vm/vm.cpp#L3318)。这个函数符合 JIT 条件且参数都是整数，VM 调用 [JitEngine::compile()](../src/vm/jit.h#L296)。编译成功后，本次就用机器码算出 32。
- **第 6 次**，直接复用 `Function::jit->code`，得到 64。

解释器调用 [pushFrame()](../src/vm/vm.cpp#L1269) 创建帧。机器码路径由 [executeJitFunction()](../src/vm/vm.cpp#L1875) 把参数向量用作局部存储，并复用 VM 的数值栈。机器码把结果写入 `stack[0]`，将 `sp` 设为 1，再把执行状态交还给 VM。

在[玩家伤害示例](../examples/jit.dr)中，`Player.hit` 同时使用玩家的 `hp` 字段和模块的 `factor`、`hits`。每次进入机器码前，VM 核对玩家所属的模块和类，重新取得当前对象的字段地址。因而两个玩家可以共用机器码，各自保留自己的生命值。除数为零时，机器码返回错误状态，VM 将它交给调用者的 `catch`，已完成的写入不会重放。

## 从 dr 类到堆对象

在 [Person 示例](../examples/classes.dr) 中，编译器按声明顺序把 `name` 和 `age` 分配到 0、1 两个槽位。

1. `new Person()` 生成 `NEW_OBJECT 0`。这里的 0 是模块内的类索引。[newObject()](../src/vm/vm.cpp#L2168) 按布局创建 [ObjInstance](../src/vm/vm.cpp#L166)，把两个字段分别初始化为空串和 0。
2. `Person alias = alice;` 复制包含对象指针的 `Value`，两个变量指向同一实例。
3. `alias.age = 19;` 用 `SET_FIELD 1` 写入第二个字段。`alice.age` 用 `GET_FIELD 1` 读到 19。两条指令都通过 [instanceField()](../src/vm/vm.cpp#L1974) 检查接收者和槽位边界。

## 从构造函数到实例方法

[方法示例](../examples/methods.dr) 中，`new Person("Alice", 18)` 先分配对象，再调用 `Person.<init>`。构造函数的局部变量槽位 0、1、2 依次保存 `this`、`name`、`age`。构造结束时，`LOAD 0` 和 `RETURN` 把初始化后的实例交还给调用方。

调用 `alice.grow()` 时，编译器根据 `alice` 的声明类型找到 `Person.grow`。虚拟机执行 `CHECK_RECEIVER`，检查对象是否为空以及所属模块和类是否一致，再用普通的 `CALL` 创建栈帧。方法中的 `this.getAge()` 会创建另一个栈帧，两个帧的槽位 0 指向同一个对象。

## 模块、类和实例分别保存什么

运行[跨模块示例](../examples/modules/main.dr)时，入口模块的索引为 0，计数器模块的索引为 1。两种导入写法都指向同一个 [counters.dr](../examples/modules/counters.dr)。

| dr 表达式 | VM 中的值 | 含义 |
| --- | --- | --- |
| `counters`、`library` | `ValueTag::MODULE`，模块索引为 1 | 读取 `library.created` 会查找模块 1 的导出表，读取当前全局槽位。 |
| `Counter`、`library.Counter`、`factory` | `ValueTag::CLASS`，`ClassAddress{1, 0}` | 三者引用同一份类布局，复制类值不会生成实例。 |
| `a`、`b`、`c`、`d` | 四个指向不同 `ObjInstance` 的 `Value` | 四次构造都执行模块 1 的构造函数。调用 `a.increment()` 后，各自的 `value` 为 11、20、30、40。 |

`type` 保存类值，`object` 可以保存任意类的实例。将 `object` 赋给 `Counter` 时，VM 会同时核对定义模块和类索引。两个模块各自声明的同名类，即使都位于各自类表的第 0 项，也不能互相替代。

## 玩家对象、定时器和异常

[游戏循环示例](../examples/game_loop.dr) 中，`online[42]` 和 `party[0]` 指向同一个玩家。两个容器共用基类 `ObjContainer`，其中 `spec` 保存键和元素类型，`owner` 保存用于解析类名的模块索引。`ObjArray` 用可扩容的向量存放元素，`ObjMap` 用有序映射保存键值对。

1. `findPlayer(99)` 抛出错误。VM 弹出这个函数的帧，恢复 `main` 为 `try` 保存的栈深，把错误消息交给 `catch`。
2. `setInterval(party[0].recover, 5, 1)` 保存方法地址和两个参数。第一个参数是玩家实例，第二个参数是整数 1。
3. 第一次回调把生命值从 8 改到 9，第二次回调改到 10，并用 `clearInterval` 取消自身。字典和数组始终能读到更新后的值。

## 循环引用与垃圾回收

[回收示例](../examples/gc.dr) 里，`join` 返回后，玩家仍然能从全局字典 `online` 找到。第一次调用 `gc()` 时，VM 从字典追踪到玩家、房间和队伍数组，再次遇到玩家时发现它已经标记，停止沿这条路径继续追踪。

```text
online[42] ──▶ Player ──▶ Room ──▶ party[]
                 ▲                     │
                 └─────────────────────┘
```

执行 `online.remove(42)` 后，字典仍然存在，但它不再指向玩家。此时 `gc()` 返回 3。再执行一次返回 0。

[VM::collectGarbage()](../src/vm/vm.cpp#L1403) 负责枚举所有模块的已初始化全局槽、调用帧的局部槽、栈顶以下的操作数以及有效定时器的实参。[VMHeap::collect()](../src/vm/vm.cpp#L266) 用工作列表追踪引用并清除不可达对象。存活对象的地址保持不变。自动回收和手动回收共用这一实现，回收期间暂停 dr 执行。

## 其他对象如何接入 VM

| 从示例观察 | 对照实现 |
| --- | --- |
| 两个模块都能看到 `counter` 的变化 | [linkModules()](../src/vm/vm.cpp#L813) 用目标的 `ExportBinding` 解析 `ImportBinding`。[每次读取](../src/vm/vm.cpp#L1672) 都按目标模块和槽位索引访问同一个 `GlobalSlot`。 |
| 数组里可以存放不同种类的运行时值 | [Value](../src/vm/vm.cpp#L79) 通过标签区分整数、浮点数、对象指针、函数地址、模块索引和类地址。[VMHeap](../src/vm/vm.cpp#L173) 为字符串和数组分配空间，数组元素也是 `Value`。dr 的数组字面量仍要求元素同型。 |
| 调用 `native_add` | 模块持有 [NativeFunction](../src/vm/vm.cpp#L375)，保存动态库、符号和 libffi 调用信息。[executeNative()](../src/vm/vm.cpp#L2345) 负责参数转换和原生调用。 |
| 定时器回调在同步输出之后执行 | [onTimer()](../src/vm/vm.cpp#L2472) 将定时器 ID 放进 `tasks_`。[runEventLoop()](../src/vm/vm.cpp#L3283) 根据 ID 查找仍有效的定时器，取出函数地址和实参，按普通调用规则选择解释执行或机器码。REPL 输入则通过独立的 `replRequests_` 队列处理。 |
