# dr 编程语言

[English](README.md) · **简体中文**　|　[快速开始](#快速开始) · [语言指南](docs/LANGUAGE.md) · [示例](#示例) · [运行时类图](docs/VM_CLASSES.md) · [参与开发](#参与开发)

![dr 工具链从 .dr 源文件开始，编译器生成 .s 文本指令，汇编器打包为 .b 字节码，最后由 SimpleVM 执行](docs/toolchain.svg)

**dr** 是一门静态类型的编程语言，适合编写事件驱动的程序。开发游戏时，可以用 dr 描述游戏规则，用对象保存玩家和房间的状态，再通过原生库接入网络和存储服务。

本仓库包含 **dr 编译器、字节码汇编器和用 C++17 编写的 SimpleVM**。你可以直接阅读编译器生成的指令，用解释器运行程序，也可以观察 JIT 如何把频繁调用的数值计算方法编译成 x86-64 机器码。

## 快速开始

以下步骤适用于 **Linux x86-64**，需要 GNU Make 4.3 或更高版本。在 Debian 或 Ubuntu 上，先安装构建工具和依赖库。

```bash
sudo apt install git build-essential flex bison libasmjit-dev libffi-dev libuv1-dev
git clone https://github.com/xiaofengliao/simple_virtual_machine.git
cd simple_virtual_machine
make -j4
make run
```

`make run` 会把 [program.dr](examples/program.dr) 和它导入的模块编译成一个字节码包。示例调用了原生库，还注册了两个定时器。从[标准输出](tests/expected_output.txt)的最后几行可以看出，两个回调都在同步代码执行完毕后才开始运行。

```text
== event loop ==
sync start
sync end
fast timer
slow timer
```

JIT 编译日志会写入标准错误流。请在仓库根目录执行命令，以便示例加载 `./build/libnative_test.so`。

## 第一个 dr 程序

把下面的代码保存为仓库根目录下的 `countdown.dr`。倒计时每走一步，都会在同一个对象上安排下一次回调，直到计数归零。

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

程序立即打印 `3`，接下来每隔一秒打印一次，依次输出 `2` 和 `1`。后两次回调执行时，`main` 已经返回。等待执行的定时器持有 `Countdown` 实例的引用，所以垃圾回收器会保留它。最后一次回调结束后，事件循环没有待处理的工作，进程随即退出。

## 示例

把上面编译命令中的 `countdown.dr` 换成下表中的入口文件路径，汇编和执行命令保持不变。

| 入口文件 | 可以观察到的行为 |
| --- | --- |
| [examples/modules/main.dr](examples/modules/main.dr) | 将类传给工厂函数。两种导入方式读到同一个模块的最新计数。 |
| [examples/game_loop.dr](examples/game_loop.dr) | 用字典查找玩家，捕获玩家离线异常，生命值回满后自动取消定时器。 |
| [examples/gc.dr](examples/gc.dr) | 删除一条在线记录后，玩家、房间和队伍数组形成的循环引用可以被整体回收。 |
| [examples/jit.dr](examples/jit.dr) | 两名玩家共用同一段编译后的方法，调用方用 dr 捕获机器码执行期间的除零错误。 |
| [examples/tour/main.dr](examples/tour/main.dr) | 跟着[六轮计分示例](examples/tour/README.md)，从源码追踪到调用栈和堆中的对象。 |

## SimpleVM 的运行机制

- **模块与类型**　同一模块的多次导入共享初始化后的状态。`module` 可以读取模块的导出值，`type` 可以保存一个类，每次调用 `new` 都会创建独立实例。详见[模块与链接](docs/MODULES.md)。
- **内存管理**　标记清除式垃圾回收器会回收不可达的字符串、实例、数组和字典，包括循环引用。回收期间 VM 线程会暂停。详见[堆与垃圾回收](docs/ARCHITECTURE.md#heap)。
- **执行方式**　程序从解释执行开始。自第 5 次调用起，符合条件的数值计算叶函数可以编译为机器码。入口检查未通过时，VM 会回退到解释执行。详见[数值 JIT](docs/ARCHITECTURE.md#numeric-jit)。
- **原生扩展**　dr 通过 libffi 调用遵循 C ABI 的函数。可以对照阅读 [dr 声明](examples/native_api.dr)和 [C++ 实现](examples/native_test.cpp)。

**用于游戏服务器时的注意事项**　运行时仍处于实验阶段。所有回调都在同一个 VM 线程上执行，阻塞式原生调用或死循环会拖住整个事件循环。建议使用非阻塞 I/O，并在周期性回调内处理异常。未捕获的异常会取消对应的定时器。如果没有其他任务，进程就会退出。

### 检查运行中的程序

执行 `make repl`，再打开一个终端，运行 `telnet 127.0.0.1 9000`。控制台会在示例的入口模块中执行 dr 代码。输入 `counter` 可以读取导入的全局变量，`:heap` 查看堆统计，`:jit` 查看编译情况，`:shutdown` 关闭虚拟机。

[调试控制台](docs/REMOTE_REPL.md)可以执行代码，且没有身份验证和传输加密。请仅允许本机通过回环地址访问。

## 参与开发

建议先读[运行时类图与源码导读](docs/VM_CLASSES.md)或[架构概览](docs/ARCHITECTURE.md)。要了解一条语句如何执行，可以依次查看[语法规则](src/compiler/parser.y)、[代码生成器](src/compiler/codegen.cpp)、[字节码定义](src/bytecode.h)、[汇编器](src/assembler/assembler.cpp)和[虚拟机](src/vm/vm.cpp)。

报告问题时，请附上最小可复现的 `.dr` 文件、运行命令、预期结果和实际输出。修改语言或运行时行为时，请补充回归用例并运行相关[测试](tests/README.md)。

```bash
make all build/program.b
make class-tests game-tests gc-tests jit-tests runtime-tests
./build/vm build/program.b | diff -u tests/expected_output.txt -
```

要比较解释执行和 JIT 的表现，可以运行[数值计算基准测试](tests/README.md#jit)。
