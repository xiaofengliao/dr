# dr 语法示例 · 六轮计分

[main.dr](main.dr) 管理选手、计分板与流程。[rules.dr](rules.dr) 导出计分规则、轮数、原生函数和回调。使用两个文件是为了演示真实的模块链接。

从仓库根目录运行，确保示例能加载 `./build/libnative_test.so`。

```bash
make
mkdir -p build/tour
./build/compiler examples/tour/main.dr build/tour/main.s
./build/assembler build/tour/main.s build/tour/main.b
SVM_JIT_TRACE=1 ./build/vm build/tour/main.b
```

## 运行结果

```text
[1, 2, 4, 4, 5, 6]
native hello, Alice
big win
7
7.33333333333333
[12, 1.5]
[tie, big win]
main done
rounds
6
winner: Alice
44
```

`alias` 和 `raw` 引用同一个数组。修改下标 2 后，六轮分数依次为 2、4、8、8、10、12，Alice 累计得到 44 分。Bob 链式调用两次得到 20 分。整数除法 `44 / 6` 得到 7，把 44 提升到 double 后再除得到 7.33333333333333。原生函数 `scale` 计算分差的一半，结果为 12。

| 语法 | 阅读位置 |
| --- | --- |
| 模块、带初值及默认初始化的全局变量、导出函数、导出原生函数 | [rules.dr](rules.dr) |
| 导入、原生函数声明、字符串和整数参数 | [main.dr 第 1–4 行](main.dr#L1-L4) |
| 类、字段、显式与默认构造、this、返回对象、对象字段 | [第 6–31 行](main.dr#L6-L31) |
| 函数、局部变量、new、三种数组、下标读写、别名 | [第 33–49 行](main.dr#L33-L49) |
| while、比较、方法调用、链式调用、if、if/else | [第 51–68 行](main.dr#L51-L68) |
| 数值运算、类型提升、括号、函数作为回调、表达式语句 | [第 70–83 行](main.dr#L70-L83) |

在提交 dd7d61b 的工具链上，临时开启 Bison 归约跟踪，两个模块合计触发了 [parser.y](../../src/compiler/parser.y) 中的全部 67 条用户产生式。该数字不包含 Bison 自动添加的接受规则。它描述语法覆盖，不代表每一种字面量拼写、语义组合或条件分支都执行过。比如本次 `else` 分支没有执行。

## VM 加载的对象

以下数据来自引入动态容器前的一次 x86-64 运行。当前版本对字符串、实例、数组和字典执行标记清除，堆统计口径已变化。用原版 VM 执行并记录输出，另用临时追踪版采集指令前、JIT 进出和事件循环快照。两次标准输出一致。用原版 VM 的 REPL 单独复核了模块、堆、全局槽和函数统计。对象编号按分配顺序标记，帧编号按压栈顺序标记，均为讲解用编号。统计的是逻辑对象，忽略 C++ 容器扩容和临时拷贝。

- 一个 `VM` 包含一个 `VMHeap`、一个 `JitEngine` 和一个 libuv 事件循环。入口模块号为 0。初始化时先执行依赖模块 1，再执行入口模块 0。
- 两个 `Module` 最终都是 `EVALUATED`。模块 0 有两个 `ClassLayout`，`Player` 的字段 0、1 分别是 name 和 points，`Board` 的字段 0 是 winner。类布局由所有实例共享。
- 四个 `GlobalSlot` 的最终值为模块 0 的 board = #1、finalScore = 44，以及模块 1 的 rounds = 6、multiplier = 2。六个 `ImportBinding` 对应六个 `ExportBinding`。导入 rounds 直接读取模块 1 的全局槽 0。
- 三个 `NativeFunction` 均加载成功。add(3, 1) → 4，greet("Alice") → "native hello, Alice"，scale(24.0, 0.5) → 12.0。调用走 libffi，没有额外的 dr 调用帧。

## 函数表与调用栈

地址写作模块号和函数号。最大栈深是函数的操作数栈容量，不是嵌套调用层数。

| 地址 | Function | 指令条数 | 局部槽 | 最大栈深 | 压帧次数 | callCount |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 0:0 | Player.\<init\> | 8 | 2 | 2 | 2 | 2 |
| 0:1 | Player.earn | 8 | 2 | 3 | 8 | 8 |
| 0:2 | Player.score | 3 | 1 | 1 | 4 | 4 |
| 0:3 | finish | 10 | 0 | 2 | 1 | 0 |
| 0:4 | main | 146 | 9 | 6 | 1 | 0 |
| 0:5 | 入口模块初始化 | 6 | 0 | 1 | 1 | 0 |
| 1:0 | nextRound | 6 | 0 | 2 | 6 | 6 |
| 1:1 | gain | 4 | 2 | 2 | 6 | 6 |
| 1:2 | announce | 6 | 0 | 1 | 1 | 0 |
| 1:3 | 规则模块初始化 | 6 | 0 | 1 | 1 | 0 |

共 10 个 Function、203 条存储的 Instruction。解释器动态执行 398 条指令，涉及 33 个操作码。循环会重复执行指令。JIT 生成的机器指令不计入 398。

历史快照中，整个过程压入 31 个 Frame，每个都有一个 FrameData，最多同时存在两个帧。初始化函数、main、两个定时器回调都直接调用 `pushFrame()`，绕过 `invokeFunction()` 的计数，因此表中有 5 个函数执行了但 callCount 为 0。

当前版本中，定时器回调也通过 `invokeFunction()` 计数。JIT 编译后的调用复用数值栈，省去解释器压帧。使用 `:jit` 可查看当前版本的机器码执行次数。

## 四个值得暂停的时刻

1. **首次得分，快照 95 → 96**。main 帧 3 暂停在 pc 56。帧 7 执行 Player.earn，locals = [#2, 2]，分别对应 this 和 delta。在 pc 5，操作数栈从底到顶为 [#2, 2]。执行 `SET_FIELD 1` 后 sp 从 2 降到 0，#2.points 从 0 变为 2。
2. **第 5 次 gain，快照 221 → 222**。帧 18 的 locals = [5, 2]。JIT 编译并调用机器码，直接把 10 写到 stack[0]，sp 从 0 变为 1。第 6 次复用机器码得到 12。两次都保留 FrameData，快照只记录机器码入口与出口。
3. **main 即将返回，快照 387**。帧 3 的 pc = 143，sp = 1，栈顶为返回值 int 0。九个局部槽依次是 alice = #2、bob = #5、leader = #2、raw = #8、rates = #9、labels = #12、alias = #8、i = 6、total = double 44。此时已用堆空间 618 字节，两个定时器等待处理。
4. **事件循环，快照 388–407**。main 弹帧后，两个 TimerRequest 先后触发。ID 1 的延迟为 0 ms，函数地址是 1:2。ID 2 的延迟为 5 ms，地址是 0:3。当前版本的 libuv 回调把定时器 ID 放进 tasks_，VM 根据 ID 查找函数地址和参数。历史快照中这两个回调分别对应帧 30 和 31。finish 通过全局 board 仍能访问 Alice。结束时帧、待执行任务和活跃定时器都为 0。

## 堆对象清单

以下是事件循环结束后、VM 析构前的全部 19 个对象。一个堆块容量为 1,048,576 字节，使用了 710 字节，含对象头、存储区及对齐开销。此数值仅统计 VMHeap，不含调用栈、模块表、JIT 机器码及 libuv 的内存。

| 编号 | 类型 | 内容 |
| --- | --- | --- |
| #1 | ObjInstance · Board | winner 从 null 变为 #2 |
| #2 | ObjInstance · Player | name = #4，points 从 0 增至 44 |
| #3、#6 | ObjString | 两个独立的空串，分别是两位选手的默认 name |
| #4、#7 | ObjString | "Alice"、"Bob" |
| #5 | ObjInstance · Player | name = #7，points 从 0 增至 20 |
| #8 | ObjArray | [1, 2, 4, 4, 5, 6] |
| #9 | ObjArray | [12.0, 1.5] |
| #10、#11 | ObjString | "tie"、"win" |
| #12 | ObjArray | [#10, #15]，初始为 [#10, #11] |
| #13 | ObjString | "native hello, Alice" |
| #14、#15 | ObjString | "big "、"big win" |
| #16、#17 | ObjString | "main done"、"rounds" |
| #18、#19 | ObjString | "winner: "、"winner: Alice" |

`Value` 是带标签的槽值，存在于字段、数组、全局槽、局部槽和操作数栈中。本次构建的 sizeof(Value) 为 16 字节，sizeof(FrameData) 为 24 字节。比如 int 44、double 44.0、指向 #2 的对象指针、回调地址 1:2 分别使用 INT、DOUBLE、OBJECT、FUNCTION 标签。复制对象引用不会复制实例。这份历史快照采集时还没有 GC。当前 VM 会在回收时释放不可达对象，可通过 `:heap` 和 `:gc` 观察变化。
