# SimpleVM 运行时类图

本项目的编程语言正式命名为 **dr**，两个字母均小写。SimpleVM 是运行 dr 程序的虚拟机，可读取 SVM6 以及支持类布局的 SVM7 字节码。

[放大查看 SVG](vm-classes.svg) · [打开 vm.cpp](../src/vm/vm.cpp) · [示例入口](../examples/program.src)

![SimpleVM 核心类图。VM 持有模块、调用帧、JIT 引擎和堆。每个调用帧引用一个函数，帧中的 FrameData 指向局部变量和操作数栈。](vm-classes.svg)

实心菱形在持有者一端，空心三角指向父类。实线箭头表示指针引用，虚线箭头表示使用或创建。图中的连线描述静态关系，执行顺序从 [main()](../src/vm/vm.cpp#L3019) 看起。

1. [VM::load()](../src/vm/vm.cpp#L655) 读取二进制包，建立模块索引，链接导入，准备原生函数，并分析每个函数的栈深和 JIT 资格。
2. [VM::run()](../src/vm/vm.cpp#L850) 先[递归初始化模块](../src/vm/vm.cpp#L1067)，再为入口函数压入调用帧，交给 [executeFrames()](../src/vm/vm.cpp#L1521) 解释执行。入口函数返回后进入事件循环。

## 跟一次函数调用

在 [program.src 的循环](../examples/program.src#L53) 里，`total` 从 1 开始，连续六次调用 [hot_mul(total, 2)](../examples/math.src#L9)。这里有 **一个 Function，六次独立的 Frame**。

| 对象 | 两次调用之间保留什么 |
| --- | --- |
| [Function](../src/vm/vm.cpp#L309) | 模块保存的指令、累计调用次数和编译后的机器码入口。 |
| [Frame](../src/vm/vm.cpp#L372) | 每次调用独立创建，包含指令位置、局部变量和操作数栈，返回时弹出。 |
| [FrameData](../src/vm/vm.cpp#L298) | 随帧创建。`locals` 和 `stack` 分别指向该帧的两块存储，`sp` 记录当前栈深。 |

[executeCallImport()](../src/vm/vm.cpp#L1906) 通过模块索引和函数索引找到目标，再由 [invokeFunction()](../src/vm/vm.cpp#L1870) 增加调用计数并选择执行方式。

- **第 1 至 4 次**，解释器执行乘法，依次返回 2、4、8、16。
- **第 5 次**，计数达到[阈值 5](../src/vm/vm.cpp#L2997)。这个函数符合 JIT 条件且参数都是整数，VM 调用 [JitEngine::compile()](../src/vm/vm.cpp#L475)。编译成功后，本次就用机器码算出 32。
- **第 6 次**，直接复用 `Function::jitCode`，得到 64。

两条路径都会调用 [pushFrame()](../src/vm/vm.cpp#L1406)。看 [executeJitFunction()](../src/vm/vm.cpp#L1924) 中的 `function.jitCode(&jitFrame.data)`，就能理解为什么要单独定义 `FrameData`。机器码只需知道两个指针和栈深的布局，就能从局部变量读取参数、把返回值写到栈上。

## 从 dr 类到堆对象

在 [Person 示例](../examples/classes.src) 中，编译器按声明顺序把 `name` 和 `age` 分配到 0、1 两个槽位。

1. `new Person()` 生成 `NEW_OBJECT 0`。这里的 0 是模块内的类索引。[executeNewObject()](../src/vm/vm.cpp#L2018) 按布局创建 [ObjInstance](../src/vm/vm.cpp#L132)，把两个字段分别初始化为空串和 0。
2. `Person alias = alice;` 复制包含对象指针的 `Value`，两个变量指向同一实例。
3. `alias.age = 19;` 用 `SET_FIELD 1` 写入第二个字段。`alice.age` 用 `GET_FIELD 1` 读到 19。两条指令都通过 [instanceField()](../src/vm/vm.cpp#L2004) 检查接收者和槽位边界。

## 从构造函数到实例方法

[方法示例](../examples/methods.src) 中，`new Person("Alice", 18)` 先分配对象，再调用 `Person.<init>`。构造函数的局部变量槽位 0、1、2 依次保存 `this`、`name`、`age`。构造结束时，`LOAD 0` 和 `RETURN` 把初始化后的实例交还给调用方。

调用 `alice.grow()` 时，编译器根据 `alice` 的声明类型找到 `Person.grow`。虚拟机执行 `CHECK_RECEIVER`，检查对象是否为空以及所属模块和类是否一致，再用普通的 `CALL` 创建栈帧。方法中的 `this.getAge()` 会创建另一个栈帧，两个帧的槽位 0 指向同一个对象。

## 其他对象如何接入 VM

| 从示例观察 | 对照实现 |
| --- | --- |
| 两个模块都能看到 `counter` 的变化 | [linkModules()](../src/vm/vm.cpp#L952) 用目标的 `ExportBinding` 解析 `ImportBinding`。[每次读取](../src/vm/vm.cpp#L1724) 都按目标模块和槽位索引访问同一个 `GlobalSlot`。 |
| 数组里可以存放不同种类的运行时值 | [Value](../src/vm/vm.cpp#L73) 通过标签区分整数、浮点数、对象指针和函数地址。[VMHeap](../src/vm/vm.cpp#L209) 为字符串和数组分配空间，数组元素也是 `Value`。dr 的数组字面量仍要求元素同型。 |
| 调用 `native_add` | 模块持有 [NativeFunction](../src/vm/vm.cpp#L323)，保存动态库、符号和 libffi 调用信息。[executeNative()](../src/vm/vm.cpp#L2110) 负责参数转换和原生调用。 |
| 定时器回调在同步输出之后执行 | [onTimer()](../src/vm/vm.cpp#L2207) 将 `TimerRequest` 里的 `FunctionAddress` 放进 `tasks_`。[runEventLoop()](../src/vm/vm.cpp#L2962) 取出地址，压帧并执行。REPL 输入则通过独立的 `replRequests_` 队列处理。 |
