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
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#if !defined(__x86_64__) && !defined(_M_X64)
#error "This teaching baseline JIT currently targets x86-64 only."
#endif

enum class NativeType : uint8_t {
    INT = 1,
    DOUBLE = 2,
    STRING = 3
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
    FUNCTION = 4,
    MODULE,
    CLASS
};

enum class ObjType : uint8_t {
    STRING = 1,
    ARRAY = 2,
    INSTANCE = 3,
    MAP
};

struct Obj;

struct FunctionAddress {
    uint32_t moduleIndex;
    uint32_t functionIndex;
};

struct ClassAddress {
    uint32_t moduleIndex;
    uint32_t classIndex;
};

struct Value {
    ValueTag tag = ValueTag::INT;

    union {
        int32_t integer;
        double number;
        Obj* object;
        FunctionAddress function;
        ClassAddress cls;
        uint32_t module;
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

    static Value fromModule(uint32_t index)
    {
        Value result;
        result.tag = ValueTag::MODULE;
        result.module = index;
        return result;
    }

    static Value fromClass(ClassAddress address)
    {
        Value result;
        result.tag = ValueTag::CLASS;
        result.cls = address;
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
    bool marked = false;
};

struct ObjString : Obj {
    std::string text;
};

struct ObjContainer : Obj {
    ValueType spec;
    uint32_t owner;
};

struct ObjArray : ObjContainer {
    std::vector<Value> elements;
};

using MapKey = std::variant<int32_t, std::string>;

struct ObjMap : ObjContainer {
    std::map<MapKey, Value> entries;
};

struct ObjInstance : Obj {
    // Store indices because the REPL can append classes and relocate the layout table.
    uint32_t moduleIndex;
    uint32_t classIndex;
    std::vector<Value> fields;
};

class VMHeap {
public:
    void reset()
    {
        strings_.clear();
        instances_.clear();
        arrays_.clear();
        maps_.clear();
        allocated_ = collections_ = reclaimed_ = 0;
        budget_ = minBudget;
    }

    size_t stringCount() const { return strings_.size(); }
    size_t instanceCount() const { return instances_.size(); }
    size_t arrayCount() const { return arrays_.size(); }
    size_t mapCount() const { return maps_.size(); }
    size_t objectCount() const { return stringCount() + instanceCount() + arrayCount() + mapCount(); }
    size_t collections() const { return collections_; }
    size_t reclaimed() const { return reclaimed_; }
    size_t budget() const { return budget_; }
    size_t allocated() const { return allocated_; }
    bool collectionDue() const { return allocated_ >= budget_ || (stress_ && allocated_ != 0); }

    // Estimates include backing storage but exclude allocator and list/tree node overhead.
    size_t estimatedBytes() const
    {
        size_t bytes = 0;
        for (const auto& s : strings_) bytes += sizeof(s) + s.text.size();
        for (const auto& instance : instances_) bytes += sizeof(instance) + instance.fields.capacity() * sizeof(Value);
        for (const auto& array : arrays_) bytes += sizeof(array) + array.elements.capacity() * sizeof(Value);
        for (const auto& map : maps_) {
            bytes += sizeof(map);
            for (const auto& entry : map.entries) bytes += entryBytes(entry.first);
        }
        return bytes;
    }

    ObjString* makeString(std::string_view text)
    {
        auto& s = strings_.emplace_back();
        s.type = ObjType::STRING;
        s.text.assign(text);
        allocated_ += sizeof(s) + text.size();
        return &s;
    }

    ObjInstance* makeInstance(uint32_t moduleIndex, uint32_t classIndex, size_t fieldCount)
    {
        auto& instance = instances_.emplace_back();
        instance.type = ObjType::INSTANCE;
        instance.moduleIndex = moduleIndex;
        instance.classIndex = classIndex;
        instance.fields.resize(fieldCount);
        allocated_ += sizeof(instance) + instance.fields.capacity() * sizeof(Value);
        return &instance;
    }

    ObjContainer* makeContainer(const ValueType& spec, uint32_t owner, std::vector<Value> values = {})
    {
        ObjContainer* container;
        if (spec.isMap()) {
            if (!values.empty()) throw std::runtime_error("map must start empty");
            container = &maps_.emplace_back();
            container->type = ObjType::MAP;
            allocated_ += sizeof(ObjMap);
        } else {
            if (!spec.isArray()) throw std::runtime_error("expected container type");
            auto& array = arrays_.emplace_back();
            array.elements = std::move(values);
            container = &array;
            container->type = ObjType::ARRAY;
            allocated_ += sizeof(array) + array.elements.capacity() * sizeof(Value);
        }
        container->spec = spec;
        container->owner = owner;
        return container;
    }

    void setEntry(ObjMap& map, MapKey key, Value value)
    {
        auto result = map.entries.insert_or_assign(std::move(key), value);
        if (result.second) allocated_ += entryBytes(result.first->first);
    }

    void append(ObjArray& array, Value value)
    {
        auto capacity = array.elements.capacity();
        array.elements.push_back(value);
        allocated_ += (array.elements.capacity() - capacity) * sizeof(Value);
    }

    // Only the VM knows the roots. Heap allocation itself never initiates a collection.
    template<class VisitRoots>
    size_t collect(VisitRoots visitRoots)
    {
        size_t before = objectCount();
        std::vector<Obj*> pending;
        pending.reserve(before);
        auto mark = [&](const Value& value) {
            if (value.tag != ValueTag::OBJECT || !value.object || value.object->marked) return;
            value.object->marked = true;
            pending.push_back(value.object);
        };
        visitRoots(mark);

        // Mark on discovery so cycles terminate and deep chains need no C++ recursion.
        while (!pending.empty()) {
            Obj* object = pending.back();
            pending.pop_back();
            switch (object->type) {
            case ObjType::STRING:
                break;
            case ObjType::INSTANCE:
                for (const auto& field : static_cast<ObjInstance*>(object)->fields) mark(field);
                break;
            case ObjType::ARRAY:
                for (const auto& item : static_cast<ObjArray*>(object)->elements) mark(item);
                break;
            case ObjType::MAP:
                // Keys are owned integers or C++ strings, never dr references.
                for (const auto& entry : static_cast<ObjMap*>(object)->entries) mark(entry.second);
                break;
            }
        }

        auto unreachable = [](Obj& object) {
            if (!object.marked) return true;
            object.marked = false;
            return false;
        };
        strings_.remove_if(unreachable);
        instances_.remove_if(unreachable);
        arrays_.remove_if(unreachable);
        maps_.remove_if(unreachable);

        size_t freed = before - objectCount();
        ++collections_;
        reclaimed_ += freed;
        allocated_ = 0;
        size_t liveBytes = estimatedBytes();
        budget_ = std::max(minBudget, liveBytes);
        if (trace_) {
            std::cerr << "[gc] collection=" << collections_ << " freed=" << freed
                      << " live=" << objectCount() << " bytes=" << liveBytes << " budget=" << budget_ << '\n';
        }
        return freed;
    }

private:
    static size_t entryBytes(const MapKey& key)
    {
        const auto* text = std::get_if<std::string>(&key);
        return sizeof(std::pair<const MapKey, Value>) + (text ? text->size() : 0);
    }

    // Erasing a node destroys its backing storage without moving any survivors.
    std::list<ObjString> strings_;
    std::list<ObjInstance> instances_;
    std::list<ObjArray> arrays_;
    std::list<ObjMap> maps_;
    static constexpr size_t minBudget = 256 * 1024;
    size_t budget_ = minBudget;
    size_t allocated_ = 0;
    size_t collections_ = 0;
    size_t reclaimed_ = 0;
    const bool trace_ = std::getenv("SVM_GC_TRACE") != nullptr;
    const bool stress_ = std::getenv("SVM_GC_STRESS") != nullptr;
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

enum class JitStatus : uint32_t { OK, INT_ZERO, DOUBLE_ZERO };
using JitCode = JitStatus (*)(FrameData*, Value* const*);
struct JitPlan;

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
    std::unique_ptr<JitPlan> jit;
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
    BindingKind kind = BindingKind::FUNCTION;
    uint32_t targetModule = 0;
    uint32_t targetIndex = 0;
    bool linked = false;
};

struct ExportBinding {
    std::string name;
    BindingKind kind = BindingKind::FUNCTION;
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

struct ExceptionHandler {
    size_t target;
    uint32_t depth;
};

struct Frame {
    std::vector<ExceptionHandler> handlers;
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
    if (kind == ValueType::ARRAY || kind == ValueType::INT_MAP || kind == ValueType::STRING_MAP) {
        return ValueType::container(kind, readType(in));
    }
    if (kind < ValueType::INT || kind > ValueType::OBJECT) {
        throw std::runtime_error("invalid bytecode type");
    }
    return kind;
}

#include "jit.h"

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
        jitDisabled_ = std::getenv("SVM_JIT_DISABLE") != nullptr;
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

        bool hasClasses = in && (std::string(magic, 4) == "SVM7" || std::string(magic, 4) == "SVM8" || std::string(magic, 4) == "SVM9");
        if (!in || (!hasClasses && std::string(magic, 4) != "SVM6")) {
            throw std::runtime_error("invalid bytecode file; expected SVM6 through SVM9");
        }

        closeNativeFunctions();
        modules_.clear();
        moduleIndices_.clear();
        frames_.clear();
        cancelAllTimers();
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
                binding.kind = readValue<BindingKind>(in);
                module.imports.push_back(std::move(binding));
            }

            uint32_t exportCount = readValue<uint32_t>(in);
            module.exports.reserve(exportCount);

            for (uint32_t i = 0; i < exportCount; ++i) {
                ExportBinding binding;
                binding.name = readString(in);
                binding.kind = readValue<BindingKind>(in);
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

                    if (hasStringOperand(instruction.opcode)) {
                        if (hasCountAndString(instruction.opcode)) instruction.intOperand = readValue<int32_t>(in);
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
        cancelAllTimers();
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
        std::vector<Value> arguments;
        int32_t id = 0;
        bool repeats = false;
        bool queued = false;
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
        case ValueType::MODULE: return "module";
        case ValueType::CLASS: return "type";
        case ValueType::OBJECT: return "object";
        case ValueType::ARRAY: return runtimeTypeName(type.elementType()) + "[]";
        case ValueType::INT_MAP:
        case ValueType::STRING_MAP:
            return "map<" + runtimeTypeName(type.keyType()) + ", " + runtimeTypeName(type.elementType()) + ">";
        case ValueType::ERROR:
        case ValueType::EMPTY_ARRAY:
        case ValueType::DYNAMIC: break;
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

    static const char* bindingKindName(BindingKind kind)
    {
        switch (kind) {
        case BindingKind::FUNCTION: return "function";
        case BindingKind::NATIVE: return "native";
        case BindingKind::GLOBAL: return "global";
        case BindingKind::CLASS: return "class";
        case BindingKind::MODULE: return "module";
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
            std::unordered_set<std::string> importedClasses;
            for (ImportBinding& import : module.imports) {
                auto source = moduleIndices_.find(import.sourceModule);

                if (source == moduleIndices_.end()) {
                    throw std::runtime_error("module not found while linking: " + import.sourceModule);
                }

                import.targetModule = source->second;
                if (import.kind == BindingKind::MODULE) {
                    import.linked = true;
                    continue;
                }

                const auto& found = resolveExport(source->second, import.importedName);
                if (found.kind != import.kind) {
                    throw std::runtime_error("binding kind mismatch for import '" + import.localName + "'");
                }

                if (import.kind == BindingKind::CLASS) importedClasses.insert(import.localName);
                import.targetIndex = found.index;
                import.linked = true;
            }
            for (const auto& layout : module.classes) {
                CodeGenerator::validateClass(layout, module.classes, importedClasses);
            }
        }
    }

    const ExportBinding& resolveExport(uint32_t moduleIndex, const std::string& name) const
    {
        const Module& module = modules_.at(moduleIndex);
        for (const auto& binding : module.exports) {
            if (binding.name == name) return binding;
        }
        throw std::runtime_error("module '" + module.id + "' does not export '" + name + "'");
    }

    void validateBindingTarget(uint32_t moduleIndex, BindingKind kind, uint32_t index, const std::string& message) const
    {
        const Module& module = modules_.at(moduleIndex);
        bool valid = false;

        if (kind == BindingKind::CLASS) valid = index < module.classes.size();
        else if (kind == BindingKind::FUNCTION) valid = index < module.functions.size();
        else if (kind == BindingKind::NATIVE) valid = index < module.natives.size();
        else if (kind == BindingKind::GLOBAL) valid = index < module.globals.size();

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
        case OpCode::PUSH_IMPORT:
        case OpCode::PUSH_CLASS:
        case OpCode::NEW_OBJECT:
        case OpCode::COLLECT_GARBAGE:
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

        case OpCode::SCHEDULE_TIMEOUT:
        case OpCode::SCHEDULE_INTERVAL:
            return -1 - instruction.intOperand;

        case OpCode::CONTAINER_CALL:
        case OpCode::CONSTRUCT:
        case OpCode::INVOKE:
            return -instruction.intOperand;

        case OpCode::LENGTH:
        case OpCode::CANCEL_TIMER:
        case OpCode::TRY_BEGIN:
        case OpCode::TRY_END:
        case OpCode::GET_MEMBER:
        case OpCode::CHECK_TYPE:
        case OpCode::CHECK_RECEIVER:
        case OpCode::GET_FIELD:
        case OpCode::TO_DOUBLE:
            return 0;

        case OpCode::SET_MEMBER:
        case OpCode::SET_FIELD:
            return -2;

        case OpCode::SET_DYNAMIC_INDEX:
        case OpCode::SET_INDEX:
            return -3;

        case OpCode::NEW_CONTAINER:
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

            if (import.kind == BindingKind::FUNCTION) {
                return 1 - static_cast<int32_t>(target.functions.at(import.targetIndex).parameterCount);
            }

            if (import.kind == BindingKind::NATIVE) {
                return 1 - static_cast<int32_t>(target.natives.at(import.targetIndex)->parameterTypes.size());
            }

            throw std::runtime_error("global import cannot be called");
        }

        case OpCode::THROW:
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

        case OpCode::SCHEDULE_TIMEOUT:
        case OpCode::SCHEDULE_INTERVAL:
        case OpCode::CONTAINER_CALL:
        case OpCode::NEW_CONTAINER:
        case OpCode::CONSTRUCT:
        case OpCode::INVOKE:
            if (instruction.intOperand < 0) invalid("negative argument count");
            break;

        case OpCode::PUSH_IMPORT:
        case OpCode::LOAD_IMPORT_GLOBAL:
        case OpCode::PUSH_IMPORT_FUNCTION:
        case OpCode::CALL_IMPORT:
            if (instruction.intOperand < 0 || static_cast<size_t>(instruction.intOperand) >= module.imports.size()) {
                invalid("import index out of range");
            }
            break;

        case OpCode::TRY_BEGIN:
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

        case OpCode::PUSH_CLASS:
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

            bool needsReceiver = hasCountAndString(instruction.opcode) || instruction.opcode == OpCode::LENGTH ||
                instruction.opcode == OpCode::CANCEL_TIMER || instruction.opcode == OpCode::GET_FIELD || instruction.opcode == OpCode::CHECK_RECEIVER ||
                instruction.opcode == OpCode::CHECK_TYPE || instruction.opcode == OpCode::GET_MEMBER ||
                instruction.opcode == OpCode::CONSTRUCT || instruction.opcode == OpCode::SET_TIMEOUT;
            if (after < 0 || (needsReceiver && after == 0)) {
                throw std::runtime_error("operand stack underflow in bytecode function: " + function.name);
            }

            maxStack = std::max(maxStack, static_cast<uint32_t>(std::max(before, after)));

            if (instruction.opcode == OpCode::TRY_BEGIN) {
                // The catch block starts with the thrown message on the saved stack.
                propagate(static_cast<size_t>(instruction.intOperand), before + 1);
            }
            if (instruction.opcode == OpCode::THROW || instruction.opcode == OpCode::RETURN || instruction.opcode == OpCode::HALT) {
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
        if (!jitDisabled_ && function.name != "__repl__") {
            function.jit = JitPlan::analyze(modules_, moduleIndex, function);
        }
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
        for (;;) {
            try {
                runInstructions();
                return;
            } catch (const std::runtime_error& error) {
                while (!frames_.empty() && frames_.back().handlers.empty()) frames_.pop_back();
                if (frames_.empty()) throw;
                auto& frame = frames_.back();
                auto handler = frame.handlers.back();
                frame.handlers.pop_back();
                frame.pc = handler.target;
                frame.data.sp = handler.depth;
                pushValue(Value::fromObject(heap_.makeString(error.what())));
            }
        }
    }

    size_t collectGarbage()
    {
        return heap_.collect([this](auto mark) {
            for (const auto& module : modules_) {
                for (const auto& global : module.globals) {
                    if (global.initialized) mark(global.value);
                }
            }
            for (const auto& frame : frames_) {
                for (const auto& local : frame.localStorage) mark(local);
                // Popped slots above sp may still contain stale pointers.
                for (uint32_t i = 0; i < frame.data.sp; ++i) mark(frame.data.stack[i]);
            }
            // Queued tasks contain IDs. The active request owns all captured
            // arguments, including an instance method's receiver at index 0.
            for (const auto& timer : timers_) {
                for (const auto& argument : timer.second->arguments) mark(argument);
            }
        });
    }

    void runInstructions()
    {
        while (!frames_.empty()) {
            // No intermediate Value is held exclusively in C++ at this boundary.
            if (heap_.collectionDue()) collectGarbage();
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
                pushValue(newObject({frame.moduleIndex, static_cast<uint32_t>(instruction.intOperand)}));
                break;
            case OpCode::PUSH_CLASS:
                pushValue(Value::fromClass({frame.moduleIndex, static_cast<uint32_t>(instruction.intOperand)}));
                break;
            case OpCode::PUSH_IMPORT: {
                const auto& binding = currentImport(instruction.intOperand);
                if (binding.kind == BindingKind::MODULE) pushValue(Value::fromModule(binding.targetModule));
                else if (binding.kind == BindingKind::CLASS) pushValue(Value::fromClass({binding.targetModule, binding.targetIndex}));
                else throw std::runtime_error("expected module or class import");
                break;
            }
            case OpCode::CHECK_TYPE:
                pushValue(checkedValue(popValue(), parseValueType(instruction.stringOperand), frame.moduleIndex));
                break;
            case OpCode::GET_MEMBER:
                executeMember(instruction.stringOperand, false);
                break;
            case OpCode::SET_MEMBER:
                executeMember(instruction.stringOperand, true);
                break;
            case OpCode::PUSH_NULL:
                pushValue(Value::fromObject(nullptr));
                break;
            case OpCode::CHECK_RECEIVER: {
                Value receiver = popValue();
                auto* instance = asInstance(receiver, "method call");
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
            case OpCode::COLLECT_GARBAGE:
                pushValue(Value::fromInt(static_cast<int32_t>(collectGarbage())));
                break;
            case OpCode::TRY_BEGIN:
                frame.handlers.push_back({static_cast<size_t>(instruction.intOperand), frame.data.sp});
                break;
            case OpCode::TRY_END:
                if (frame.handlers.empty()) throw std::runtime_error("missing exception handler");
                frame.handlers.pop_back();
                break;
            case OpCode::THROW: {
                auto* message = asString(popValue());
                throw std::runtime_error(message->text);
            }
            case OpCode::LENGTH:
                pushValue(containerLength(popValue()));
                break;
            case OpCode::CONTAINER_CALL:
            case OpCode::CONSTRUCT:
            case OpCode::INVOKE:
                executeInvoke(instruction);
                break;
            case OpCode::NEW_CONTAINER:
            case OpCode::NEW_ARRAY:
                executeNewContainer(instruction);
                break;
            case OpCode::GET_INDEX:
                executeGetIndex();
                break;
            case OpCode::SET_DYNAMIC_INDEX:
            case OpCode::SET_INDEX:
                executeSetIndex();
                break;
            case OpCode::PUSH_FUNCTION:
                executePushFunction(instruction.intOperand);
                break;
            case OpCode::PUSH_IMPORT_FUNCTION:
                executePushImportFunction(instruction.intOperand);
                break;
            case OpCode::CANCEL_TIMER:
                pushValue(Value::fromInt(cancelTimer(popInt())));
                break;
            case OpCode::SCHEDULE_TIMEOUT:
            case OpCode::SCHEDULE_INTERVAL:
            case OpCode::SET_TIMEOUT:
                executeSchedule(instruction);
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

        if (import.kind != BindingKind::GLOBAL) {
            throw std::runtime_error("import is not a global binding: " + import.localName);
        }

        loadExportedGlobal(import.targetModule, import.targetIndex);
    }

    void loadExportedGlobal(uint32_t owner, uint32_t index)
    {
        Module& target = modules_.at(owner);
        GlobalSlot& global = target.globals.at(index);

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
            pushValue(Value::fromObject(heap_.makeString(leftString->text + rightString->text)));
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

    void invokeFunction(FunctionAddress address, std::vector<Value> arguments)
    {
        Module& module = modules_.at(address.moduleIndex);
        Function& function = module.functions.at(address.functionIndex);
        ++function.callCount;

        if (function.jit && (function.jit->code || function.callCount >= JIT_THRESHOLD)) {
            auto& plan = *function.jit;
            if (!plan.prepare(modules_, address, arguments, jitSlots_)) {
                ++plan.guardMisses;
                jitSlots_.clear();
                pushFrame(address, arguments);
                return;
            }
            if (!plan.code) {
                try {
                    plan.code = jit_.compile(function);
                    std::vector<JitStep>().swap(plan.steps);
                } catch (const std::runtime_error& error) {
                    if (jitTrace_) std::cerr << "[jit] fallback " << function.name << ": " << error.what() << '\n';
                    function.jit.reset();
                    jitSlots_.clear();
                    pushFrame(address, arguments);
                    return;
                }
                if (jitTrace_) {
                    std::cerr << "[jit] compiled " << module.id << "::" << function.name
                        << " after " << function.callCount << " calls\n";
                }
            }
            executeJitFunction(function, arguments);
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

        if (import.kind == BindingKind::FUNCTION) {
            Function& function = modules_.at(import.targetModule).functions.at(import.targetIndex);
            invokeChecked({import.targetModule, import.targetIndex}, popArguments(function.parameterCount));
            return;
        }

        if (import.kind == BindingKind::NATIVE) {
            executeNative(import.targetModule, import.targetIndex);
            return;
        }

        throw std::runtime_error("global import cannot be called: " + import.localName);
    }

    void executeJitFunction(Function& function, std::vector<Value>& arguments)
    {
        // Compiled leaves cannot allocate dr objects, call back into the VM or
        // reach a GC boundary. Reuse the argument storage and a numeric stack.
        arguments.resize(function.localCount);
        jitStack_.resize(function.maxStack);
        FrameData data{arguments.data(), jitStack_.data(), 0};
        ++function.jit->executions;
        JitStatus result = function.jit->code(&data, jitSlots_.data());
        jitSlots_.clear();
        if (result == JitStatus::INT_ZERO) throw std::runtime_error("integer division by zero");
        if (result == JitStatus::DOUBLE_ZERO) throw std::runtime_error("double division by zero");

        auto expected = function.returnType == ValueType::INT ? ValueTag::INT : ValueTag::DOUBLE;
        if (result != JitStatus::OK || data.sp != 1 || data.stack[0].tag != expected) {
            throw std::runtime_error("JIT function returned invalid value");
        }
        // Top-level timer callbacks discard their result, as in executeReturn().
        if (!frames_.empty()) pushValue(data.stack[0]);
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

        if (value.tag == ValueTag::MODULE) return "<module " + modules_.at(value.module).id + ">";
        if (value.tag == ValueTag::CLASS) {
            const Module& owner = modules_.at(value.cls.moduleIndex);
            return "<class " + owner.id + "::" + owner.classes.at(value.cls.classIndex).name + ">";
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
            return string->text;
        }

        if (object->type == ObjType::MAP) {
            std::string result = "{";
            for (const auto& [key, item] : static_cast<ObjMap*>(object)->entries) {
                if (result.size() > 1) result += ", ";
                result += std::holds_alternative<int32_t>(key) ? std::to_string(std::get<int32_t>(key)) : std::get<std::string>(key);
                result += ": " + formatValue(item);
            }
            return result + "}";
        }
        ObjArray* array = static_cast<ObjArray*>(object);
        std::string result = "[";

        for (size_t i = 0; i < array->elements.size(); ++i) {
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
        auto* instance = asInstance(receiver, "field access");
        if (slot < 0 || static_cast<size_t>(slot) >= layoutOf(*instance).fields.size()) {
            throw std::runtime_error("field index out of range");
        }
        return instance->fields[slot];
    }

    // Resolve a named type in the signature's module, never in the caller's module.
    ClassAddress resolveClass(uint32_t owner, const std::string& name) const
    {
        const auto& module = modules_.at(owner);
        for (uint32_t i = 0; i < module.classes.size(); ++i) {
            if (module.classes[i].name == name) return {owner, i};
        }
        for (const auto& binding : module.imports) {
            if (binding.kind == BindingKind::CLASS && binding.localName == name) {
                return {binding.targetModule, binding.targetIndex};
            }
        }
        throw std::runtime_error("unknown class: " + name);
    }

    Value checkedValue(Value value, const ValueType& type, uint32_t owner) const
    {
        Obj* obj = value.tag == ValueTag::OBJECT ? value.object : nullptr;
        bool isNull = value.tag == ValueTag::OBJECT && !obj;
        switch (type.kind) {
        case ValueType::INT:
            if (value.tag == ValueTag::INT) return value;
            break;
        case ValueType::DOUBLE:
            if (value.tag == ValueTag::INT) return Value::fromDouble(value.integer);
            if (value.tag == ValueTag::DOUBLE) return value;
            break;
        case ValueType::STRING:
            if (obj && obj->type == ObjType::STRING) return value;
            break;
        case ValueType::FUNCTION:
            if (value.tag == ValueTag::FUNCTION) return value;
            break;
        case ValueType::MODULE:
            if (isNull || value.tag == ValueTag::MODULE) return value;
            break;
        case ValueType::CLASS:
            if (isNull || value.tag == ValueTag::CLASS) return value;
            break;
        case ValueType::INSTANCE:
        case ValueType::OBJECT:
            if (isNull) return value;
            if (obj && obj->type == ObjType::INSTANCE) {
                if (type == ValueType::OBJECT) return value;
                auto expected = resolveClass(owner, type.className);
                auto* instance = static_cast<ObjInstance*>(obj);
                if (instance->moduleIndex == expected.moduleIndex && instance->classIndex == expected.classIndex) {
                    return value;
                }
                throw std::runtime_error("class mismatch: expected " + formatValue(Value::fromClass(expected)) +
                    ", got " + formatValue(Value::fromClass({instance->moduleIndex, instance->classIndex})));
            }
            break;
        case ValueType::INT_ARRAY:
        case ValueType::DOUBLE_ARRAY:
        case ValueType::STRING_ARRAY:
        case ValueType::ARRAY:
        case ValueType::INT_MAP:
        case ValueType::STRING_MAP:
            if (obj && (obj->type == ObjType::ARRAY || obj->type == ObjType::MAP)) {
                auto* container = static_cast<ObjContainer*>(obj);
                if (type != container->spec) break;
                if (type.className.empty()) return value;
                auto expected = resolveClass(owner, type.className);
                auto actual = resolveClass(container->owner, container->spec.className);
                if (expected.moduleIndex == actual.moduleIndex && expected.classIndex == actual.classIndex) return value;
            }
            break;
        case ValueType::ERROR:
        case ValueType::EMPTY_ARRAY:
        case ValueType::DYNAMIC: break;
        }
        throw std::runtime_error("type mismatch: expected " + runtimeTypeName(type));
    }

    void checkArguments(FunctionAddress address, std::vector<Value>& args) const
    {
        const auto& fn = modules_.at(address.moduleIndex).functions.at(address.functionIndex);
        if (fn.parameterTypes.size() != args.size()) throw std::runtime_error("wrong argument count for " + fn.name);
        for (size_t i = 0; i < args.size(); ++i) {
            args[i] = checkedValue(args[i], fn.parameterTypes[i], address.moduleIndex);
        }
    }

    void invokeChecked(FunctionAddress address, std::vector<Value> args)
    {
        checkArguments(address, args);
        invokeFunction(address, std::move(args));
    }

    static ObjInstance* asInstance(Value value, const char* operation)
    {
        if (value.tag == ValueTag::OBJECT && !value.object) {
            throw std::runtime_error(std::string(operation) + " on null instance");
        }
        Obj* obj = asObject(value);
        if (obj->type != ObjType::INSTANCE) throw std::runtime_error("expected class instance");
        return static_cast<ObjInstance*>(obj);
    }

    void executeMember(const std::string& name, bool write)
    {
        Value value;
        if (write) value = popValue();
        Value receiver = popValue();
        if (receiver.tag == ValueTag::MODULE) {
            if (write) throw std::runtime_error("module bindings are read-only");
            auto owner = receiver.module;
            const auto& binding = resolveExport(owner, name);
            switch (binding.kind) {
            case BindingKind::CLASS: pushValue(Value::fromClass({owner, binding.index})); return;
            case BindingKind::GLOBAL: loadExportedGlobal(owner, binding.index); return;
            case BindingKind::FUNCTION: pushValue(Value::fromFunction({owner, binding.index})); return;
            default: throw std::runtime_error("native export requires a call: " + name);
            }
        }

        if (isContainer(receiver) && name == "length" && !write) {
            pushValue(containerLength(receiver));
            return;
        }
        auto* instance = asInstance(receiver, "field access");
        const auto& layout = layoutOf(*instance);
        for (size_t i = 0; i < layout.fields.size(); ++i) {
            const auto& field = layout.fields[i];
            if (field.name != name) continue;
            if (write) instance->fields[i] = checkedValue(value, field.type, instance->moduleIndex);
            else pushValue(instance->fields[i]);
            return;
        }
        throw std::runtime_error("unknown field: " + layout.name + "." + name);
    }

    void executeInvoke(const Instruction& instruction)
    {
        auto args = popArguments(instruction.intOperand);
        Value receiver = popValue();
        const auto& name = instruction.stringOperand;
        bool construct = instruction.opcode == OpCode::CONSTRUCT;
        if (!construct && isContainer(receiver)) {
            pushValue(callContainer(*static_cast<ObjContainer*>(receiver.object), name, args));
            return;
        }
        if (!construct && receiver.tag == ValueTag::MODULE) {
            auto owner = receiver.module;
            const auto& binding = resolveExport(owner, name);
            if (binding.kind == BindingKind::FUNCTION) {
                invokeChecked({owner, binding.index}, std::move(args));
                return;
            }
            if (binding.kind == BindingKind::NATIVE) {
                const auto& types = modules_.at(owner).natives.at(binding.index)->parameterTypes;
                if (types.size() != args.size()) throw std::runtime_error("wrong argument count for " + name);
                for (size_t i = 0; i < args.size(); ++i) {
                    pushValue(checkedValue(args[i], nativeValueType(types[i]), owner));
                }
                executeNative(owner, binding.index);
                return;
            }
            throw std::runtime_error("module export is not callable: " + name);
        }

        ClassAddress cls;
        if (construct) {
            if (receiver.tag != ValueTag::CLASS) throw std::runtime_error("new requires a non-null class value");
            cls = receiver.cls;
        } else {
            auto* instance = asInstance(receiver, "method call");
            cls = {instance->moduleIndex, instance->classIndex};
        }

        const auto& owner = modules_.at(cls.moduleIndex);
        const auto& className = owner.classes.at(cls.classIndex).name;
        const auto method = className + "." + (construct ? "<init>" : name);
        for (uint32_t i = 0; i < owner.functions.size(); ++i) {
            if (owner.functions[i].name != method) continue;
            args.insert(args.begin(), construct ? newObject(cls) : receiver);
            invokeChecked({cls.moduleIndex, i}, std::move(args));
            return;
        }
        if (!construct) throw std::runtime_error("unknown method: " + method);
        if (!args.empty()) throw std::runtime_error("default constructor takes no arguments: " + className);
        pushValue(newObject(cls));
    }

    Value newObject(ClassAddress address)
    {
        auto [moduleIndex, classIndex] = address;
        const auto& fields = modules_.at(moduleIndex).classes.at(classIndex).fields;
        ObjInstance* instance = heap_.makeInstance(moduleIndex, classIndex, fields.size());
        for (size_t i = 0; i < fields.size(); ++i) {
            instance->fields[i] = defaultValue(fields[i].type, moduleIndex);
        }
        return Value::fromObject(instance);
    }

    static bool isContainer(Value value)
    {
        return value.tag == ValueTag::OBJECT && value.object &&
            (value.object->type == ObjType::ARRAY || value.object->type == ObjType::MAP);
    }

    static Value containerLength(Value receiver)
    {
        Obj* obj = asObject(receiver);
        if (obj->type == ObjType::ARRAY) return Value::fromInt(static_cast<ObjArray*>(obj)->elements.size());
        if (obj->type == ObjType::MAP) return Value::fromInt(static_cast<ObjMap*>(obj)->entries.size());
        throw std::runtime_error("length requires an array or map");
    }

    void executeNewContainer(const Instruction& ins)
    {
        auto values = popArguments(ins.intOperand);
        uint32_t owner = currentFrame().moduleIndex;
        ValueType spec = ValueType::INT_ARRAY;
        if (ins.opcode == OpCode::NEW_CONTAINER) {
            spec = parseValueType(ins.stringOperand);
            for (auto& item : values) item = checkedValue(item, spec.elementType(), owner);
        } else if (!values.empty()) {
            // Legacy NEW_ARRAY literals already have homogeneous primitive elements.
            if (values.front().tag == ValueTag::DOUBLE) spec = ValueType::DOUBLE_ARRAY;
            if (values.front().tag == ValueTag::OBJECT) spec = ValueType::STRING_ARRAY;
        }
        pushValue(Value::fromObject(heap_.makeContainer(spec, owner, std::move(values))));
    }

    static size_t arrayIndex(Value key, size_t length)
    {
        if (key.tag != ValueTag::INT) throw std::runtime_error("array index must be int");
        if (key.integer < 0 || static_cast<size_t>(key.integer) >= length) {
            throw std::runtime_error("array index out of range");
        }
        return static_cast<size_t>(key.integer);
    }

    static MapKey mapKey(const ObjMap& map, Value key)
    {
        if (map.spec == ValueType::INT_MAP) {
            if (key.tag != ValueTag::INT) throw std::runtime_error("map key must be int");
            return key.integer;
        }
        return asString(key)->text;
    }

    void executeGetIndex()
    {
        Value key = popValue();
        Value receiver = popValue();
        if (asObject(receiver)->type == ObjType::MAP) {
            auto& map = *static_cast<ObjMap*>(receiver.object);
            auto it = map.entries.find(mapKey(map, key));
            if (it == map.entries.end()) throw std::runtime_error("map key not found: " + formatValue(key));
            pushValue(it->second);
        } else {
            const auto& items = asArray(receiver)->elements;
            pushValue(items[arrayIndex(key, items.size())]);
        }
    }

    void executeSetIndex()
    {
        Value value = popValue();
        Value key = popValue();
        Value receiver = popValue();
        if (!isContainer(receiver)) throw std::runtime_error("expected array or map");
        auto& container = *static_cast<ObjContainer*>(receiver.object);
        value = checkedValue(value, container.spec.elementType(), container.owner);
        if (container.type == ObjType::MAP) {
            auto& map = static_cast<ObjMap&>(container);
            heap_.setEntry(map, mapKey(map, key), value);
        } else {
            auto& items = static_cast<ObjArray&>(container).elements;
            items[arrayIndex(key, items.size())] = value;
        }
    }

    Value callContainer(ObjContainer& container, const std::string& name, const std::vector<Value>& args)
    {
        size_t count = (name == "has" || name == "remove" || name == "push") ? 1 : 0;
        if (args.size() != count) throw std::runtime_error("wrong argument count for " + name);
        if (container.type == ObjType::MAP) {
            auto& map = static_cast<ObjMap&>(container);
            if (name == "has") return Value::fromInt(map.entries.count(mapKey(map, args[0])));
            if (name == "remove") return Value::fromInt(map.entries.erase(mapKey(map, args[0])));
            if (name == "clear") {
                auto n = map.entries.size();
                map.entries.clear();
                return Value::fromInt(n);
            }
            if (name == "keys") {
                std::vector<Value> keys;
                keys.reserve(map.entries.size());
                for (const auto& entry : map.entries) {
                    if (const auto* number = std::get_if<int32_t>(&entry.first)) keys.push_back(Value::fromInt(*number));
                    else keys.push_back(Value::fromObject(heap_.makeString(std::get<std::string>(entry.first))));
                }
                auto type = ValueType::container(ValueType::ARRAY, map.spec.keyType());
                return Value::fromObject(heap_.makeContainer(type, map.owner, std::move(keys)));
            }
        } else {
            auto& items = static_cast<ObjArray&>(container).elements;
            if (name == "push") {
                heap_.append(static_cast<ObjArray&>(container),
                    checkedValue(args[0], container.spec.elementType(), container.owner));
                return Value::fromInt(items.size());
            }
            if (name == "pop") {
                if (items.empty()) throw std::runtime_error("pop from empty array");
                Value last = items.back();
                items.pop_back();
                return last;
            }
            if (name == "remove") {
                auto pos = items.begin() + arrayIndex(args[0], items.size());
                Value result = *pos;
                items.erase(pos);
                return result;
            }
            if (name == "clear") {
                auto n = items.size();
                items.clear();
                return Value::fromInt(n);
            }
        }
        throw std::runtime_error("unknown container method: " + name);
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

        if (import.kind != BindingKind::FUNCTION) {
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
                storage[i].string = string->text.c_str();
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

    void executeSchedule(const Instruction& ins)
    {
        bool repeats = ins.opcode == OpCode::SCHEDULE_INTERVAL;
        auto args = popArguments(ins.opcode == OpCode::SET_TIMEOUT ? 0 : ins.intOperand);
        int32_t delay = popInt();
        if (delay < 0 || (repeats && delay == 0)) {
            throw std::runtime_error(repeats ? "interval must be positive" : "setTimeout delay cannot be negative");
        }

        FunctionAddress callback;
        if (ins.stringOperand.empty()) {
            callback = popFunction();
        } else {
            auto receiver = popValue();
            if (receiver.tag == ValueTag::MODULE) {
                auto& binding = resolveExport(receiver.module, ins.stringOperand);
                if (binding.kind != BindingKind::FUNCTION) throw std::runtime_error("expected a callback function");
                callback = {receiver.module, binding.index};
            } else {
                auto* instance = asInstance(receiver, "timer registration");
                const auto& functions = modules_.at(instance->moduleIndex).functions;
                auto method = layoutOf(*instance).name + "." + ins.stringOperand;
                auto found = std::find_if(functions.begin(), functions.end(),
                    [&](const Function& fn) { return fn.name == method; });
                if (found == functions.end()) throw std::runtime_error("unknown callback method: " + method);
                callback = {instance->moduleIndex, static_cast<uint32_t>(found - functions.begin())};
                args.insert(args.begin(), receiver);
            }
        }
        checkArguments(callback, args);
        pushValue(Value::fromInt(scheduleTimer(callback, std::move(args), delay, repeats)));
    }

    int32_t scheduleTimer(FunctionAddress function, std::vector<Value> args, int32_t delay, bool repeats)
    {
        if (nextTimerId_ > std::numeric_limits<int32_t>::max()) throw std::runtime_error("timer IDs exhausted");
        auto* request = new TimerRequest();
        request->vm = this;
        request->function = function;
        request->arguments = std::move(args);
        request->id = static_cast<int32_t>(nextTimerId_++);
        request->repeats = repeats;

        int status = uv_timer_init(&loop_, &request->handle);
        if (status != 0) {
            delete request;
            throw std::runtime_error(std::string("uv_timer_init failed: ") + uv_strerror(status));
        }
        request->handle.data = request;
        uv_update_time(&loop_);
        status = uv_timer_start(&request->handle, &VM::onTimer, delay, repeats ? delay : 0);
        if (status != 0) {
            uv_close(reinterpret_cast<uv_handle_t*>(&request->handle), &VM::onTimerClosed);
            throw std::runtime_error(std::string("uv_timer_start failed: ") + uv_strerror(status));
        }
        timers_[request->id] = request;
        return request->id;
    }

    bool cancelTimer(int32_t id)
    {
        auto it = timers_.find(id);
        if (it == timers_.end()) return false;
        auto* request = it->second;
        timers_.erase(it);
        uv_timer_stop(&request->handle);
        uv_close(reinterpret_cast<uv_handle_t*>(&request->handle), &VM::onTimerClosed);
        return true;
    }

    void cancelAllTimers()
    {
        while (!timers_.empty()) cancelTimer(timers_.begin()->first);
        tasks_.clear();
    }

    static void onTimer(uv_timer_t* handle)
    {
        auto* request = static_cast<TimerRequest*>(handle->data);
        // Queue IDs only. A preceding callback may cancel an already queued timer.
        if (!request->queued) {
            request->queued = true;
            request->vm->tasks_.push_back(request->id);
        }
    }

    void runTimer(int32_t id)
    {
        auto it = timers_.find(id);
        if (it == timers_.end()) return;
        TimerRequest* request = it->second;
        request->queued = false;
        try {
            invokeFunction(request->function, request->arguments);
            if (!request->repeats) cancelTimer(id);
            executeFrames();
        } catch (const std::runtime_error& error) {
            frames_.clear();
            cancelTimer(id);
            std::string message = "timer " + std::to_string(id) + " failed: " + error.what();
            std::cerr << message << '\n';
            broadcastConsole(message + "\r\n");
        }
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

            environment.importSources[import.localName] = import.sourceModule;
            if (import.kind == BindingKind::FUNCTION) {
                const Function& function = target.functions.at(import.targetIndex);
                ReplFunctionSymbol symbol;
                symbol.name = import.localName;
                symbol.index = i;
                symbol.returnType = function.returnType;
                symbol.imported = true;
                symbol.parameterTypes = function.parameterTypes;
                environment.functions.push_back(std::move(symbol));
            }
            else if (import.kind == BindingKind::NATIVE) {
                const NativeFunction& native = *target.natives.at(import.targetIndex);
                ReplNativeSymbol symbol;
                symbol.name = import.localName;
                symbol.index = i;
                symbol.returnType = nativeValueType(native.returnType);
                symbol.imported = true;
                for (NativeType type : native.parameterTypes) symbol.parameterTypes.push_back(nativeValueType(type));
                environment.natives.push_back(std::move(symbol));
            }
            else if (import.kind == BindingKind::CLASS || import.kind == BindingKind::MODULE) {
                ImportedSymbolInfo symbol{import.localName, import.sourceModule, import.importedName,
                    i, import.kind, import.kind == BindingKind::CLASS ? ValueType::CLASS : ValueType::MODULE, {}};
                if (import.kind == BindingKind::CLASS) {
                    symbol.classInfo = std::make_shared<ClassInterface>();
                    symbol.classInfo->layout = target.classes.at(import.targetIndex);
                    for (const auto& method : target.functions) {
                        if (method.name.find(symbol.classInfo->layout.name + ".") == 0) {
                            symbol.classInfo->methods[method.name] = {method.returnType, method.parameterTypes};
                        }
                    }
                }
                environment.references.push_back(std::move(symbol));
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
            if (cls->exported) throw std::runtime_error("REPL dynamic export is not supported");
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

    Value defaultValue(const ValueType& type, uint32_t owner)
    {
        switch (type.kind) {
        case ValueType::DYNAMIC: break;
        case ValueType::CLASS:
        case ValueType::MODULE:
        case ValueType::OBJECT:
        case ValueType::INSTANCE: return Value::fromObject(nullptr);
        case ValueType::INT: return Value::fromInt(0);
        case ValueType::DOUBLE: return Value::fromDouble(0.0);
        case ValueType::STRING: return Value::fromObject(heap_.makeString(""));
        case ValueType::INT_ARRAY:
        case ValueType::DOUBLE_ARRAY:
        case ValueType::ARRAY:
        case ValueType::INT_MAP:
        case ValueType::STRING_MAP:
        case ValueType::STRING_ARRAY:
            return Value::fromObject(heap_.makeContainer(type, owner));
        case ValueType::EMPTY_ARRAY:
        case ValueType::ERROR: break;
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

            // STORE_GLOBAL initializes the slot once, including fresh containers.
            entry.globals.push_back({compiled.name, compiled.type, Value{}, false});
        }

        entry.functions.push_back(makeRuntimeFunction(fragment.function));
        uint32_t functionIndex = static_cast<uint32_t>(entry.functions.size() - 1);

        try {
            analyzeFunction(entryModule_, functionIndex);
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
        out << "heap objects=" << heap_.objectCount() << " estimated_bytes=" << heap_.estimatedBytes()
            << " strings=" << heap_.stringCount() << " arrays=" << heap_.arrayCount()
            << " maps=" << heap_.mapCount() << " instances=" << heap_.instanceCount()
            << " collections=" << heap_.collections() << " reclaimed=" << heap_.reclaimed()
            << " allocated_since_gc=" << heap_.allocated() << " budget=" << heap_.budget() << "\r\n";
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
                    << (function.jit && function.jit->code ? "compiled" : (function.jit ? "eligible" : "no")) << "\r\n";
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
                    << " calls=" << function.callCount << " eligible=" << (function.jit ? "yes" : "no")
                    << " compiled=" << (function.jit && function.jit->code ? "yes" : "no")
                    << " native_runs=" << (function.jit ? function.jit->executions : 0)
                    << " guard_misses=" << (function.jit ? function.jit->guardMisses : 0) << "\r\n";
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
            if (import.kind == BindingKind::CLASS || import.kind == BindingKind::MODULE) {
                Value ref = import.kind == BindingKind::MODULE ? Value::fromModule(import.targetModule)
                    : Value::fromClass({import.targetModule, import.targetIndex});
                out << "import[" << i << "] " << import.localName << " = " << formatValue(ref) << "\r\n";
                continue;
            }
            if (import.kind != BindingKind::GLOBAL) continue;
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
            << " active_timers=" << timers_.size() << " clients=" << consoleClients_.size() << "\r\n";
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
                ":heap        object counts and collection statistics\r\n"
                ":gc          collect unreachable objects and show statistics\r\n"
                ":frames      active VM frames\r\n"
                ":functions   loaded functions and call counts\r\n"
                ":natives     FFI native bindings\r\n"
                ":jit         compilation, native runs and guard misses\r\n"
                ":globals     entry-module globals and imported live bindings\r\n"
                ":tasks       event-loop queues/timers/clients\r\n"
                ":quit        close this console connection\r\n"
                ":shutdown    stop the remote console server\r\n");
            return true;
        }

        if (command == ":modules") sendConsole(client, debugModules());
        else if (command == ":heap") sendConsole(client, debugHeap());
        else if (command == ":gc") {
            size_t freed = collectGarbage();
            sendConsole(client, "freed=" + std::to_string(freed) + "\r\n" + debugHeap());
        }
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
            cancelAllTimers();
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
                int32_t id = tasks_.front();
                tasks_.pop_front();
                runTimer(id);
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
        cancelAllTimers();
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
    std::deque<int32_t> tasks_;
    std::unordered_map<int32_t, TimerRequest*> timers_;
    std::deque<ReplRequest> replRequests_;
    JitEngine jit_;
    std::vector<Value*> jitSlots_;
    std::vector<Value> jitStack_;
    bool jitDisabled_ = false;
    uv_loop_t loop_{};
    uv_tcp_t consoleServer_{};
    std::unordered_set<ConsoleClient*> consoleClients_;
    std::string consoleAddress_;
    uint32_t entryModule_ = 0;
    uint64_t nextTimerId_ = 1;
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
