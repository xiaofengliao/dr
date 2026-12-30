# 跟着一场比赛读懂 dr 和 SimpleVM

[比赛流程 main.dr](main.dr) · [玩家与规则 rules.dr](rules.dr) · [逐步回放 replay.html](replay.html) · [C++ 类图](../../docs/VM_CLASSES.md)

Alice 打了六轮，得到 **44** 分。Bob 连续两次加分，得到 **20** 分。`main` 返回后，记分板还能播报冠军。等到最后的结算回调，两位玩家都被回收，最终却仍能打印 `{Alice: 44, Bob: 20}`。顺着这条线，可以看清 dr 的变量、C++ 对象和对象寿命之间的关系。

从仓库根目录运行，依赖见[快速开始](../../README.zh-CN.md#快速开始)。

```bash
make tour          # 编译、汇编、执行，另向 stderr 打印 JIT 和 GC 日志
make tour-tests    # 对照正常运行、关闭 JIT、频繁 GC 三种模式
```

`build/tour/main.s` 是可以直接阅读的文本指令，`build/tour/main.b` 是实际执行的 SVM9 包。只想看程序输出时，运行 `./build/vm build/tour/main.b`。在本地浏览器打开 `examples/tour/replay.html`，可按左右键逐步查看这次运行。这里的 **S174** 等编号是回放位置，按指令执行前的状态记录，前进一步就能看到写入结果。

<details>
<summary>展开完整标准输出（17 行）</summary>

```text
player offline
[1, 2, 4, 4, 5, 6]
native hello, Alice
big win
7
7.33333333333333
[12, 1.5]
[tie, big win]
[1, 2]
pop from empty array
main done
rounds
6
winner: Alice
44
6
{Alice: 44, Bob: 20}
```

第一个单独的 `6` 是轮数，第二个是 `finish` 中 `gc()` 本次回收的对象数。`7` 和 `7.33333333333333` 分别来自整数除法和浮点除法。

</details>

## 源码速查

| 想看什么 | 位置 |
| --- | --- |
| 模块值、类值、两种导入、导出类、用函数返回的类构造实例 | [入口与工厂](main.dr#L1-L13)、[两种 new](main.dr#L54-L63)、[规则模块](rules.dr#L1-L23) |
| 引用、构造器、this、链式调用、默认字段、对象数组 | [玩家](rules.dr#L5-L23)、[记分板](main.dr#L21-L37)、[出场顺序](main.dr#L65-L73) |
| 数组别名、while、if/else、算术、类型提升、字符串拼接、FFI | [计分与统计](main.dr#L75-L111)、[导出的函数](rules.dr#L25-L35) |
| 两种键类型的字典、动态增删、独立键快照、throw、两种 catch | [报名](main.dr#L62-L73)、[清场](main.dr#L113-L124) |
| 导入函数、本地函数和绑定方法作回调，传参、取消、GC | [注册](main.dr#L126-L132)、[播报](rules.dr#L37-L41)、[周期回调](main.dr#L39-L51)、[结算](main.dr#L15-L19) |

## 1．加载完成，玩家在哪里？

**S0**　[VM::load](../../src/vm/vm.cpp#L504) 已经完成读取、链接、原生符号解析和函数分析。堆里有 **0** 个 dr 对象。此时已有两份玩家相关信息，一份是 `Player` 的字段布局，另一份是构造函数与方法的字节码。真正的玩家要等 `new` 执行。

| C++ 记录 | 本次运行的值 |
| --- | --- |
| [VM](../../src/vm/vm.cpp#L3317) | `entryModule_=0`，一个 `VMHeap`、一个 `JitEngine`、一个 libuv 循环。帧栈、任务队列、活动定时器表起初都为空。 |
| [Module](../../src/vm/vm.cpp#L411) 0 | `main.dr`，`initFunction=6`，`mainFunction=5`。1 个类、2 个全局槽、8 项导入、2 个原生函数、7 个 dr 函数。 |
| Module 1 | `rules.dr`，`initFunction=6`，`mainFunction=-1`。1 个类、2 个全局槽、7 项导出、1 个原生函数、7 个 dr 函数。 |
| [ClassLayout](../../src/bytecode.h#L90) | `C0:0 Board` 的 5 个字段和 `C1:0 Player` 的 3 个字段，合计 8 个 `FieldInfo`。每个实例按布局顺序保存值。 |
| [Function](../../src/vm/vm.cpp#L362) | 共 14 个，含两个模块初始化函数，保存 362 条 `Instruction`。其中 3 个有 `JitPlan`，初始机器码入口都为空。 |

**S1 → S7 → S13**　[初始化](../../src/vm/vm.cpp#L935)从入口模块递归进入依赖，先执行 `rules.dr` 的初始化，再执行 `main.dr` 的初始化，最后进入 `main`。两个模块都经历 `NEW → EVALUATING → EVALUATED`。每个 [GlobalSlot](../../src/vm/vm.cpp#L387) 在加载时均为 `initialized=false`，初始化后才能读取。

| 模块 / 槽 | dr 声明 | 刚进入 main | 事件循环结束 |
| --- | --- | --- | --- |
| 0 / 0 | `map<string, int> scores` | #1，空字典 | #1，`{Alice: 44, Bob: 20}` |
| 0 / 1 | `int finalScore` | 0 | 44 |
| 1 / 0 | `int rounds` | 0 | 6 |
| 1 / 1 | `int multiplier` | 2 | 2 |

### 两行 import 为什么只加载一份规则？

[这两行](main.dr#L1-L2)解析到同一路径。[链接器](../../src/vm/vm.cpp#L813)把 8 个 `ImportBinding` 的 `targetModule` 都设为 1，`linked=true`。第 0 项引用整个模块，其余 7 项分别匹配一个 `ExportBinding`。

| 导入表下标 | 名字 | 模块 1 中的目标 |
| --- | --- | --- |
| 0 | `rules` | 模块本身，按名字读取导出表 |
| 1 | `Player` | 类 0 |
| 2、3 | `rounds`、`multiplier` | 全局槽 0、1 |
| 4、5 | `nextRound`、`gain` | 函数 3、4 |
| 6 | `scale` | 原生函数 0 |
| 7 | `announce` | 函数 5 |

例如 `CALL_IMPORT 5` 的 5 是**导入表下标**。查表后实际调用 `1:4 gain`。同理，[两次除法](main.dr#L104-L107)分别用 `LOAD_IMPORT_GLOBAL 2` 和 `GET_MEMBER "rounds"`，最终都读到模块 1 的全局槽 0。

## 2．一次 new，三层调用栈

读 [main.dr 55–63 行](main.dr#L55-L63) 和 [Player 构造函数](rules.dr#L5-L13)。下文的 **#n** 按分配顺序标识堆对象，**帧 n** 按压栈顺序标识一次解释执行。`C1:0` 是类地址，`1:0` 在函数表里则指构造函数，两张表分别编号。

| 时刻 | 源码或指令 | C++ 中发生的事 |
| --- | --- | --- |
| S13 → S14 | `new Board()` | [newObject](../../src/vm/vm.cpp#L2168) 分配 #2，字段依次为 `[null, #3, null, 0, 0]`。#3 是自动创建的空字典。默认构造不用额外压帧。 |
| S25 → S26 | `new this.factory(name)` | `factory` 保存类地址 `C1:0`。字符串 #4 是 `"Alice"`。`CONSTRUCT 1` 分配 #5，字段初值为 `[#6, 0, null]`，#6 是默认空串。 |
| S33 → S37 | `object first` → `Player alice` | 构造函数已将名字改为 #4。`Board.create` 返回 #5。[CHECK_TYPE](../../src/vm/vm.cpp#L1998) 核对实例属于模块 1、类 0。两个局部槽都指向 #5。 |
| S44 → S47 | `new (playerClass(rules))("Bob")` | `lib` 的值是模块 1，`lib.Player` 返回同一个类地址 `C1:0`。这次得到独立实例 #8，传入名字 #7，默认空串是 #9。 |

S26 是这次运行的**最大调用深度 3**。此时还没执行构造函数的第一条指令。

```text
栈顶  帧 5   1:0  Player.<init>  pc=0   locals=[#5, #4]    this, name
      帧 4   0:2  Board.create   pc=4   locals=[#2, #4]    this, name
栈底  帧 3   0:5  main           pc=9   locals[0]=#2       board
```

[Frame](../../src/vm/vm.cpp#L429) 存放本次调用的局部槽和操作数栈。`FrameData` 保存指向这两块存储的指针及栈深 `sp`。上面三帧的 `sp` 都是 0，参数已移入被调用者的局部槽。调用者的 `pc` 指向恢复执行的位置。

[Value](../../src/vm/vm.cpp#L79) 是带标签的槽值。这次 x86-64 构建中 `sizeof(Value)=16`、`sizeof(FrameData)=24` 字节。

| dr 表达式 | ValueTag | 有效载荷 |
| --- | --- | --- |
| `rounds`、`total` | `INT`、`DOUBLE` | `integer=6`、`number=44.0` |
| `rules` 或 `lib` | `MODULE` | `module=1` |
| `Player` 或 `board.factory` | `CLASS` | `cls={1,0}` |
| `first`、`alice`、`lineup[0]` | `OBJECT` | 同一个 `Obj*`，指向 #5 |
| `alice.name` | `OBJECT` | 指向 #4，实际类型是 `ObjString` |
| 注册定时器时的 `announce` | `FUNCTION` | `function={1,5}` |

## 3．异常跳过了哪一步？

[第一次异常](main.dr#L66-L73)发生在 `lineup.push(board.find(99))` 的参数求值期间。此时 `lineup` 已经是 `[#5, #8]`。

1. **S109**　`TRY_BEGIN 61` 在 main 帧保存 `ExceptionHandler{target=61, depth=0}`。
2. **S121**　main 暂停在 pc 57，操作数栈里有准备调用 `push` 的 #10。帧 10 的 `Board.find` 收到 `[#2, 99]`，在 pc 11 对 #11 执行 `THROW`。
3. **S122**　[executeFrames](../../src/vm/vm.cpp#L1384) 弹掉查找帧，把 main 的栈深恢复为 0，跳到 pc 61，压入新消息串 #12。`STORE 5` 保存它，`e.message` 直接读取它。`push` 被跳过，数组长度仍为 2。

[第二次异常](main.dr#L118-L124)来自 VM 本身。`remove(0)` 取走 Alice，`pop()` 取走 Bob，再次 `pop()` 时数组已空。**S545 → S546** 从 pc 223 转到 227，`catch (string message)` 收到 #22。两种捕获最终都用字符串槽，本例没有分配额外的 `Error` 实例。

## 4．一行得分，解释器和 JIT 各做了什么？

[准备原始分数](main.dr#L75-L79)时，`raw` 和 `alias` 指向同一数组 #13。`add(3, 1)` 返回 4，`SET_INDEX` 把下标 2 从 3 改为 4。下面是[每轮结束](main.dr#L81-L88)时的值。

| `i` 进入循环时 | `raw[i]` | `gain` 返回 | #5.points 与 scores["Alice"] | 轮末 rounds | gain / score / nextRound |
| ---: | ---: | ---: | ---: | ---: | --- |
| 0 | 1 | 2 | 2 | 1 | 解释 |
| 1 | 2 | 4 | 6 | 2 | 解释 |
| 2 | 4 | 8 | 14 | 3 | 解释 |
| 3 | 4 | 8 | 22 | 4 | 解释 |
| 4 | 5 | 10 | 32 | 5 | 首次编译并执行 |
| 5 | 6 | 12 | 44 | 6 | 复用机器码 |

### 第一轮，观察字段写入

```dr
lineup[0].earn(gain(raw[i], multiplier));
```

栈从左到右是栈底到栈顶。`pc` 从 0 开始，对应 `build/tour/main.s` 中当前函数的指令序号。

| 时刻 | 下一条指令 | 当前帧的操作数栈 | 执行效果 |
| --- | --- | --- | --- |
| S163 | main · 102 · `CALL_IMPORT 5` | `[#5, 1, 2]` | 取走 1、2 交给帧 11 的 `gain`，#5 留在调用者栈中 |
| S168 | main · 103 · `INVOKE 1 "earn"` | `[#5, 2]` | [查找方法](../../src/vm/vm.cpp#L2116)，帧 12 的局部槽为 `[this=#5, delta=2]` |
| S174 | earn · 5 · `SET_FIELD 1` | `[#5, 2]` | #5 的 `fields[1]` 从 0 变为 2，`sp` 从 2 变为 0 |
| S176 | earn · 7 · `RETURN` | `[#5]` | 返回同一玩家。Bob 后面也靠这一点链式调用 `earn(12).earn(8)` |
| S186 | main · 110 · `SET_INDEX` | `[#1, #4, 2]` | 将姓名复制为 C++ 字符串键，在 #1 中写入整数 2 |

### 第五轮，观察机器码入口

**S343–S346**　[调用分派](../../src/vm/vm.cpp#L1808)把 `gain.callCount` 增到 5。[JIT](../../src/vm/jit.h#L296) 生成机器码。[executeJitFunction](../../src/vm/vm.cpp#L1875) 用参数向量做 `locals=[5,2]`，用 VM 的数值栈做 `stack`。机器码返回 `OK`、`sp=1`、`stack[0]=10`。结果送回 main 后，操作数栈是 `[#5,10]`。全程只有 main 一个解释器帧。

**S361 和 S441**　同一段 `Player.score` 机器码先后收到 #5、#8，分别读到 32、20。它的一个 `JitBinding` 描述 `this.points`，每次进入都重新取得当前实例的字段地址。`nextRound` 的一个绑定指向全局 `rounds`，`gain` 无需绑定。三者的 `guardMisses` 都为 0。`earn` 返回对象，8 次都走解释器。

### 这场比赛里的三次原生调用

[NativeFunction](../../src/vm/vm.cpp#L376) 保存库名、符号、参数类型、返回类型和 `ffi_cif`。这里三个符号都来自 [libnative_test.so 的源码](../native_test.cpp)，`loaded=true`。[executeNative](../../src/vm/vm.cpp#L2345) 同步调用 libffi，不增加 dr 帧。

| 模块 / 原生函数下标 | 实际调用 | 返回值及去向 |
| --- | --- | --- |
| 0 / 0 | `native_add(3, 1)` | `int 4` → #13 的下标 2 |
| 0 / 1 | `native_greet("Alice")` | C 字符串复制为 #14，随后打印 |
| 1 / 0 | `native_scale(44.0 - 20, 0.5)` | `double 12.0` → #20 的下标 0 |

## 5．main 返回时还剩哪些引用？

**S569**　帧 3 的 `pc=250`，下一条是 `RETURN`，`sp=1`，栈顶是整数 0。16 个局部槽如下。捕获变量已经离开源码作用域，但在这个帧的存储里还能看到槽值。

| 槽位 | 按顺序排列的名字 | 对应值 |
| --- | --- | --- |
| 0–3 | board、first、alice、bob | #2、#5、#5、#8 |
| 4–7 | lineup、e、raw、alias | #10、#12、#13、#13 |
| 8–11 | i、leader、labels、total | 6、#5、#17、44.0 |
| 12–15 | rates、ids、message、delayed | #20、#21、#22、1 |

**S570**　main 的帧已经弹出。此时有 23 个堆对象，只有 7 个仍可达。最容易漏看的一条引用是 `TimerRequest.arguments[0]`，它让局部变量 `board` 指过的对象继续存活。

```text
模块 0 的 scores ──▶ #1 {"Alice": 44, "Bob": 20}

定时器 3 的参数 0 ──▶ #2 Board ──online──▶ #3 {}
                       │
                       └─winner──▶ #5 Alice ──name──▶ #4 "Alice"
                                   │   ▲
                             rival │   │ rival
                                   ▼   │
                                  #8 Bob ─────name──▶ #7 "Bob"
```

[定时器注册](../../src/vm/vm.cpp#L2396)会把方法接收者放到参数 0。libuv 只把到期的 **ID** 放进 `tasks_`，[事件循环](../../src/vm/vm.cpp#L3283)再按 ID 取出 [TimerRequest](../../src/vm/vm.cpp#L715)。本次共创建 4 个请求，最多同时有 2 个活跃。

| ID | 函数地址 | 注册参数 | 实际结果 |
| --- | --- | --- | --- |
| 1 | `1:5 announce` | 1000 ms，`[]` | `clearTimeout(1)` 在 main 内取消，未调用 |
| 2 | `1:5 announce` | 0 ms，`[]` | 帧 31 打印 rounds 和 6 |
| 3 | `0:4 Board.publish` | 每 5 ms，`[#2, 2]` | 帧 32、33 共用 #2，`ticks` 由 0 到 1 再到 2，第二次取消自身 |
| 4 | `0:1 finish` | 0 ms，`[]` | 在第二次 publish 里注册，帧 34 回收对象并打印字典 |

### 为什么要把最后一次 gc 放到 finish 里？

- **S597 → S598**　第一次 `publish` 内执行 `gc()`。全局槽保留 #1，定时器和当前帧的 `this` 都指向 #2。沿图可达 7 个对象。26 个对象回收 19 个，返回值被 `POP` 丢弃。
- **S603**　第一次回调返回，帧栈为空。此时只有定时器 3 还指向 #2。
- **S624 → S625**　第二次回调取消定时器 3，返回 1。`this.timer` 字段仍是整数 3，已经不能用它找到活动请求。此刻帧 33 的 `this` 仍保留 #2，在这里回收还太早。
- **S633 → S636**　帧 33 已弹出，`finish` 没有捕获记分板。[GC](../../src/vm/vm.cpp#L1403) 回收 **#2、#3、#4、#5、#7、#8**。两个玩家互相指向，但从任何根都找不到它们。第二次 `gc()` 返回 6。
- **S642**　帧、活动定时器和就绪队列都为空。全局记录只剩一个托管对象 #1。[字典键](../../src/vm/vm.cpp#L2218)按值保存为 `std::string`，分数是整数。即使 #4、#7 已经释放，仍能打印两个人的名字和成绩。

**可以亲自验证**　在 [main.dr 第 47 行](main.dr#L47)之后临时加一行 `print(gc());` 再执行 `make tour`。这一次额外回收 0 个，下一次 `finish` 仍回收 6 个。试完删掉这一行再跑回归测试。

## 查表 A · 26 个堆对象

[VMHeap](../../src/vm/vm.cpp#L173) 分四条链表保存对象。#1–#23 在 main 返回时已经分配，#24–#26 在回调中产生。下表以 S597 为准。**①** 表示首次 GC 释放，**②** 表示第二次 GC 释放。

| 编号 | C++ 类型 | 值或变化 | 寿命 |
| --- | --- | --- | --- |
| #1 | ObjMap | `scores`，`{"Alice":44, "Bob":20}` | 保留 |
| #2 | ObjInstance · Board | `factory=C1:0, online=#3, winner=#5, timer=3, ticks=1`，下次 ticks 变 2 | ② |
| #3 | ObjMap | `online`，曾为 `{1:#5, 2:#8}`，先移除 2 再清空 | ② |
| #4、#7 | ObjString | `"Alice"`、`"Bob"` | ② |
| #5 | ObjInstance · Player | `name=#4, points=44, rival=#8` | ② |
| #6、#9 | ObjString | 两个独立的默认空串，构造时被替换 | ① |
| #8 | ObjInstance · Player | `name=#7, points=20, rival=#5` | ② |
| #10 | ObjArray | `lineup`，`[] → [#5,#8] → [#8] → []` | ① |
| #11、#12 | ObjString | 两份 `"player offline"`，分别来自 throw 和异常处理 | ① |
| #13 | ObjArray | `raw` 和 `alias` 共用 `[1,2,4,4,5,6]` | ① |
| #14 | ObjString | `"native hello, Alice"` | ① |
| #15、#16 | ObjString | `"tie"`、`"win"` | ① |
| #17 | ObjArray | `labels`，`[#15,#16] → [#15,#19]` | ① |
| #18、#19 | ObjString | `"big "` 和拼接结果 `"big win"` | ① |
| #20 | ObjArray | `rates`，`[0.5,1.5] → [12.0,1.5]` | ① |
| #21 | ObjArray | `ids`，`keys()` 按升序复制的 `[1,2]`，清空 #3 后仍保留 | ① |
| #22 | ObjString | `"pop from empty array"` | ① |
| #23、#24 | ObjString | `"main done"`、`"rounds"` | ① |
| #25、#26 | ObjString | `"winner: "` 和拼接结果 `"winner: Alice"` | ① |

共 **16 个字符串、5 个数组、3 个实例、2 个字典**。数组和字典都继承 `ObjContainer`。这里的容器 `owner=0`，例如 #3 的 `spec` 是 `map<int, Player>`，要从模块 0 的导入表找到模块 1 的 Player。`owner` 参与类型解析，不表示对象由谁保活。

本次 `estimatedBytes()` 在 S569 为 1,869，S597 为 2,016，两次回收后分别为 712 和 224 字节。它按对象和容器存储估算，不包含完整的分配器开销、代码、调用帧和 libuv 资源，不能当作进程内存。

## 查表 B · 14 个函数

`locals` 包含参数。`maxStack` 是单帧操作数栈的最大深度。`callCount`、压帧、机器码执行次数是三个不同的计数。

| 地址 | Function | 指令数 | locals | maxStack | callCount | 压帧 | 机器码 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0:0 | playerClass | 4 | 1 | 1 | 1 | 1 | 0 |
| 0:1 | finish | 6 | 0 | 1 | 1 | 1 | 0 |
| 0:2 | Board.create | 5 | 2 | 2 | 1 | 1 | 0 |
| 0:3 | Board.find | 12 | 2 | 2 | 3 | 3 | 0 |
| 0:4 | Board.publish | 35 | 2 | 3 | 2 | 2 | 0 |
| 0:5 | main | 253 | 16 | 6 | 0 | 1 | 0 |
| 0:6 | main.dr 初始化 | 6 | 0 | 1 | 0 | 1 | 0 |
| 1:0 | `Player.<init>` | 8 | 2 | 2 | 2 | 2 | 0 |
| 1:1 | Player.earn | 8 | 2 | 3 | 8 | 8 | 0 |
| 1:2 | Player.score | 3 | 1 | 1 | 12 | 4 | 8 |
| 1:3 | nextRound | 6 | 0 | 2 | 6 | 4 | 2 |
| 1:4 | gain | 4 | 2 | 2 | 6 | 4 | 2 |
| 1:5 | announce | 6 | 0 | 1 | 1 | 1 | 0 |
| 1:6 | rules.dr 初始化 | 6 | 0 | 1 | 0 | 1 | 0 |
| 合计 | | 362 | | | 43 | 34 | 12 |

两次初始化和 main 直接 [pushFrame](../../src/vm/vm.cpp#L1269)，都不计入 `callCount`。[定时器回调](../../src/vm/vm.cpp#L2482)经过 `invokeFunction`，会计数。12 次机器码调用跳过解释器压帧。所以 **43 + 3 − 12 = 34**。

### 数据范围与复核

- 两份源码在 Bison 归约跟踪中覆盖 [parser.y](../../src/compiler/parser.y) 的 **79/79 条用户产生式**，不含自动接受规则。语法覆盖不代表分支都执行过。例如 Bob 获胜的 `else` 被解析了，这场比赛没有执行它。
- 以当前 x86-64 工具链、默认 JIT、正常 GC、未开启 REPL 的一次运行为准。临时追踪构建记录了 608 次解释器指令执行（47 种操作码）、24 个 JIT 进出点、11 个加载及事件边界，共 643 个快照。追踪版与原版标准输出相同。回放中的源码行按字节码人工对照，帧和堆编号用于讲解，不是内存地址。
- [回归测试](../../tests/tour.sh)校验 [标准输出](../../tests/tour_expected.txt)、SVM9、三个热点函数及两次回收。修改示例后，回放仍代表原始运行。要检查当前构建，可运行 `./build/vm build/tour/main.b --repl 9000`，在[本机控制台](../../docs/REMOTE_REPL.md)输入 `:modules`、`:functions`、`:jit`、`:heap` 和 `:tasks`。回调之间查看 `:frames` 可能是空的，加入调试变量也会改变堆统计。
