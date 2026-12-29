#include <asmjit/asmjit.h>
#include <ffi.h>
#include <uv.h>

#include "codegen.h"
#include "frontend.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#if !defined(__x86_64__) && !defined(_M_X64)
#error "This teaching baseline JIT currently targets x86-64 only."
#endif

enum class NativeType : uint8_t {
    INT = 1,
    DOUBLE = 2,
    STRING = 3
};

enum class ModuleBindingKind : uint8_t {
    FUNCTION = 1,
    NATIVE = 2,
    GLOBAL = 3
};

enum class ModuleState : uint8_t {
    NEW,
    EVALUATING,
    EVALUATED
};

enum class ValueTag : uint8_t {
    INT = 1,
    DOUBLE = 2,
    OBJECT = 3,
    FUNCTION = 4
};

enum class ObjType : uint8_t {
    STRING = 1,
    ARRAY = 2,
    INSTANCE = 3
};

struct Obj;

struct FunctionAddress {
    uint32_t moduleIndex;
    uint32_t functionIndex;
};

struct Value {
    ValueTag tag = ValueTag::INT;

    union {
        int32_t integer;
        double number;
        Obj* object;
        FunctionAddress function;
    };

    Value() : integer(0) {}

    static Value fromInt(int32_t value)
    {
        Value result;
        result.tag = ValueTag::INT;
        result.integer = value;
        return result;
    }

    static Value fromDouble(double value)
    {
        Value result;
        result.tag = ValueTag::DOUBLE;
        result.number = value;
        return result;
    }

    static Value fromObject(Obj* value)
    {
        Value result;
        result.tag = ValueTag::OBJECT;
        result.object = value;
        return result;
    }

    static Value fromFunction(FunctionAddress value)
    {
        Value result;
        result.tag = ValueTag::FUNCTION;
        result.function = value;
        return result;
    }
};

struct Obj {
    ObjType type;
};

struct ObjString : Obj {
    uint32_t length = 0;
    char* chars = nullptr;
};

struct ObjArray : Obj {
    uint32_t length = 0;
    Value* elements = nullptr;
};

struct ObjInstance : Obj {
    // Store indices because the REPL can append classes and relocate the layout table.
    uint32_t moduleIndex;
    uint32_t classIndex;
    Value* fields = nullptr;
};

class VMHeap {
public:
    explicit VMHeap(size_t blockSize = 1024 * 1024) : blockSize_(blockSize) {}

    void reset()
    {
        blocks_.clear();
        stringCount_ = 0;
        arrayCount_ = 0;
        instanceCount_ = 0;
    }

    size_t blockCount() const { return blocks_.size(); }
    size_t stringCount() const { return stringCount_; }
    size_t instanceCount() const { return instanceCount_; }
    size_t arrayCount() const { return arrayCount_; }

    size_t bytesUsed() const
    {
        size_t result = 0;

        for (const Block& block : blocks_) {
            result += block.used;
        }

        return result;
    }

    size_t bytesCapacity() const
    {
        size_t result = 0;

        for (const Block& block : blocks_) {
            result += block.size;
        }

        return result;
    }

    void* allocateRaw(size_t size, size_t alignment)
    {
        if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
            throw std::runtime_error("heap alignment must be a power of two");
        }

        if (blocks_.empty() || !canAllocate(blocks_.back(), size, alignment)) {
            addBlock(std::max(blockSize_, size + alignment));
        }

        Block& block = blocks_.back();
        uintptr_t base = reinterpret_cast<uintptr_t>(block.memory.get()) + block.used;
        uintptr_t aligned = (base + alignment - 1) & ~(uintptr_t(alignment - 1));
        size_t padding = static_cast<size_t>(aligned - base);

        if (padding + size > block.size - block.used) {
            addBlock(std::max(blockSize_, size + alignment));
            return allocateRaw(size, alignment);
        }

        block.used += padding + size;
        return reinterpret_cast<void*>(aligned);
    }

    template <typename T>
    T* allocateObject()
    {
        void* memory = allocateRaw(sizeof(T), alignof(T));
        return new (memory) T();
    }

    ObjString* makeString(std::string_view text)
    {
        ObjString* string = allocateObject<ObjString>();
        string->type = ObjType::STRING;
        string->length = static_cast<uint32_t>(text.size());
        string->chars = static_cast<char*>(allocateRaw(text.size() + 1, alignof(char)));

        if (!text.empty()) {
            std::memcpy(string->chars, text.data(), text.size());
        }

        string->chars[text.size()] = '\0';
        ++stringCount_;
        return string;
    }

    ObjInstance* makeInstance(uint32_t moduleIndex, uint32_t classIndex, size_t fieldCount)
    {
        ObjInstance* instance = allocateObject<ObjInstance>();
        instance->type = ObjType::INSTANCE;
        instance->moduleIndex = moduleIndex;
        instance->classIndex = classIndex;
        if (fieldCount) {
            instance->fields = static_cast<Value*>(allocateRaw(sizeof(Value) * fieldCount, alignof(Value)));
            for (size_t i = 0; i < fieldCount; ++i) new (&instance->fields[i]) Value();
        }
        ++instanceCount_;
        return instance;
    }

    ObjArray* makeArray(const std::vector<Value>& values)
    {
        ObjArray* array = allocateObject<ObjArray>();
        array->type = ObjType::ARRAY;
        array->length = static_cast<uint32_t>(values.size());
        ++arrayCount_;

        if (values.empty()) {
            array->elements = nullptr;
            return array;
        }

        array->elements = static_cast<Value*>(allocateRaw(sizeof(Value) * values.size(), alignof(Value)));

        for (size_t i = 0; i < values.size(); ++i) {
            new (&array->elements[i]) Value(values[i]);
        }

        return array;
    }

private:
    struct Block {
        std::unique_ptr<std::byte[]> memory;
        size_t size = 0;
        size_t used = 0;
    };

    static bool canAllocate(const Block& block, size_t size, size_t alignment)
    {
        uintptr_t base = reinterpret_cast<uintptr_t>(block.memory.get()) + block.used;
        uintptr_t aligned = (base + alignment - 1) & ~(uintptr_t(alignment - 1));
        size_t padding = static_cast<size_t>(aligned - base);
        return padding + size <= block.size - block.used;
    }

    void addBlock(size_t size)
    {
        Block block;
        block.memory = std::make_unique<std::byte[]>(size);
        block.size = size;
        blocks_.push_back(std::move(block));
    }

private:
    size_t blockSize_;
    std::vector<Block> blocks_;
    size_t stringCount_ = 0;
    size_t arrayCount_ = 0;
    size_t instanceCount_ = 0;
};

struct Instruction {
    OpCode opcode;
    int32_t intOperand = 0;
    double doubleOperand = 0.0;
    std::string stringOperand;
};

struct FrameData {
    Value* locals = nullptr;
    Value* stack = nullptr;
    uint32_t sp = 0;
};

static_assert(std::is_standard_layout_v<Value>);
static_assert(std::is_standard_layout_v<FrameData>);

using JitCode = void (*)(FrameData* frame);

struct Function {
    std::string name;
    ValueType returnType = ValueType::INT;
    std::vector<ValueType> parameterTypes;
    uint32_t parameterCount = 0;
    uint32_t localCount = 0;
    uint32_t maxStack = 0;
    std::vector<Instruction> instructions;
    std::vector<int32_t> stackDepth;
    uint32_t callCount = 0;
    bool jitEligible = false;
    JitCode jitCode = nullptr;
};

struct NativeFunction {
    std::string name;
    std::string libraryName;
    std::string symbolName;
    NativeType returnType = NativeType::INT;
    std::vector<NativeType> parameterTypes;
    std::vector<ffi_type*> ffiParameterTypes;
    ffi_cif cif{};
    uv_lib_t library{};
    void* symbol = nullptr;
    bool loaded = false;
};

struct GlobalSlot {
    std::string name;
    ValueType type = ValueType::INT;
    Value value;
    bool initialized = false;
};

struct ImportBinding {
    std::string localName;
    std::string sourceModule;
    std::string importedName;
    ModuleBindingKind kind = ModuleBindingKind::FUNCTION;
    uint32_t targetModule = 0;
    uint32_t targetIndex = 0;
    bool linked = false;
};

struct ExportBinding {
    std::string name;
    ModuleBindingKind kind = ModuleBindingKind::FUNCTION;
    uint32_t index = 0;
};

struct Module {
    std::string id;
    uint32_t initFunction = 0;
    int32_t mainFunction = -1;
    std::vector<ClassLayout> classes;
    std::vector<GlobalSlot> globals;
    std::vector<ImportBinding> imports;
    std::vector<ExportBinding> exports;
    std::vector<std::unique_ptr<NativeFunction>> natives;
    std::vector<Function> functions;
    ModuleState state = ModuleState::NEW;
};

struct Frame {
    FrameData data;
    uint32_t moduleIndex = 0;
    Function* function = nullptr;
    std::vector<Value> localStorage;
    std::vector<Value> stackStorage;
    size_t pc = 0;
};

template <typename T>
static T readValue(std::ifstream& in)
{
    T value{};
    in.read(reinterpret_cast<char*>(&value), sizeof(value));

    if (!in) {
        throw std::runtime_error("invalid bytecode file");
    }

    return value;
}

static std::string readString(std::ifstream& in)
{
    uint32_t length = readValue<uint32_t>(in);
    std::string value(length, '\0');

    if (length > 0) {
        in.read(value.data(), length);

        if (!in) {
            throw std::runtime_error("invalid bytecode file");
        }
    }

    return value;
}

static ValueType readType(std::ifstream& in)
{
    auto kind = readValue<ValueType::Kind>(in);
    if (kind == ValueType::INSTANCE) return ValueType(readString(in));
    if (kind < ValueType::INT || kind > ValueType::FUNCTION) {
        throw std::runtime_error("invalid bytecode type");
    }
    return kind;
}

template <int N>
struct PriorityTag : PriorityTag<N - 1> {};

template <>
struct PriorityTag<0> {};

template <typename Code, typename Runtime>
static auto initAsmCode(Code& code, Runtime& runtime, PriorityTag<2>)
    -> decltype(code.init(runtime.environment(), runtime.cpuFeatures()))
{
    return code.init(runtime.environment(), runtime.cpuFeatures());
}

template <typename Code, typename Runtime>
static auto initAsmCode(Code& code, Runtime& runtime, PriorityTag<1>)
    -> decltype(code.init(runtime.environment(), runtime.cpu_features()))
{
    return code.init(runtime.environment(), runtime.cpu_features());
}

template <typename Code, typename Runtime>
static auto initAsmCode(Code& code, Runtime& runtime, PriorityTag<0>)
    -> decltype(code.init(runtime.environment()))
{
    return code.init(runtime.environment());
}

template <typename Emitter>
static auto newAsmLabel(Emitter& emitter, int) -> decltype(emitter.newLabel())
{
    return emitter.newLabel();
}

template <typename Emitter>
static auto newAsmLabel(Emitter& emitter, long) -> decltype(emitter.new_label())
{
    return emitter.new_label();
}

static std::runtime_error asmjitError(const std::string& operation, asmjit::Error)
{
    return std::runtime_error(operation + " failed");
}

class JitEngine {
public:
    ~JitEngine()
    {
        for (JitCode code : code_) {
            if (code) {
                runtime_.release(code);
            }
        }
    }

    JitCode compile(const Function& function)
    {
        if (!function.jitEligible) {
            return nullptr;
        }

        asmjit::CodeHolder code;
        asmjit::Error error = initAsmCode(code, runtime_, PriorityTag<2>{});

        if (error != asmjit::Error()) {
            throw asmjitError("AsmJit init", error);
        }

        asmjit::x86::Assembler a(&code);
        std::vector<asmjit::Label> labels(function.instructions.size() + 1);

        for (asmjit::Label& label : labels) {
            label = newAsmLabel(a, 0);
        }

#if defined(_WIN32)
        const asmjit::x86::Gp frameReg = asmjit::x86::rcx;
#else
        const asmjit::x86::Gp frameReg = asmjit::x86::rdi;
#endif

        auto loadLocalsBase = [&]() {
            a.mov(asmjit::x86::rax, asmjit::x86::qword_ptr(frameReg, static_cast<int32_t>(offsetof(FrameData, locals))));
        };

        auto loadStackBase = [&]() {
            a.mov(asmjit::x86::rax, asmjit::x86::qword_ptr(frameReg, static_cast<int32_t>(offsetof(FrameData, stack))));
        };

        auto valueOffset = [](uint32_t index) {
            return static_cast<int32_t>(index * sizeof(Value));
        };

        auto writeIntAtRax = [&](uint32_t index, const asmjit::x86::Gp& source) {
            int32_t base = valueOffset(index);
            a.mov(asmjit::x86::byte_ptr(asmjit::x86::rax, base + static_cast<int32_t>(offsetof(Value, tag))),
                static_cast<int>(ValueTag::INT));
            a.mov(asmjit::x86::dword_ptr(asmjit::x86::rax, base + static_cast<int32_t>(offsetof(Value, integer))), source.r32());
        };

        for (size_t pc = 0; pc < function.instructions.size(); ++pc) {
            error = a.bind(labels[pc]);

            if (error != asmjit::Error()) {
                throw asmjitError("AsmJit bind", error);
            }

            const Instruction& instruction = function.instructions[pc];
            int32_t depth = function.stackDepth[pc];

            switch (instruction.opcode) {
            case OpCode::PUSH:
                loadStackBase();
                a.mov(asmjit::x86::r10d, instruction.intOperand);
                writeIntAtRax(static_cast<uint32_t>(depth), asmjit::x86::r10);
                break;

            case OpCode::LOAD:
                loadLocalsBase();
                a.mov(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(instruction.intOperand)) + static_cast<int32_t>(offsetof(Value, integer))));
                loadStackBase();
                writeIntAtRax(static_cast<uint32_t>(depth), asmjit::x86::r10);
                break;

            case OpCode::STORE:
                loadStackBase();
                a.mov(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))));
                loadLocalsBase();
                writeIntAtRax(static_cast<uint32_t>(instruction.intOperand), asmjit::x86::r10);
                break;

            case OpCode::ADD:
            case OpCode::SUB:
            case OpCode::MUL:
                loadStackBase();
                a.mov(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(depth - 2)) + static_cast<int32_t>(offsetof(Value, integer))));

                if (instruction.opcode == OpCode::ADD) {
                    a.add(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                        valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))));
                }
                else if (instruction.opcode == OpCode::SUB) {
                    a.sub(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                        valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))));
                }
                else {
                    a.imul(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                        valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))));
                }

                writeIntAtRax(static_cast<uint32_t>(depth - 2), asmjit::x86::r10);
                break;

            case OpCode::GT:
                loadStackBase();
                a.mov(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(depth - 2)) + static_cast<int32_t>(offsetof(Value, integer))));
                a.cmp(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))));
                a.setg(asmjit::x86::r10b);
                a.movzx(asmjit::x86::r10d, asmjit::x86::r10b);
                writeIntAtRax(static_cast<uint32_t>(depth - 2), asmjit::x86::r10);
                break;

            case OpCode::JMP:
                a.jmp(labels.at(static_cast<size_t>(instruction.intOperand)));
                break;

            case OpCode::JMP_IF_FALSE:
                loadStackBase();
                a.cmp(asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))), 0);
                a.je(labels.at(static_cast<size_t>(instruction.intOperand)));
                break;

            case OpCode::RETURN:
                loadStackBase();
                a.mov(asmjit::x86::r10d, asmjit::x86::dword_ptr(asmjit::x86::rax,
                    valueOffset(static_cast<uint32_t>(depth - 1)) + static_cast<int32_t>(offsetof(Value, integer))));
                writeIntAtRax(0, asmjit::x86::r10);
                a.mov(asmjit::x86::dword_ptr(frameReg, static_cast<int32_t>(offsetof(FrameData, sp))), 1);
                a.ret();
                break;

            default:
                throw std::runtime_error("internal error: unsupported opcode reached JIT compiler");
            }
        }

        error = a.bind(labels.back());

        if (error != asmjit::Error()) {
            throw asmjitError("AsmJit final bind", error);
        }

        a.ret();
        JitCode compiled = nullptr;
        error = runtime_.add(&compiled, &code);

        if (error != asmjit::Error()) {
            throw asmjitError("AsmJit allocation", error);
        }

        code_.push_back(compiled);
        return compiled;
    }

private:
    asmjit::JitRuntime runtime_;
    std::vector<JitCode> code_;
};

class VM {
public:
    VM()
    {
        int status = uv_loop_init(&loop_);

        if (status != 0) {
            throw std::runtime_error(std::string("uv_loop_init failed: ") + uv_strerror(status));
        }

        loopInitialized_ = true;
        jitTrace_ = std::getenv("SVM_JIT_TRACE") != nullptr;
    }

    ~VM()
    {
        closeNativeFunctions();
        closeEventLoop();
    }

    void load(const std::string& filename)
    {
        std::ifstream in(filename, std::ios::binary);

        if (!in) {
            throw std::runtime_error("cannot open bytecode file: " + filename);
        }

        char magic[4];
        in.read(magic, 4);

        bool hasClasses = in && std::string(magic, 4) == "SVM7";
        if (!in || (!hasClasses && std::string(magic, 4) != "SVM6")) {
            throw std::runtime_error("invalid bytecode file; expected SVM6 or SVM7");
        }

        closeNativeFunctions();
        modules_.clear();
        moduleIndices_.clear();
        frames_.clear();
        tasks_.clear();
        heap_.reset();

        uint32_t moduleCount = readValue<uint32_t>(in);
        entryModule_ = readValue<uint32_t>(in);
        modules_.reserve(moduleCount);

        for (uint32_t moduleIndex = 0; moduleIndex < moduleCount; ++moduleIndex) {
            Module module;
            module.id = readString(in);
            module.initFunction = readValue<uint32_t>(in);
            module.mainFunction = readValue<int32_t>(in);

            if (hasClasses) {
                uint32_t classCount = readValue<uint32_t>(in);
                for (uint32_t i = 0; i < classCount; ++i) {
                    ClassLayout layout;
                    layout.name = readString(in);
                    uint32_t fieldCount = readValue<uint32_t>(in);
                    for (uint32_t j = 0; j < fieldCount; ++j) {
                        std::string name = readString(in);
                        layout.fields.push_back({readType(in), std::move(name)});
                    }
                    module.classes.push_back(std::move(layout));
                }
            }

            for (const auto& layout : module.classes) {
                CodeGenerator::validateClass(layout, module.classes);
            }

            uint32_t globalCount = readValue<uint32_t>(in);
            module.globals.reserve(globalCount);

            for (uint32_t i = 0; i < globalCount; ++i) {
                GlobalSlot global;
                global.name = readString(in);
                global.type = readType(in);
                module.globals.push_back(std::move(global));
            }

            uint32_t importCount = readValue<uint32_t>(in);
            module.imports.reserve(importCount);

            for (uint32_t i = 0; i < importCount; ++i) {
                ImportBinding binding;
                binding.localName = readString(in);
                binding.sourceModule = readString(in);
                binding.importedName = readString(in);
                binding.kind = readValue<ModuleBindingKind>(in);
                module.imports.push_back(std::move(binding));
            }

            uint32_t exportCount = readValue<uint32_t>(in);
            module.exports.reserve(exportCount);

            for (uint32_t i = 0; i < exportCount; ++i) {
                ExportBinding binding;
                binding.name = readString(in);
                binding.kind = readValue<ModuleBindingKind>(in);
                binding.index = readValue<uint32_t>(in);
                module.exports.push_back(std::move(binding));
            }

            uint32_t nativeCount = readValue<uint32_t>(in);
            module.natives.reserve(nativeCount);

            for (uint32_t i = 0; i < nativeCount; ++i) {
                auto native = std::make_unique<NativeFunction>();
                native->name = readString(in);
                native->libraryName = readString(in);
                native->symbolName = readString(in);
                native->returnType = readValue<NativeType>(in);
                uint32_t parameterCount = readValue<uint32_t>(in);

                for (uint32_t j = 0; j < parameterCount; ++j) {
                    native->parameterTypes.push_back(readValue<NativeType>(in));
                }

                module.natives.push_back(std::move(native));
            }

            uint32_t functionCount = readValue<uint32_t>(in);
            module.functions.reserve(functionCount);

            for (uint32_t i = 0; i < functionCount; ++i) {
                Function function;
                function.name = readString(in);
                function.returnType = readType(in);
                function.parameterCount = readValue<uint32_t>(in);

                for (uint32_t j = 0; j < function.parameterCount; ++j) {
                    function.parameterTypes.push_back(readType(in));
                }

                function.localCount = readValue<uint32_t>(in);
                uint32_t instructionCount = readValue<uint32_t>(in);
                function.instructions.reserve(instructionCount);

                for (uint32_t j = 0; j < instructionCount; ++j) {
                    Instruction instruction;
                    instruction.opcode = readValue<OpCode>(in);

                    if (instruction.opcode == OpCode::PUSH_STRING) {
                        instruction.stringOperand = readString(in);
                    }
                    else if (instruction.opcode == OpCode::PUSH_DOUBLE) {
                        instruction.doubleOperand = readValue<double>(in);
                    }
                    else {
                        instruction.intOperand = readValue<int32_t>(in);
                    }

                    function.instructions.push_back(std::move(instruction));
                }

                module.functions.push_back(std::move(function));
            }

            modules_.push_back(std::move(module));
        }

        if (entryModule_ >= modules_.size()) {
            throw std::runtime_error("entry module index out of range");
        }

        for (uint32_t i = 0; i < modules_.size(); ++i) {
            if (!moduleIndices_.emplace(modules_[i].id, i).second) {
                throw std::runtime_error("duplicate module id: " + modules_[i].id);
            }
        }

        linkModules();
        prepareNativeFunctions();
        analyzeFunctions();
    }

    void startRemoteConsole(const std::string& address, uint16_t port)
    {
        if (consoleStarted_) {
            throw std::runtime_error("remote console is already running");
        }

        int status = uv_tcp_init(&loop_, &consoleServer_);

        if (status != 0) {
            throw std::runtime_error(std::string("uv_tcp_init failed: ") + uv_strerror(status));
        }

        consoleServer_.data = this;
        sockaddr_in bindAddress{};
        status = uv_ip4_addr(address.c_str(), port, &bindAddress);

        if (status != 0) {
            throw std::runtime_error(std::string("invalid console bind address: ") + uv_strerror(status));
        }

        status = uv_tcp_bind(&consoleServer_, reinterpret_cast<const sockaddr*>(&bindAddress), 0);

        if (status != 0) {
            throw std::runtime_error(std::string("console bind failed: ") + uv_strerror(status));
        }

        status = uv_listen(reinterpret_cast<uv_stream_t*>(&consoleServer_), 16, &VM::onConsoleConnection);

        if (status != 0) {
            throw std::runtime_error(std::string("console listen failed: ") + uv_strerror(status));
        }

        consoleStarted_ = true;
        consoleAddress_ = address;
        consolePort_ = port;
        std::cout << "remote REPL listening on " << address << ':' << port << '\n';
    }

    void run()
    {
        frames_.clear();
        tasks_.clear();
        replRequests_.clear();
        evaluateModule(entryModule_);

        Module& entry = modules_.at(entryModule_);

        if (entry.mainFunction < 0 || static_cast<size_t>(entry.mainFunction) >= entry.functions.size()) {
            throw std::runtime_error("entry module has no valid main function");
        }

        pushFrame({entryModule_, static_cast<uint32_t>(entry.mainFunction)}, {});
        executeFrames();
        runEventLoop();
    }

private:
    struct TimerRequest {
        uv_timer_t handle{};
        VM* vm = nullptr;
        FunctionAddress function{};
        uint64_t id = 0;
    };

    struct ConsoleClient {
        uv_tcp_t handle{};
        VM* vm = nullptr;
        std::string input;
        std::string pendingSource;
        int telnetState = 0;
        bool closed = false;
    };

    struct ConsoleWrite {
        uv_write_t request{};
        std::string data;
    };

    struct ReplRequest {
        ConsoleClient* client = nullptr;
        std::string source;
    };

    union FfiArgStorage {
        int32_t integer;
        double number;
        const char* string;

        FfiArgStorage() : integer(0) {}
    };

    static ffi_type* ffiType(NativeType type)
    {
        switch (type) {
        case NativeType::INT: return &ffi_type_sint32;
        case NativeType::DOUBLE: return &ffi_type_double;
        case NativeType::STRING: return &ffi_type_pointer;
        }

        throw std::runtime_error("unsupported FFI type");
    }

    static ValueType nativeValueType(NativeType type)
    {
        switch (type) {
        case NativeType::INT: return ValueType::INT;
        case NativeType::DOUBLE: return ValueType::DOUBLE;
        case NativeType::STRING: return ValueType::STRING;
        }

        throw std::runtime_error("invalid native type");
    }

    static std::string runtimeTypeName(const ValueType& type)
    {
        switch (type.kind) {
        case ValueType::INSTANCE: return type.className;
        case ValueType::INT: return "int";
        case ValueType::DOUBLE: return "double";
        case ValueType::STRING: return "string";
        case ValueType::INT_ARRAY: return "int[]";
        case ValueType::DOUBLE_ARRAY: return "double[]";
        case ValueType::STRING_ARRAY: return "string[]";
        case ValueType::FUNCTION: return "function";
        }

        return "?";
    }

    static const char* bindingKindName(ModuleBindingKind kind)
    {
        switch (kind) {
        case ModuleBindingKind::FUNCTION: return "function";
        case ModuleBindingKind::NATIVE: return "native";
        case ModuleBindingKind::GLOBAL: return "global";
        }

        return "?";
    }

    void linkModules()
    {
        for (uint32_t moduleIndex = 0; moduleIndex < modules_.size(); ++moduleIndex) {
            Module& module = modules_[moduleIndex];

            if (module.initFunction >= module.functions.size()) {
                throw std::runtime_error("module init function out of range: " + module.id);
            }

            if (module.mainFunction >= 0 && static_cast<size_t>(module.mainFunction) >= module.functions.size()) {
                throw std::runtime_error("module main function out of range: " + module.id);
            }

            for (const ExportBinding& exportEntry : module.exports) {
                validateBindingTarget(moduleIndex, exportEntry.kind, exportEntry.index,
                    "invalid export '" + exportEntry.name + "' in " + module.id);
            }
        }

        for (Module& module : modules_) {
            for (ImportBinding& import : module.imports) {
                auto source = moduleIndices_.find(import.sourceModule);

                if (source == moduleIndices_.end()) {
                    throw std::runtime_error("module not found while linking: " + import.sourceModule);
                }

                Module& target = modules_[source->second];
                const ExportBinding* found = nullptr;

                for (const ExportBinding& exportEntry : target.exports) {
                    if (exportEntry.name == import.importedName) {
                        found = &exportEntry;
                        break;
                    }
                }

                if (!found) {
                    throw std::runtime_error("module '" + target.id + "' does not export '" + import.importedName + "'");
                }

                if (found->kind != import.kind) {
                    throw std::runtime_error("binding kind mismatch for import '" + import.localName + "'");
                }

                import.targetModule = source->second;
                import.targetIndex = found->index;
                import.linked = true;
            }
        }
    }

    void validateBindingTarget(uint32_t moduleIndex, ModuleBindingKind kind, uint32_t index, const std::string& message) const
    {
        const Module& module = modules_.at(moduleIndex);
        bool valid = false;

        if (kind == ModuleBindingKind::FUNCTION) valid = index < module.functions.size();
        else if (kind == ModuleBindingKind::NATIVE) valid = index < module.natives.size();
        else if (kind == ModuleBindingKind::GLOBAL) valid = index < module.globals.size();

        if (!valid) {
            throw std::runtime_error(message);
        }
    }

    void prepareOneNative(NativeFunction& native)
    {
        native.ffiParameterTypes.clear();

        for (NativeType type : native.parameterTypes) {
            native.ffiParameterTypes.push_back(ffiType(type));
        }

        if (ffi_prep_cif(&native.cif, FFI_DEFAULT_ABI,
            static_cast<unsigned int>(native.ffiParameterTypes.size()), ffiType(native.returnType),
            native.ffiParameterTypes.empty() ? nullptr : native.ffiParameterTypes.data()) != FFI_OK) {
            throw std::runtime_error("ffi_prep_cif failed for native function: " + native.name);
        }

        if (uv_dlopen(native.libraryName.c_str(), &native.library) != 0) {
            throw std::runtime_error("cannot load native library '" + native.libraryName + "': " + uv_dlerror(&native.library));
        }

        native.loaded = true;

        if (uv_dlsym(&native.library, native.symbolName.c_str(), &native.symbol) != 0) {
            std::string message = "cannot find native symbol '" + native.symbolName + "': " + uv_dlerror(&native.library);
            uv_dlclose(&native.library);
            native.loaded = false;
            throw std::runtime_error(message);
        }
    }

    void prepareNativeFunctions()
    {
        for (Module& module : modules_) {
            for (auto& native : module.natives) {
                prepareOneNative(*native);
            }
        }
    }

    void closeNativeFunctions()
    {
        for (Module& module : modules_) {
            for (auto& native : module.natives) {
                if (native && native->loaded) {
                    uv_dlclose(&native->library);
                    native->loaded = false;
                }
            }
        }
    }

    void evaluateModule(uint32_t moduleIndex)
    {
        Module& module = modules_.at(moduleIndex);

        if (module.state == ModuleState::EVALUATED) {
            return;
        }

        if (module.state == ModuleState::EVALUATING) {
            return;
        }

        module.state = ModuleState::EVALUATING;

        for (const ImportBinding& import : module.imports) {
            evaluateModule(import.targetModule);
        }

        pushFrame({moduleIndex, module.initFunction}, {});
        executeFrames();
        module.state = ModuleState::EVALUATED;
    }

    int32_t stackDelta(uint32_t moduleIndex, const Instruction& instruction) const
    {
        const Module& module = modules_.at(moduleIndex);

        switch (instruction.opcode) {
        case OpCode::PUSH:
        case OpCode::PUSH_DOUBLE:
        case OpCode::PUSH_STRING:
        case OpCode::LOAD:
        case OpCode::LOAD_GLOBAL:
        case OpCode::LOAD_IMPORT_GLOBAL:
        case OpCode::PUSH_FUNCTION:
        case OpCode::PUSH_IMPORT_FUNCTION:
        case OpCode::NEW_OBJECT:
        case OpCode::PUSH_NULL:
            return 1;

        case OpCode::STORE:
        case OpCode::STORE_GLOBAL:
        case OpCode::PRINT:
        case OpCode::POP:
        case OpCode::JMP_IF_FALSE:
            return -1;

        case OpCode::ADD:
        case OpCode::SUB:
        case OpCode::MUL:
        case OpCode::DIV:
        case OpCode::GT:
        case OpCode::GET_INDEX:
        case OpCode::SET_TIMEOUT:
            return -1;

        case OpCode::CHECK_RECEIVER:
        case OpCode::GET_FIELD:
        case OpCode::TO_DOUBLE:
            return 0;

        case OpCode::SET_FIELD:
            return -2;

        case OpCode::SET_INDEX:
            return -3;

        case OpCode::NEW_ARRAY:
            return 1 - instruction.intOperand;

        case OpCode::CALL: {
            const Function& function = module.functions.at(static_cast<size_t>(instruction.intOperand));
            return 1 - static_cast<int32_t>(function.parameterCount);
        }

        case OpCode::CALL_NATIVE: {
            const NativeFunction& native = *module.natives.at(static_cast<size_t>(instruction.intOperand));
            return 1 - static_cast<int32_t>(native.parameterTypes.size());
        }

        case OpCode::CALL_IMPORT: {
            const ImportBinding& import = module.imports.at(static_cast<size_t>(instruction.intOperand));
            const Module& target = modules_.at(import.targetModule);

            if (import.kind == ModuleBindingKind::FUNCTION) {
                return 1 - static_cast<int32_t>(target.functions.at(import.targetIndex).parameterCount);
            }

            if (import.kind == ModuleBindingKind::NATIVE) {
                return 1 - static_cast<int32_t>(target.natives.at(import.targetIndex)->parameterTypes.size());
            }

            throw std::runtime_error("global import cannot be called");
        }

        case OpCode::RETURN:
            return -1;

        case OpCode::JMP:
        case OpCode::HALT:
            return 0;
        }

        throw std::runtime_error("unknown opcode while analyzing stack");
    }

    void analyzeFunctions()
    {
        for (uint32_t moduleIndex = 0; moduleIndex < modules_.size(); ++moduleIndex) {
            Module& module = modules_[moduleIndex];

            for (uint32_t functionIndex = 0; functionIndex < module.functions.size(); ++functionIndex) {
                analyzeFunction(moduleIndex, functionIndex);
                module.functions[functionIndex].jitEligible = isJitEligible(module.functions[functionIndex]);
            }
        }
    }

    void validateInstructionOperands(uint32_t moduleIndex, const Function& function, size_t pc,
        const Instruction& instruction) const
    {
        const Module& module = modules_.at(moduleIndex);

        auto invalid = [&](const std::string& message) {
            throw std::runtime_error("invalid bytecode in module '" + module.id + "', function '" + function.name
                + "' at instruction " + std::to_string(pc) + ": " + message);
        };

        switch (instruction.opcode) {
        case OpCode::LOAD:
        case OpCode::STORE:
            if (instruction.intOperand < 0 || static_cast<uint32_t>(instruction.intOperand) >= function.localCount) {
                invalid("local index out of range");
            }
            break;

        case OpCode::LOAD_GLOBAL:
        case OpCode::STORE_GLOBAL:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= module.globals.size()) {
                invalid("module global index out of range");
            }
            break;

        case OpCode::LOAD_IMPORT_GLOBAL:
        case OpCode::PUSH_IMPORT_FUNCTION:
        case OpCode::CALL_IMPORT:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= module.imports.size()) {
                invalid("import index out of range");
            }
            break;

        case OpCode::JMP:
        case OpCode::JMP_IF_FALSE:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= function.instructions.size()) {
                invalid("jump target out of range");
            }
            break;

        case OpCode::CALL:
        case OpCode::PUSH_FUNCTION:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= module.functions.size()) {
                invalid("function index out of range");
            }
            break;

        case OpCode::CALL_NATIVE:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= module.natives.size()) {
                invalid("native index out of range");
            }
            break;

        case OpCode::CHECK_RECEIVER:
        case OpCode::NEW_OBJECT:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= module.classes.size()) {
                invalid("class index out of range");
            }
            break;

        case OpCode::GET_FIELD:
        case OpCode::SET_FIELD:
            if (instruction.intOperand < 0) invalid("negative field index");
            break;

        case OpCode::NEW_ARRAY:
            if (instruction.intOperand < 0) {
                invalid("negative array element count");
            }
            break;

        default:
            break;
        }
    }

    void analyzeFunction(uint32_t moduleIndex, uint32_t functionIndex)
    {
        Function& function = modules_.at(moduleIndex).functions.at(functionIndex);

        if (function.parameterTypes.size() != function.parameterCount) {
            throw std::runtime_error("invalid parameter type metadata in function: " + function.name);
        }

        if (function.localCount < function.parameterCount) {
            throw std::runtime_error("invalid local count in function: " + function.name);
        }

        const size_t count = function.instructions.size();
        const int32_t unknown = std::numeric_limits<int32_t>::min();
        function.stackDepth.assign(count + 1, unknown);
        function.stackDepth[0] = 0;
        std::deque<size_t> work;
        work.push_back(0);
        uint32_t maxStack = 0;

        auto propagate = [&](size_t target, int32_t depth) {
            if (target > count) {
                throw std::runtime_error("control-flow target out of range in function: " + function.name);
            }

            if (function.stackDepth[target] == unknown) {
                function.stackDepth[target] = depth;
                work.push_back(target);
            }
            else if (function.stackDepth[target] != depth) {
                throw std::runtime_error("inconsistent operand stack depth in function: " + function.name);
            }
        };

        while (!work.empty()) {
            size_t pc = work.front();
            work.pop_front();

            if (pc == count) {
                continue;
            }

            int32_t before = function.stackDepth[pc];
            const Instruction& instruction = function.instructions[pc];
            validateInstructionOperands(moduleIndex, function, pc, instruction);
            int32_t after = before + stackDelta(moduleIndex, instruction);

            bool needsReceiver = instruction.opcode == OpCode::GET_FIELD || instruction.opcode == OpCode::CHECK_RECEIVER;
            if (after < 0 || (needsReceiver && before == 0)) {
                throw std::runtime_error("operand stack underflow in bytecode function: " + function.name);
            }

            maxStack = std::max(maxStack, static_cast<uint32_t>(std::max(before, after)));

            if (instruction.opcode == OpCode::RETURN || instruction.opcode == OpCode::HALT) {
                continue;
            }

            if (instruction.opcode == OpCode::JMP) {
                propagate(static_cast<size_t>(instruction.intOperand), after);
                continue;
            }

            if (instruction.opcode == OpCode::JMP_IF_FALSE) {
                propagate(static_cast<size_t>(instruction.intOperand), after);
                propagate(pc + 1, after);
                continue;
            }

            propagate(pc + 1, after);
        }

        if (function.stackDepth[count] != unknown) {
            throw std::runtime_error("reachable fallthrough at end of function: " + function.name);
        }

        function.maxStack = std::max<uint32_t>(maxStack, 1);
    }

    static bool isJitOpcode(OpCode opcode)
    {
        switch (opcode) {
        case OpCode::PUSH:
        case OpCode::LOAD:
        case OpCode::STORE:
        case OpCode::ADD:
        case OpCode::SUB:
        case OpCode::MUL:
        case OpCode::GT:
        case OpCode::JMP:
        case OpCode::JMP_IF_FALSE:
        case OpCode::RETURN:
            return true;
        default:
            return false;
        }
    }

    bool isJitEligible(const Function& function) const
    {
        if (function.instructions.empty() || function.name == "main" || function.name == "__module_init__") {
            return false;
        }

        if (function.returnType != ValueType::INT) {
            return false;
        }

        for (const ValueType& type : function.parameterTypes) {
            if (type != ValueType::INT) {
                return false;
            }
        }

        for (size_t i = 0; i < function.instructions.size(); ++i) {
            if (function.stackDepth[i] == std::numeric_limits<int32_t>::min()) {
                return false;
            }

            if (!isJitOpcode(function.instructions[i].opcode)) {
                return false;
            }
        }

        return function.stackDepth.back() == std::numeric_limits<int32_t>::min();
    }

    Frame& currentFrame()
    {
        if (frames_.empty()) {
            throw std::runtime_error("no active frame");
        }

        return frames_.back();
    }

    const Frame& currentFrame() const
    {
        if (frames_.empty()) {
            throw std::runtime_error("no active frame");
        }

        return frames_.back();
    }

    void pushFrame(FunctionAddress address, const std::vector<Value>& arguments)
    {
        Module& module = modules_.at(address.moduleIndex);
        Function& function = module.functions.at(address.functionIndex);

        if (arguments.size() != function.parameterCount) {
            throw std::runtime_error("argument count mismatch while pushing frame for: " + function.name);
        }

        Frame frame;
        frame.moduleIndex = address.moduleIndex;
        frame.function = &function;
        frame.localStorage.resize(function.localCount);
        frame.stackStorage.resize(std::max<uint32_t>(function.maxStack, 1));

        for (size_t i = 0; i < arguments.size(); ++i) {
            frame.localStorage[i] = arguments[i];
        }

        frame.data.locals = frame.localStorage.data();
        frame.data.stack = frame.stackStorage.data();
        frame.data.sp = 0;
        frames_.push_back(std::move(frame));
        Frame& stored = frames_.back();
        stored.data.locals = stored.localStorage.data();
        stored.data.stack = stored.stackStorage.data();
    }

    void pushValue(const Value& value)
    {
        Frame& frame = currentFrame();

        if (frame.data.sp >= frame.stackStorage.size()) {
            throw std::runtime_error("operand stack overflow");
        }

        frame.data.stack[frame.data.sp++] = value;
    }

    Value popValue()
    {
        Frame& frame = currentFrame();

        if (frame.data.sp == 0) {
            throw std::runtime_error("operand stack underflow");
        }

        return frame.data.stack[--frame.data.sp];
    }

    int32_t popInt()
    {
        Value value = popValue();

        if (value.tag != ValueTag::INT) {
            throw std::runtime_error("expected int value");
        }

        return value.integer;
    }

    FunctionAddress popFunction()
    {
        Value value = popValue();

        if (value.tag != ValueTag::FUNCTION) {
            throw std::runtime_error("expected function reference");
        }

        return value.function;
    }

    static bool isNumericValue(const Value& value)
    {
        return value.tag == ValueTag::INT || value.tag == ValueTag::DOUBLE;
    }

    static double numericDouble(const Value& value)
    {
        if (value.tag == ValueTag::INT) return static_cast<double>(value.integer);
        if (value.tag == ValueTag::DOUBLE) return value.number;
        throw std::runtime_error("expected numeric value");
    }

    static Obj* asObject(const Value& value)
    {
        if (value.tag != ValueTag::OBJECT || !value.object) {
            throw std::runtime_error("expected object value");
        }

        return value.object;
    }

    static ObjString* asString(const Value& value)
    {
        Obj* object = asObject(value);

        if (object->type != ObjType::STRING) {
            throw std::runtime_error("expected string value");
        }

        return static_cast<ObjString*>(object);
    }

    static ObjArray* asArray(const Value& value)
    {
        Obj* object = asObject(value);

        if (object->type != ObjType::ARRAY) {
            throw std::runtime_error("expected array value");
        }

        return static_cast<ObjArray*>(object);
    }

    void executeFrames()
    {
        while (!frames_.empty()) {
            Frame& frame = currentFrame();

            if (frame.pc >= frame.function->instructions.size()) {
                throw std::runtime_error("instruction pointer out of range in function: " + frame.function->name);
            }

            Instruction instruction = frame.function->instructions[frame.pc++];

            switch (instruction.opcode) {
            case OpCode::PUSH:
                pushValue(Value::fromInt(instruction.intOperand));
                break;
            case OpCode::PUSH_DOUBLE:
                pushValue(Value::fromDouble(instruction.doubleOperand));
                break;
            case OpCode::PUSH_STRING:
                pushValue(Value::fromObject(heap_.makeString(instruction.stringOperand)));
                break;
            case OpCode::LOAD:
                executeLoad(instruction.intOperand);
                break;
            case OpCode::STORE:
                executeStore(instruction.intOperand);
                break;
            case OpCode::LOAD_GLOBAL:
                executeLoadGlobal(instruction.intOperand);
                break;
            case OpCode::STORE_GLOBAL:
                executeStoreGlobal(instruction.intOperand);
                break;
            case OpCode::LOAD_IMPORT_GLOBAL:
                executeLoadImportGlobal(instruction.intOperand);
                break;
            case OpCode::ADD:
                executeAdd();
                break;
            case OpCode::SUB:
                executeNumericBinary(OpCode::SUB);
                break;
            case OpCode::MUL:
                executeNumericBinary(OpCode::MUL);
                break;
            case OpCode::DIV:
                executeNumericBinary(OpCode::DIV);
                break;
            case OpCode::GT:
                executeGt();
                break;
            case OpCode::TO_DOUBLE:
                executeToDouble();
                break;
            case OpCode::JMP:
                jump(instruction.intOperand);
                break;
            case OpCode::JMP_IF_FALSE:
                executeJumpIfFalse(instruction.intOperand);
                break;
            case OpCode::CALL:
                executeCall(instruction.intOperand);
                break;
            case OpCode::CALL_NATIVE:
                executeCallNative(instruction.intOperand);
                break;
            case OpCode::CALL_IMPORT:
                executeCallImport(instruction.intOperand);
                break;
            case OpCode::RETURN:
                executeReturn();
                break;
            case OpCode::PRINT:
                executePrint();
                break;
            case OpCode::HALT:
                frames_.pop_back();
                break;
            case OpCode::NEW_OBJECT:
                executeNewObject(instruction.intOperand);
                break;
            case OpCode::PUSH_NULL:
                pushValue(Value::fromObject(nullptr));
                break;
            case OpCode::CHECK_RECEIVER: {
                Value receiver = popValue();
                if (receiver.tag == ValueTag::OBJECT && !receiver.object) {
                    throw std::runtime_error("method call on null instance");
                }
                Obj* object = asObject(receiver);
                if (object->type != ObjType::INSTANCE) throw std::runtime_error("expected method receiver");
                auto* instance = static_cast<ObjInstance*>(object);
                if (instance->moduleIndex != frame.moduleIndex ||
                    instance->classIndex != static_cast<uint32_t>(instruction.intOperand)) {
                    throw std::runtime_error("method receiver class mismatch");
                }
                pushValue(receiver);
                break;
            }
            case OpCode::GET_FIELD:
                pushValue(instanceField(popValue(), instruction.intOperand));
                break;
            case OpCode::SET_FIELD: {
                Value value = popValue();
                instanceField(popValue(), instruction.intOperand) = value;
                break;
            }
            case OpCode::NEW_ARRAY:
                executeNewArray(instruction.intOperand);
                break;
            case OpCode::GET_INDEX:
                executeGetIndex();
                break;
            case OpCode::SET_INDEX:
                executeSetIndex();
                break;
            case OpCode::PUSH_FUNCTION:
                executePushFunction(instruction.intOperand);
                break;
            case OpCode::PUSH_IMPORT_FUNCTION:
                executePushImportFunction(instruction.intOperand);
                break;
            case OpCode::SET_TIMEOUT:
                executeSetTimeout();
                break;
            case OpCode::POP:
                popValue();
                break;
            }
        }
    }

    void executeLoad(int32_t index)
    {
        Frame& frame = currentFrame();

        if (index < 0 || static_cast<uint32_t>(index) >= frame.function->localCount) {
            throw std::runtime_error("local index out of range");
        }

        pushValue(frame.data.locals[index]);
    }

    void executeStore(int32_t index)
    {
        Frame& frame = currentFrame();

        if (index < 0 || static_cast<uint32_t>(index) >= frame.function->localCount) {
            throw std::runtime_error("local index out of range");
        }

        Value value = popValue();
        currentFrame().data.locals[index] = value;
    }

    void executeLoadGlobal(int32_t index)
    {
        Module& module = modules_.at(currentFrame().moduleIndex);

        if (index < 0 || static_cast<size_t>(index) >= module.globals.size()) {
            throw std::runtime_error("module global index out of range");
        }

        GlobalSlot& global = module.globals[static_cast<size_t>(index)];

        if (!global.initialized) {
            throw std::runtime_error("global binding accessed before initialization: " + module.id + "::" + global.name);
        }

        pushValue(global.value);
    }

    void executeStoreGlobal(int32_t index)
    {
        Module& module = modules_.at(currentFrame().moduleIndex);

        if (index < 0 || static_cast<size_t>(index) >= module.globals.size()) {
            throw std::runtime_error("module global index out of range");
        }

        Value value = popValue();
        GlobalSlot& global = module.globals[static_cast<size_t>(index)];
        global.value = value;
        global.initialized = true;
    }

    ImportBinding& currentImport(int32_t index)
    {
        Module& module = modules_.at(currentFrame().moduleIndex);

        if (index < 0 || static_cast<size_t>(index) >= module.imports.size()) {
            throw std::runtime_error("import index out of range");
        }

        ImportBinding& import = module.imports[static_cast<size_t>(index)];

        if (!import.linked) {
            throw std::runtime_error("import is not linked: " + import.localName);
        }

        return import;
    }

    void executeLoadImportGlobal(int32_t index)
    {
        ImportBinding& import = currentImport(index);

        if (import.kind != ModuleBindingKind::GLOBAL) {
            throw std::runtime_error("import is not a global binding: " + import.localName);
        }

        Module& target = modules_.at(import.targetModule);
        GlobalSlot& global = target.globals.at(import.targetIndex);

        if (!global.initialized) {
            throw std::runtime_error("imported binding accessed before initialization: " + target.id + "::" + global.name);
        }

        pushValue(global.value);
    }

    void executeAdd()
    {
        Value right = popValue();
        Value left = popValue();

        if (left.tag == ValueTag::OBJECT && right.tag == ValueTag::OBJECT) {
            ObjString* leftString = asString(left);
            ObjString* rightString = asString(right);
            std::string result;
            result.reserve(static_cast<size_t>(leftString->length) + rightString->length);
            result.append(leftString->chars, leftString->length);
            result.append(rightString->chars, rightString->length);
            pushValue(Value::fromObject(heap_.makeString(result)));
            return;
        }

        if (!isNumericValue(left) || !isNumericValue(right)) {
            throw std::runtime_error("'+' requires numeric operands or two strings");
        }

        if (left.tag == ValueTag::INT && right.tag == ValueTag::INT) {
            int64_t result = static_cast<int64_t>(left.integer) + right.integer;
            pushValue(Value::fromInt(static_cast<int32_t>(result)));
            return;
        }

        pushValue(Value::fromDouble(numericDouble(left) + numericDouble(right)));
    }

    void executeNumericBinary(OpCode opcode)
    {
        Value right = popValue();
        Value left = popValue();

        if (!isNumericValue(left) || !isNumericValue(right)) {
            throw std::runtime_error("numeric operator requires int/double operands");
        }

        if (left.tag == ValueTag::INT && right.tag == ValueTag::INT) {
            int64_t a = left.integer;
            int64_t b = right.integer;

            if (opcode == OpCode::SUB) pushValue(Value::fromInt(static_cast<int32_t>(a - b)));
            else if (opcode == OpCode::MUL) pushValue(Value::fromInt(static_cast<int32_t>(a * b)));
            else {
                if (b == 0) throw std::runtime_error("integer division by zero");
                pushValue(Value::fromInt(static_cast<int32_t>(a / b)));
            }

            return;
        }

        double a = numericDouble(left);
        double b = numericDouble(right);

        if (opcode == OpCode::SUB) pushValue(Value::fromDouble(a - b));
        else if (opcode == OpCode::MUL) pushValue(Value::fromDouble(a * b));
        else {
            if (b == 0.0) throw std::runtime_error("double division by zero");
            pushValue(Value::fromDouble(a / b));
        }
    }

    void executeGt()
    {
        Value right = popValue();
        Value left = popValue();

        if (!isNumericValue(left) || !isNumericValue(right)) {
            throw std::runtime_error("'>' requires numeric operands");
        }

        pushValue(Value::fromInt(numericDouble(left) > numericDouble(right) ? 1 : 0));
    }

    void executeToDouble()
    {
        Value value = popValue();

        if (value.tag != ValueTag::INT) {
            throw std::runtime_error("TO_DOUBLE expects int");
        }

        pushValue(Value::fromDouble(static_cast<double>(value.integer)));
    }

    void jump(int32_t target)
    {
        Frame& frame = currentFrame();

        if (target < 0 || static_cast<size_t>(target) >= frame.function->instructions.size()) {
            throw std::runtime_error("jump target out of range");
        }

        frame.pc = static_cast<size_t>(target);
    }

    void executeJumpIfFalse(int32_t target)
    {
        int32_t condition = popInt();

        if (condition == 0) {
            jump(target);
        }
    }

    std::vector<Value> popArguments(size_t count)
    {
        std::vector<Value> arguments(count);

        for (size_t i = count; i > 0; --i) {
            arguments[i - 1] = popValue();
        }

        return arguments;
    }

    static bool allIntegers(const std::vector<Value>& values)
    {
        for (const Value& value : values) {
            if (value.tag != ValueTag::INT) {
                return false;
            }
        }

        return true;
    }

    void invokeFunction(FunctionAddress address, std::vector<Value> arguments)
    {
        Module& module = modules_.at(address.moduleIndex);
        Function& function = module.functions.at(address.functionIndex);
        ++function.callCount;

        if (!function.jitCode && function.jitEligible && function.callCount >= JIT_THRESHOLD && allIntegers(arguments)) {
            function.jitCode = jit_.compile(function);

            if (jitTrace_ && function.jitCode) {
                std::cerr << "[jit] compiled " << module.id << "::" << function.name
                    << " after " << function.callCount << " calls\n";
            }
        }

        if (function.jitCode && allIntegers(arguments)) {
            executeJitFunction(address, arguments);
            return;
        }

        pushFrame(address, arguments);
    }

    void executeCall(int32_t functionIndex)
    {
        uint32_t moduleIndex = currentFrame().moduleIndex;
        Module& module = modules_.at(moduleIndex);

        if (functionIndex < 0 || static_cast<size_t>(functionIndex) >= module.functions.size()) {
            throw std::runtime_error("function index out of range");
        }

        Function& function = module.functions[static_cast<size_t>(functionIndex)];
        invokeFunction({moduleIndex, static_cast<uint32_t>(functionIndex)}, popArguments(function.parameterCount));
    }

    void executeCallImport(int32_t importIndex)
    {
        ImportBinding& import = currentImport(importIndex);

        if (import.kind == ModuleBindingKind::FUNCTION) {
            Function& function = modules_.at(import.targetModule).functions.at(import.targetIndex);
            invokeFunction({import.targetModule, import.targetIndex}, popArguments(function.parameterCount));
            return;
        }

        if (import.kind == ModuleBindingKind::NATIVE) {
            executeNative(import.targetModule, import.targetIndex);
            return;
        }

        throw std::runtime_error("global import cannot be called: " + import.localName);
    }

    void executeJitFunction(FunctionAddress address, const std::vector<Value>& arguments)
    {
        pushFrame(address, arguments);
        Function& function = modules_.at(address.moduleIndex).functions.at(address.functionIndex);
        Frame& jitFrame = currentFrame();
        function.jitCode(&jitFrame.data);

        if (jitFrame.data.sp != 1 || jitFrame.data.stack[0].tag != ValueTag::INT) {
            throw std::runtime_error("JIT function returned invalid value");
        }

        Value result = jitFrame.data.stack[0];
        frames_.pop_back();
        pushValue(result);
    }

    void executeReturn()
    {
        Value returnValue = popValue();
        frames_.pop_back();

        if (!frames_.empty()) {
            pushValue(returnValue);
        }
    }

    void executePrint()
    {
        std::string text = formatValue(popValue());
        std::cout << text << '\n';
        broadcastConsole(text + "\r\n");
    }

    std::string formatValue(const Value& value) const
    {
        if (value.tag == ValueTag::INT) {
            return std::to_string(value.integer);
        }

        if (value.tag == ValueTag::DOUBLE) {
            std::ostringstream out;
            out << std::setprecision(15) << value.number;
            return out.str();
        }

        if (value.tag == ValueTag::FUNCTION) {
            const Module& module = modules_.at(value.function.moduleIndex);
            const Function& function = module.functions.at(value.function.functionIndex);
            return "<function " + module.id + "::" + function.name + ">";
        }

        if (value.tag == ValueTag::OBJECT && !value.object) return "null";
        Obj* object = asObject(value);

        if (object->type == ObjType::INSTANCE) {
            return "<" + layoutOf(*static_cast<ObjInstance*>(object)).name + ">";
        }

        if (object->type == ObjType::STRING) {
            ObjString* string = static_cast<ObjString*>(object);
            return std::string(string->chars, string->length);
        }

        ObjArray* array = static_cast<ObjArray*>(object);
        std::string result = "[";

        for (uint32_t i = 0; i < array->length; ++i) {
            if (i > 0) result += ", ";
            result += formatValue(array->elements[i]);
        }

        result += ']';
        return result;
    }

    const ClassLayout& layoutOf(const ObjInstance& instance) const
    {
        return modules_.at(instance.moduleIndex).classes.at(instance.classIndex);
    }

    Value& instanceField(const Value& receiver, int32_t slot)
    {
        if (receiver.tag == ValueTag::OBJECT && !receiver.object) {
            throw std::runtime_error("field access on null instance");
        }
        Obj* object = asObject(receiver);
        if (object->type != ObjType::INSTANCE) throw std::runtime_error("expected class instance");
        auto* instance = static_cast<ObjInstance*>(object);
        if (slot < 0 || static_cast<size_t>(slot) >= layoutOf(*instance).fields.size()) {
            throw std::runtime_error("field index out of range");
        }
        return instance->fields[slot];
    }

    void executeNewObject(uint32_t classIndex)
    {
        uint32_t moduleIndex = currentFrame().moduleIndex;
        const auto& fields = modules_.at(moduleIndex).classes.at(classIndex).fields;
        ObjInstance* instance = heap_.makeInstance(moduleIndex, classIndex, fields.size());
        for (size_t i = 0; i < fields.size(); ++i) {
            instance->fields[i] = defaultValue(fields[i].type);
        }
        pushValue(Value::fromObject(instance));
    }

    void executeNewArray(int32_t count)
    {
        if (count < 0) {
            throw std::runtime_error("negative array size");
        }

        Frame& frame = currentFrame();

        if (static_cast<uint32_t>(count) > frame.data.sp) {
            throw std::runtime_error("not enough values for array creation");
        }

        std::vector<Value> values(static_cast<size_t>(count));

        for (int32_t i = count; i > 0; --i) {
            values[static_cast<size_t>(i - 1)] = popValue();
        }

        pushValue(Value::fromObject(heap_.makeArray(values)));
    }

    void executeGetIndex()
    {
        int32_t index = popInt();
        ObjArray* array = asArray(popValue());

        if (index < 0 || static_cast<uint32_t>(index) >= array->length) {
            throw std::runtime_error("array index out of range");
        }

        pushValue(array->elements[index]);
    }

    void executeSetIndex()
    {
        Value value = popValue();
        int32_t index = popInt();
        ObjArray* array = asArray(popValue());

        if (index < 0 || static_cast<uint32_t>(index) >= array->length) {
            throw std::runtime_error("array index out of range");
        }

        array->elements[index] = value;
    }

    void executePushFunction(int32_t functionIndex)
    {
        uint32_t moduleIndex = currentFrame().moduleIndex;
        Module& module = modules_.at(moduleIndex);

        if (functionIndex < 0 || static_cast<size_t>(functionIndex) >= module.functions.size()) {
            throw std::runtime_error("function reference index out of range");
        }

        pushValue(Value::fromFunction({moduleIndex, static_cast<uint32_t>(functionIndex)}));
    }

    void executePushImportFunction(int32_t importIndex)
    {
        ImportBinding& import = currentImport(importIndex);

        if (import.kind != ModuleBindingKind::FUNCTION) {
            throw std::runtime_error("import is not a function: " + import.localName);
        }

        pushValue(Value::fromFunction({import.targetModule, import.targetIndex}));
    }

    void executeCallNative(int32_t nativeIndex)
    {
        uint32_t moduleIndex = currentFrame().moduleIndex;
        Module& module = modules_.at(moduleIndex);

        if (nativeIndex < 0 || static_cast<size_t>(nativeIndex) >= module.natives.size()) {
            throw std::runtime_error("native function index out of range");
        }

        executeNative(moduleIndex, static_cast<uint32_t>(nativeIndex));
    }

    void executeNative(uint32_t moduleIndex, uint32_t nativeIndex)
    {
        NativeFunction& native = *modules_.at(moduleIndex).natives.at(nativeIndex);
        std::vector<Value> arguments = popArguments(native.parameterTypes.size());
        std::vector<FfiArgStorage> storage(arguments.size());
        std::vector<void*> argumentPointers(arguments.size());

        for (size_t i = 0; i < arguments.size(); ++i) {
            if (native.parameterTypes[i] == NativeType::INT) {
                if (arguments[i].tag != ValueTag::INT) throw std::runtime_error("FFI expected int argument");
                storage[i].integer = arguments[i].integer;
                argumentPointers[i] = &storage[i].integer;
            }
            else if (native.parameterTypes[i] == NativeType::DOUBLE) {
                if (!isNumericValue(arguments[i])) throw std::runtime_error("FFI expected double argument");
                storage[i].number = numericDouble(arguments[i]);
                argumentPointers[i] = &storage[i].number;
            }
            else {
                ObjString* string = asString(arguments[i]);
                storage[i].string = string->chars;
                argumentPointers[i] = &storage[i].string;
            }
        }

        void** args = argumentPointers.empty() ? nullptr : argumentPointers.data();

        if (native.returnType == NativeType::INT) {
            int32_t result = 0;
            ffi_call(&native.cif, FFI_FN(native.symbol), &result, args);
            pushValue(Value::fromInt(result));
            return;
        }

        if (native.returnType == NativeType::DOUBLE) {
            double result = 0.0;
            ffi_call(&native.cif, FFI_FN(native.symbol), &result, args);
            pushValue(Value::fromDouble(result));
            return;
        }

        void* result = nullptr;
        ffi_call(&native.cif, FFI_FN(native.symbol), &result, args);

        if (!result) {
            throw std::runtime_error("native string function returned null");
        }

        pushValue(Value::fromObject(heap_.makeString(static_cast<const char*>(result))));
    }

    void executeSetTimeout()
    {
        int32_t delay = popInt();
        FunctionAddress callback = popFunction();

        if (delay < 0) {
            throw std::runtime_error("setTimeout delay cannot be negative");
        }

        Function& function = modules_.at(callback.moduleIndex).functions.at(callback.functionIndex);

        if (function.parameterCount != 0) {
            throw std::runtime_error("setTimeout callback must be a zero-argument function");
        }

        uint64_t id = scheduleTimer(callback, static_cast<uint64_t>(delay));
        pushValue(Value::fromInt(static_cast<int32_t>(id)));
    }

    uint64_t scheduleTimer(FunctionAddress function, uint64_t delay)
    {
        auto* request = new TimerRequest();
        request->vm = this;
        request->function = function;
        request->id = nextTimerId_++;

        int status = uv_timer_init(&loop_, &request->handle);

        if (status != 0) {
            delete request;
            throw std::runtime_error(std::string("uv_timer_init failed: ") + uv_strerror(status));
        }

        request->handle.data = request;
        status = uv_timer_start(&request->handle, &VM::onTimer, delay, 0);

        if (status != 0) {
            uv_close(reinterpret_cast<uv_handle_t*>(&request->handle), &VM::onTimerClosed);
            uv_run(&loop_, UV_RUN_NOWAIT);
            throw std::runtime_error(std::string("uv_timer_start failed: ") + uv_strerror(status));
        }

        ++activeTimers_;
        return request->id;
    }

    static void onTimer(uv_timer_t* handle)
    {
        auto* request = static_cast<TimerRequest*>(handle->data);
        request->vm->tasks_.push_back(request->function);

        if (request->vm->activeTimers_ > 0) {
            --request->vm->activeTimers_;
        }

        uv_timer_stop(handle);
        uv_close(reinterpret_cast<uv_handle_t*>(handle), &VM::onTimerClosed);
    }

    static void onTimerClosed(uv_handle_t* handle)
    {
        delete static_cast<TimerRequest*>(handle->data);
    }

    static std::string trim(const std::string& text)
    {
        size_t begin = 0;

        while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
        size_t end = text.size();
        while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
        return text.substr(begin, end - begin);
    }

    static bool sourceNeedsContinuation(const std::string& source)
    {
        int round = 0;
        int square = 0;
        int curly = 0;
        bool inString = false;
        bool escaped = false;
        bool lineComment = false;

        for (size_t i = 0; i < source.size(); ++i) {
            char c = source[i];

            if (lineComment) {
                if (c == '\n') lineComment = false;
                continue;
            }

            if (inString) {
                if (escaped) escaped = false;
                else if (c == '\\') escaped = true;
                else if (c == '"') inString = false;
                continue;
            }

            if (c == '"') {
                inString = true;
                continue;
            }

            if (c == '/' && i + 1 < source.size() && source[i + 1] == '/') {
                lineComment = true;
                ++i;
                continue;
            }

            if (c == '(') ++round;
            else if (c == ')') --round;
            else if (c == '[') ++square;
            else if (c == ']') --square;
            else if (c == '{') ++curly;
            else if (c == '}') --curly;
        }

        return inString || round > 0 || square > 0 || curly > 0;
    }

    static const FunctionDecl& replFunctionFromAst(const Program& program)
    {
        if (program.declarations.size() != 1) {
            throw std::runtime_error("internal REPL wrapper produced unexpected declarations");
        }

        const auto* function = dynamic_cast<const FunctionDecl*>(program.declarations[0].get());

        if (!function) {
            throw std::runtime_error("internal REPL wrapper did not produce a function");
        }

        return *function;
    }

    ReplCompileEnvironment buildReplEnvironment() const
    {
        ReplCompileEnvironment environment;
        const Module& entry = modules_.at(entryModule_);
        environment.classes = entry.classes;

        for (uint32_t i = 0; i < entry.functions.size(); ++i) {
            if (static_cast<int32_t>(i) == entry.mainFunction || i == entry.initFunction) continue;
            const Function& function = entry.functions[i];
            ReplFunctionSymbol symbol;
            symbol.name = function.name;
            symbol.index = i;
            symbol.returnType = function.returnType;

            symbol.parameterTypes = function.parameterTypes;
            environment.functions.push_back(std::move(symbol));
        }

        for (uint32_t i = 0; i < entry.natives.size(); ++i) {
            const NativeFunction& native = *entry.natives[i];
            ReplNativeSymbol symbol;
            symbol.name = native.name;
            symbol.index = i;
            symbol.returnType = nativeValueType(native.returnType);

            for (NativeType type : native.parameterTypes) symbol.parameterTypes.push_back(nativeValueType(type));
            environment.natives.push_back(std::move(symbol));
        }

        for (uint32_t i = 0; i < entry.globals.size(); ++i) {
            environment.globals.push_back({entry.globals[i].name, i, entry.globals[i].type, false});
        }

        for (uint32_t i = 0; i < entry.imports.size(); ++i) {
            const ImportBinding& import = entry.imports[i];
            const Module& target = modules_.at(import.targetModule);

            if (import.kind == ModuleBindingKind::FUNCTION) {
                const Function& function = target.functions.at(import.targetIndex);
                ReplFunctionSymbol symbol;
                symbol.name = import.localName;
                symbol.index = i;
                symbol.returnType = function.returnType;
                symbol.imported = true;
                symbol.parameterTypes = function.parameterTypes;
                environment.functions.push_back(std::move(symbol));
            }
            else if (import.kind == ModuleBindingKind::NATIVE) {
                const NativeFunction& native = *target.natives.at(import.targetIndex);
                ReplNativeSymbol symbol;
                symbol.name = import.localName;
                symbol.index = i;
                symbol.returnType = nativeValueType(native.returnType);
                symbol.imported = true;
                for (NativeType type : native.parameterTypes) symbol.parameterTypes.push_back(nativeValueType(type));
                environment.natives.push_back(std::move(symbol));
            }
            else {
                const GlobalSlot& global = target.globals.at(import.targetIndex);
                environment.globals.push_back({import.localName, i, global.type, true});
            }
        }

        return environment;
    }

    bool replNameExists(const std::string& name) const
    {
        const Module& entry = modules_.at(entryModule_);

        for (const auto& layout : entry.classes) if (layout.name == name) return true;
        for (const Function& function : entry.functions) if (function.name == name) return true;
        for (const auto& native : entry.natives) if (native->name == name) return true;
        for (const GlobalSlot& global : entry.globals) if (global.name == name) return true;
        for (const ImportBinding& import : entry.imports) if (import.localName == name) return true;
        return false;
    }

    void installDynamicFunction(const FunctionDecl& declaration)
    {
        if (declaration.name == "main") throw std::runtime_error("REPL cannot redefine main");
        if (declaration.exported) throw std::runtime_error("REPL dynamic export is not supported");
        if (replNameExists(declaration.name)) throw std::runtime_error("duplicate top-level name: " + declaration.name);

        Module& entry = modules_.at(entryModule_);
        ReplCompileEnvironment environment = buildReplEnvironment();
        ReplFunctionSymbol self;
        self.name = declaration.name;
        self.index = static_cast<uint32_t>(entry.functions.size());
        self.returnType = declaration.returnType;
        for (const Parameter& parameter : declaration.parameters) self.parameterTypes.push_back(parameter.type);
        environment.functions.push_back(self);

        CodeGenerator generator;
        CompiledFunction compiled = generator.generateDynamicFunction(declaration, environment);
        entry.functions.push_back(makeRuntimeFunction(compiled));

        try {
            uint32_t index = static_cast<uint32_t>(entry.functions.size() - 1);
            analyzeFunction(entryModule_, index);
            entry.functions.back().jitEligible = isJitEligible(entry.functions.back());
        }
        catch (...) {
            entry.functions.pop_back();
            throw;
        }
    }

    void installDynamicNative(const NativeDecl& declaration)
    {
        if (declaration.exported) throw std::runtime_error("REPL dynamic export is not supported");
        if (replNameExists(declaration.name)) throw std::runtime_error("duplicate top-level name: " + declaration.name);

        auto native = std::make_unique<NativeFunction>();
        native->name = declaration.name;
        native->libraryName = declaration.library;
        native->symbolName = declaration.symbol;

        if (declaration.returnType == ValueType::INT) native->returnType = NativeType::INT;
        else if (declaration.returnType == ValueType::DOUBLE) native->returnType = NativeType::DOUBLE;
        else if (declaration.returnType == ValueType::STRING) native->returnType = NativeType::STRING;
        else throw std::runtime_error("native return type must be int, double, or string");

        for (const Parameter& parameter : declaration.parameters) {
            if (parameter.type == ValueType::INT) native->parameterTypes.push_back(NativeType::INT);
            else if (parameter.type == ValueType::DOUBLE) native->parameterTypes.push_back(NativeType::DOUBLE);
            else if (parameter.type == ValueType::STRING) native->parameterTypes.push_back(NativeType::STRING);
            else throw std::runtime_error("native parameter type must be int, double, or string");
        }

        prepareOneNative(*native);
        modules_.at(entryModule_).natives.push_back(std::move(native));
    }

    bool tryInstallTopLevel(const std::string& source)
    {
        std::unique_ptr<Program> ast;

        try {
            ast = parseSourceString(source);
        }
        catch (const std::exception&) {
            return false;
        }

        if (ast->declarations.size() != 1) {
            throw std::runtime_error("REPL accepts one top-level declaration at a time");
        }

        if (const auto* cls = dynamic_cast<const ClassDecl*>(ast->declarations[0].get())) {
            if (replNameExists(cls->layout.name)) {
                throw std::runtime_error("duplicate top-level name: " + cls->layout.name);
            }
            Module& entry = modules_.at(entryModule_);
            uint32_t first = static_cast<uint32_t>(entry.functions.size());
            CodeGenerator generator;
            auto methods = generator.generateDynamicClass(*cls, buildReplEnvironment(), first);
            entry.classes.push_back(cls->layout);
            try {
                // Install all signatures before analyzing calls between methods.
                for (const auto& method : methods) entry.functions.push_back(makeRuntimeFunction(method));
                for (uint32_t i = first; i < entry.functions.size(); ++i) analyzeFunction(entryModule_, i);
            }
            catch (...) {
                entry.functions.resize(first);
                entry.classes.pop_back();
                throw;
            }
            return true;
        }

        if (const auto* function = dynamic_cast<const FunctionDecl*>(ast->declarations[0].get())) {
            installDynamicFunction(*function);
            return true;
        }

        if (const auto* native = dynamic_cast<const NativeDecl*>(ast->declarations[0].get())) {
            installDynamicNative(*native);
            return true;
        }

        if (dynamic_cast<const ImportDecl*>(ast->declarations[0].get())) {
            throw std::runtime_error("REPL cannot mutate the linked module graph; imports belong in source modules");
        }

        return false;
    }

    CompiledReplFragment compileReplSource(const std::string& source)
    {
        ReplCompileEnvironment environment = buildReplEnvironment();
        std::string expressionWrapper = "int __repl__(){\nprint(\n" + source + "\n);\nreturn 0;\n}";
        std::unique_ptr<Program> ast;

        try {
            ast = parseSourceString(expressionWrapper);
        }
        catch (const std::exception&) {
            ast.reset();
        }

        if (ast) {
            CodeGenerator generator;
            return generator.generateReplFragment(replFunctionFromAst(*ast), environment);
        }

        std::string statement = source;
        std::string stripped = trim(statement);

        if (stripped.empty()) throw std::runtime_error("empty REPL input");
        char last = stripped.back();
        if (last != ';' && last != '}') statement += ';';
        std::string statementWrapper = "int __repl__(){\n" + statement + "\nreturn 0;\n}";
        ast = parseSourceString(statementWrapper);
        CodeGenerator generator;
        return generator.generateReplFragment(replFunctionFromAst(*ast), environment);
    }

    Function makeRuntimeFunction(const CompiledFunction& source) const
    {
        Function function;
        function.name = source.name;
        function.returnType = source.returnType;
        function.localCount = source.localCount;

        function.parameterTypes = source.parameterTypes;
        function.parameterCount = static_cast<uint32_t>(function.parameterTypes.size());

        for (const BytecodeInstruction& sourceInstruction : source.code) {
            Instruction instruction;
            instruction.opcode = parseOpcode(sourceInstruction.op);
            instruction.intOperand = sourceInstruction.intOperand;
            instruction.doubleOperand = sourceInstruction.doubleOperand;
            instruction.stringOperand = sourceInstruction.stringOperand;
            function.instructions.push_back(std::move(instruction));
        }

        return function;
    }

    Value defaultValue(const ValueType& type)
    {
        switch (type.kind) {
        case ValueType::INSTANCE: return Value::fromObject(nullptr);
        case ValueType::INT: return Value::fromInt(0);
        case ValueType::DOUBLE: return Value::fromDouble(0.0);
        case ValueType::STRING: return Value::fromObject(heap_.makeString(""));
        case ValueType::INT_ARRAY:
        case ValueType::DOUBLE_ARRAY:
        case ValueType::STRING_ARRAY:
            return Value::fromObject(heap_.makeArray({}));
        case ValueType::FUNCTION:
            throw std::runtime_error("persistent function variables are not supported");
        }

        throw std::runtime_error("invalid global type");
    }

    void executeReplSource(const std::string& source)
    {
        if (tryInstallTopLevel(source)) return;

        CompiledReplFragment fragment = compileReplSource(source);
        Module& entry = modules_.at(entryModule_);
        size_t oldGlobalCount = entry.globals.size();

        for (const CompiledReplGlobal& compiled : fragment.newGlobals) {
            if (compiled.index != entry.globals.size()) {
                throw std::runtime_error("internal REPL global index mismatch");
            }

            entry.globals.push_back({compiled.name, compiled.type, defaultValue(compiled.type), false});
        }

        entry.functions.push_back(makeRuntimeFunction(fragment.function));
        uint32_t functionIndex = static_cast<uint32_t>(entry.functions.size() - 1);

        try {
            analyzeFunction(entryModule_, functionIndex);
            entry.functions.back().jitEligible = false;
            pushFrame({entryModule_, functionIndex}, {});
            executeFrames();
            entry.functions.pop_back();
        }
        catch (...) {
            frames_.clear();
            entry.functions.pop_back();
            while (entry.globals.size() > oldGlobalCount) entry.globals.pop_back();
            throw;
        }
    }

    std::string debugHeap() const
    {
        std::ostringstream out;
        out << "heap blocks=" << heap_.blockCount() << " used=" << heap_.bytesUsed()
            << " capacity=" << heap_.bytesCapacity() << " strings=" << heap_.stringCount()
            << " arrays=" << heap_.arrayCount() << " instances=" << heap_.instanceCount() << "\r\n";
        return out.str();
    }

    std::string debugFrames() const
    {
        std::ostringstream out;
        out << "frames=" << frames_.size() << "\r\n";

        for (size_t i = 0; i < frames_.size(); ++i) {
            const Frame& frame = frames_[frames_.size() - 1 - i];
            out << '#' << i << ' ' << modules_[frame.moduleIndex].id << "::" << frame.function->name
                << " pc=" << frame.pc << " sp=" << frame.data.sp << "\r\n";
        }

        if (frames_.empty()) out << "(console commands run between VM tasks, so no frame is active here)\r\n";
        return out.str();
    }

    std::string debugModules() const
    {
        std::ostringstream out;

        for (size_t i = 0; i < modules_.size(); ++i) {
            const Module& module = modules_[i];
            const char* state = module.state == ModuleState::NEW ? "new" : (module.state == ModuleState::EVALUATING ? "evaluating" : "evaluated");
            out << '[' << i << "] " << module.id << " state=" << state << " globals=" << module.globals.size()
                << " functions=" << module.functions.size() << " imports=" << module.imports.size()
                << " exports=" << module.exports.size() << "\r\n";

            for (size_t j = 0; j < module.imports.size(); ++j) {
                const ImportBinding& import = module.imports[j];
                out << "  import[" << j << "] " << import.localName << " -> " << import.sourceModule << "::"
                    << import.importedName << " (" << bindingKindName(import.kind) << ")\r\n";
            }
        }

        return out.str();
    }

    std::string debugFunctions() const
    {
        std::ostringstream out;

        for (size_t moduleIndex = 0; moduleIndex < modules_.size(); ++moduleIndex) {
            const Module& module = modules_[moduleIndex];

            for (size_t i = 0; i < module.functions.size(); ++i) {
                const Function& function = module.functions[i];
                out << '[' << moduleIndex << ':' << i << "] " << runtimeTypeName(function.returnType) << ' '
                    << module.id << "::" << function.name << '(';

                for (size_t j = 0; j < function.parameterTypes.size(); ++j) {
                    if (j > 0) out << ", ";
                    out << runtimeTypeName(function.parameterTypes[j]);
                }

                out << ") calls=" << function.callCount << " jit="
                    << (function.jitCode ? "compiled" : (function.jitEligible ? "eligible" : "no")) << "\r\n";
            }
        }

        return out.str();
    }

    std::string debugJit() const
    {
        std::ostringstream out;

        for (size_t moduleIndex = 0; moduleIndex < modules_.size(); ++moduleIndex) {
            const Module& module = modules_[moduleIndex];

            for (size_t i = 0; i < module.functions.size(); ++i) {
                const Function& function = module.functions[i];
                out << '[' << moduleIndex << ':' << i << "] " << module.id << "::" << function.name
                    << " calls=" << function.callCount << " eligible=" << (function.jitEligible ? "yes" : "no")
                    << " compiled=" << (function.jitCode ? "yes" : "no") << "\r\n";
            }
        }

        return out.str();
    }

    std::string debugNatives() const
    {
        std::ostringstream out;
        bool any = false;

        for (size_t moduleIndex = 0; moduleIndex < modules_.size(); ++moduleIndex) {
            const Module& module = modules_[moduleIndex];

            for (size_t i = 0; i < module.natives.size(); ++i) {
                any = true;
                const NativeFunction& native = *module.natives[i];
                out << '[' << moduleIndex << ':' << i << "] " << module.id << "::" << native.name
                    << " -> " << native.libraryName << ':' << native.symbolName
                    << " loaded=" << (native.loaded ? "yes" : "no") << "\r\n";
            }
        }

        return any ? out.str() : "(no native functions)\r\n";
    }

    std::string debugGlobals() const
    {
        std::ostringstream out;
        const Module& entry = modules_.at(entryModule_);

        if (entry.globals.empty() && entry.imports.empty()) return "(no globals/imported globals)\r\n";

        for (size_t i = 0; i < entry.globals.size(); ++i) {
            const GlobalSlot& global = entry.globals[i];
            out << '[' << i << "] " << runtimeTypeName(global.type) << ' ' << global.name << " = ";
            if (global.initialized) out << formatValue(global.value);
            else out << "<uninitialized>";
            out << "\r\n";
        }

        for (size_t i = 0; i < entry.imports.size(); ++i) {
            const ImportBinding& import = entry.imports[i];
            if (import.kind != ModuleBindingKind::GLOBAL) continue;
            const GlobalSlot& global = modules_[import.targetModule].globals[import.targetIndex];
            out << "import[" << i << "] " << import.localName << " -> " << modules_[import.targetModule].id
                << "::" << global.name << " = " << (global.initialized ? formatValue(global.value) : "<uninitialized>") << "\r\n";
        }

        return out.str();
    }

    std::string debugTasks() const
    {
        std::ostringstream out;
        out << "callback_tasks=" << tasks_.size() << " repl_requests=" << replRequests_.size()
            << " active_timers=" << activeTimers_ << " clients=" << consoleClients_.size() << "\r\n";
        return out.str();
    }

    static void allocConsoleBuffer(uv_handle_t*, size_t suggestedSize, uv_buf_t* buffer)
    {
        buffer->base = new char[suggestedSize];
        buffer->len = suggestedSize;
    }

    static void onConsoleWrite(uv_write_t* request, int)
    {
        delete static_cast<ConsoleWrite*>(request->data);
    }

    void sendConsole(ConsoleClient* client, const std::string& text)
    {
        if (!client || client->closed || text.empty()) return;
        auto* write = new ConsoleWrite();
        write->data = text;
        write->request.data = write;
        uv_buf_t buffer = uv_buf_init(write->data.data(), static_cast<unsigned int>(write->data.size()));
        int status = uv_write(&write->request, reinterpret_cast<uv_stream_t*>(&client->handle), &buffer, 1, &VM::onConsoleWrite);
        if (status != 0) delete write;
    }

    void broadcastConsole(const std::string& text)
    {
        for (ConsoleClient* client : consoleClients_) sendConsole(client, text);
    }

    static void onConsoleClientClosed(uv_handle_t* handle)
    {
        auto* client = static_cast<ConsoleClient*>(handle->data);
        if (client && client->vm) client->vm->consoleClients_.erase(client);
        delete client;
    }

    void closeConsoleClient(ConsoleClient* client)
    {
        if (!client || client->closed) return;
        client->closed = true;
        replRequests_.erase(std::remove_if(replRequests_.begin(), replRequests_.end(),
            [client](const ReplRequest& request) { return request.client == client; }), replRequests_.end());

        if (!uv_is_closing(reinterpret_cast<uv_handle_t*>(&client->handle))) {
            uv_close(reinterpret_cast<uv_handle_t*>(&client->handle), &VM::onConsoleClientClosed);
        }
    }

    void acceptConsoleLine(ConsoleClient* client, const std::string& line)
    {
        if (!client || client->closed) return;
        std::string stripped = trim(line);

        if (client->pendingSource.empty() && !stripped.empty() && stripped[0] == ':') {
            replRequests_.push_back({client, stripped});
            return;
        }

        if (!client->pendingSource.empty()) client->pendingSource += '\n';
        client->pendingSource += line;

        if (sourceNeedsContinuation(client->pendingSource)) {
            sendConsole(client, "... ");
            return;
        }

        std::string source = std::move(client->pendingSource);
        client->pendingSource.clear();

        if (trim(source).empty()) {
            sendConsole(client, "> ");
            return;
        }

        replRequests_.push_back({client, std::move(source)});
    }

    static void onConsoleRead(uv_stream_t* stream, ssize_t count, const uv_buf_t* buffer)
    {
        auto* client = static_cast<ConsoleClient*>(stream->data);

        if (count <= 0) {
            delete[] buffer->base;
            if (count < 0 && client && client->vm) client->vm->closeConsoleClient(client);
            return;
        }

        for (ssize_t i = 0; i < count; ++i) {
            unsigned char byte = static_cast<unsigned char>(buffer->base[i]);

            if (client->telnetState == 1) {
                if (byte == 250) client->telnetState = 3;
                else client->telnetState = 2;
                continue;
            }

            if (client->telnetState == 2) {
                client->telnetState = 0;
                continue;
            }

            if (client->telnetState == 3) {
                if (byte == 255) client->telnetState = 4;
                continue;
            }

            if (client->telnetState == 4) {
                client->telnetState = byte == 240 ? 0 : 3;
                continue;
            }

            if (byte == 255) {
                client->telnetState = 1;
                continue;
            }

            char c = static_cast<char>(byte);
            if (c == '\r') continue;

            if (c == '\b' || c == 127) {
                if (!client->input.empty()) client->input.pop_back();
                continue;
            }

            if (c == '\n') {
                client->vm->acceptConsoleLine(client, client->input);
                client->input.clear();
                continue;
            }

            client->input.push_back(c);
        }

        delete[] buffer->base;
    }

    static void onConsoleConnection(uv_stream_t* server, int status)
    {
        if (status < 0) return;
        auto* vm = static_cast<VM*>(server->data);
        auto* client = new ConsoleClient();
        client->vm = vm;

        if (uv_tcp_init(&vm->loop_, &client->handle) != 0) {
            delete client;
            return;
        }

        client->handle.data = client;

        if (uv_accept(server, reinterpret_cast<uv_stream_t*>(&client->handle)) != 0) {
            vm->closeConsoleClient(client);
            return;
        }

        vm->consoleClients_.insert(client);
        uv_read_start(reinterpret_cast<uv_stream_t*>(&client->handle), &VM::allocConsoleBuffer, &VM::onConsoleRead);
        vm->sendConsole(client,
            "SimpleVM remote REPL / debug console\r\n"
            "Type :help for commands. REPL executes in the entry module.\r\n"
            "> ");
    }

    bool handleConsoleCommand(ConsoleClient* client, const std::string& command)
    {
        if (command == ":help") {
            sendConsole(client,
                ":modules     module graph / imports / evaluation state\r\n"
                ":heap        heap allocator/object statistics\r\n"
                ":frames      active VM frames\r\n"
                ":functions   loaded functions and call counts\r\n"
                ":natives     FFI native bindings\r\n"
                ":jit         JIT eligibility/compiled state\r\n"
                ":globals     entry-module globals and imported live bindings\r\n"
                ":tasks       event-loop queues/timers/clients\r\n"
                ":quit        close this console connection\r\n"
                ":shutdown    stop the remote console server\r\n");
            return true;
        }

        if (command == ":modules") sendConsole(client, debugModules());
        else if (command == ":heap") sendConsole(client, debugHeap());
        else if (command == ":frames") sendConsole(client, debugFrames());
        else if (command == ":functions") sendConsole(client, debugFunctions());
        else if (command == ":natives") sendConsole(client, debugNatives());
        else if (command == ":jit") sendConsole(client, debugJit());
        else if (command == ":globals") sendConsole(client, debugGlobals());
        else if (command == ":tasks") sendConsole(client, debugTasks());
        else if (command == ":quit") {
            closeConsoleClient(client);
            return false;
        }
        else if (command == ":shutdown") {
            sendConsole(client, "remote console shutting down\r\n");
            stopRemoteConsole();
            return false;
        }
        else sendConsole(client, "unknown command; use :help\r\n");
        return true;
    }

    void processReplRequests()
    {
        while (!replRequests_.empty()) {
            ReplRequest request = std::move(replRequests_.front());
            replRequests_.pop_front();
            if (!request.client || request.client->closed) continue;
            bool prompt = true;

            try {
                if (!request.source.empty() && request.source[0] == ':') prompt = handleConsoleCommand(request.client, request.source);
                else executeReplSource(request.source);
            }
            catch (const std::exception& e) {
                sendConsole(request.client, std::string("error: ") + e.what() + "\r\n");
            }

            if (prompt && !request.client->closed) sendConsole(request.client, "> ");
        }
    }

    void stopRemoteConsole()
    {
        if (!consoleStarted_) return;
        consoleStarted_ = false;

        if (!uv_is_closing(reinterpret_cast<uv_handle_t*>(&consoleServer_))) {
            uv_close(reinterpret_cast<uv_handle_t*>(&consoleServer_), nullptr);
        }

        std::vector<ConsoleClient*> clients(consoleClients_.begin(), consoleClients_.end());
        for (ConsoleClient* client : clients) closeConsoleClient(client);
    }

    void runEventLoop()
    {
        while (!tasks_.empty() || !replRequests_.empty() || uv_loop_alive(&loop_)) {
            if (tasks_.empty() && replRequests_.empty()) uv_run(&loop_, UV_RUN_ONCE);
            else uv_run(&loop_, UV_RUN_NOWAIT);

            processReplRequests();

            while (!tasks_.empty()) {
                FunctionAddress callback = tasks_.front();
                tasks_.pop_front();
                pushFrame(callback, {});
                executeFrames();
            }
        }
    }

    static void closeWalkHandle(uv_handle_t* handle, void*)
    {
        if (uv_is_closing(handle)) return;
        if (handle->type == UV_TIMER && handle->data) uv_close(handle, &VM::onTimerClosed);
        else uv_close(handle, nullptr);
    }

    void closeEventLoop()
    {
        if (!loopInitialized_) return;
        stopRemoteConsole();
        uv_walk(&loop_, &VM::closeWalkHandle, nullptr);
        uv_run(&loop_, UV_RUN_DEFAULT);
        uv_loop_close(&loop_);
        loopInitialized_ = false;
    }

private:
    static constexpr uint32_t JIT_THRESHOLD = 5;

    VMHeap heap_;
    std::vector<Module> modules_;
    std::unordered_map<std::string, uint32_t> moduleIndices_;
    std::vector<Frame> frames_;
    std::deque<FunctionAddress> tasks_;
    std::deque<ReplRequest> replRequests_;
    JitEngine jit_;
    uv_loop_t loop_{};
    uv_tcp_t consoleServer_{};
    std::unordered_set<ConsoleClient*> consoleClients_;
    std::string consoleAddress_;
    uint32_t entryModule_ = 0;
    uint64_t nextTimerId_ = 1;
    size_t activeTimers_ = 0;
    uint16_t consolePort_ = 0;
    bool loopInitialized_ = false;
    bool consoleStarted_ = false;
    bool jitTrace_ = false;
};

int main(int argc, char* argv[])
{
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " program.bin [--repl port] [--bind address]\n";
        return 1;
    }

    try {
        bool repl = false;
        uint16_t port = 0;
        std::string bindAddress = "127.0.0.1";

        for (int i = 2; i < argc; ++i) {
            std::string option = argv[i];

            if (option == "--repl" && i + 1 < argc) {
                long value = std::stol(argv[++i]);

                if (value <= 0 || value > 65535) {
                    throw std::runtime_error("REPL port must be between 1 and 65535");
                }

                port = static_cast<uint16_t>(value);
                repl = true;
            }
            else if (option == "--bind" && i + 1 < argc) {
                bindAddress = argv[++i];
            }
            else {
                throw std::runtime_error("unknown or incomplete option: " + option);
            }
        }

        if (!repl && bindAddress != "127.0.0.1") {
            throw std::runtime_error("--bind requires --repl");
        }

        VM vm;
        vm.load(argv[1]);

        if (repl) {
            vm.startRemoteConsole(bindAddress, port);
        }

        vm.run();
    }
    catch (const std::exception& e) {
        std::cerr << "vm error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
