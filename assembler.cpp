#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

enum class OpCode : uint8_t {
    PUSH = 1,
    PUSH_STRING,
    LOAD,
    STORE,
    ADD,
    SUB,
    GT,
    JMP,
    JMP_IF_FALSE,
    CALL,
    RETURN,
    PRINT,
    HALT,
    NEW_ARRAY,
    GET_INDEX,
    SET_INDEX,
    PUSH_FUNCTION,
    CALL_NATIVE,
    SET_TIMEOUT,
    POP,
    LOAD_GLOBAL,
    STORE_GLOBAL,
    PUSH_DOUBLE,
    MUL,
    DIV,
    TO_DOUBLE,
    CALL_IMPORT,
    LOAD_IMPORT_GLOBAL,
    PUSH_IMPORT_FUNCTION
};

enum class NativeType : uint8_t {
    INT = 1,
    DOUBLE = 2,
    STRING = 3
};

enum class RuntimeType : uint8_t {
    INT = 1,
    DOUBLE = 2,
    STRING = 3,
    INT_ARRAY = 4,
    DOUBLE_ARRAY = 5,
    STRING_ARRAY = 6,
    FUNCTION = 7
};

enum class BindingKind : uint8_t {
    FUNCTION = 1,
    NATIVE = 2,
    GLOBAL = 3
};

struct Instruction {
    OpCode opcode;
    int32_t intOperand = 0;
    double doubleOperand = 0.0;
    std::string stringOperand;
};

struct Function {
    std::string name;
    RuntimeType returnType = RuntimeType::INT;
    std::vector<RuntimeType> parameterTypes;
    uint32_t localCount = 0;
    std::vector<Instruction> instructions;
};

struct NativeFunction {
    std::string name;
    std::string library;
    std::string symbol;
    NativeType returnType = NativeType::INT;
    std::vector<NativeType> parameterTypes;
};

struct Global {
    std::string name;
    RuntimeType type = RuntimeType::INT;
};

struct ImportEntry {
    std::string localName;
    std::string sourceModule;
    std::string importedName;
    BindingKind kind = BindingKind::FUNCTION;
};

struct ExportEntry {
    std::string name;
    BindingKind kind = BindingKind::FUNCTION;
    uint32_t index = 0;
};

struct Module {
    std::string id;
    uint32_t initFunction = 0;
    int32_t mainFunction = -1;
    std::vector<Global> globals;
    std::vector<ImportEntry> imports;
    std::vector<ExportEntry> exports;
    std::vector<NativeFunction> natives;
    std::vector<Function> functions;
};

struct Program {
    uint32_t entryModule = 0;
    std::vector<Module> modules;
};

static OpCode parseOpcode(const std::string& name)
{
    if (name == "PUSH") return OpCode::PUSH;
    if (name == "PUSH_STRING") return OpCode::PUSH_STRING;
    if (name == "LOAD") return OpCode::LOAD;
    if (name == "STORE") return OpCode::STORE;
    if (name == "ADD") return OpCode::ADD;
    if (name == "SUB") return OpCode::SUB;
    if (name == "GT") return OpCode::GT;
    if (name == "JMP") return OpCode::JMP;
    if (name == "JMP_IF_FALSE") return OpCode::JMP_IF_FALSE;
    if (name == "CALL") return OpCode::CALL;
    if (name == "RETURN") return OpCode::RETURN;
    if (name == "PRINT") return OpCode::PRINT;
    if (name == "HALT") return OpCode::HALT;
    if (name == "NEW_ARRAY") return OpCode::NEW_ARRAY;
    if (name == "GET_INDEX") return OpCode::GET_INDEX;
    if (name == "SET_INDEX") return OpCode::SET_INDEX;
    if (name == "PUSH_FUNCTION") return OpCode::PUSH_FUNCTION;
    if (name == "CALL_NATIVE") return OpCode::CALL_NATIVE;
    if (name == "SET_TIMEOUT") return OpCode::SET_TIMEOUT;
    if (name == "POP") return OpCode::POP;
    if (name == "LOAD_GLOBAL") return OpCode::LOAD_GLOBAL;
    if (name == "STORE_GLOBAL") return OpCode::STORE_GLOBAL;
    if (name == "PUSH_DOUBLE") return OpCode::PUSH_DOUBLE;
    if (name == "MUL") return OpCode::MUL;
    if (name == "DIV") return OpCode::DIV;
    if (name == "TO_DOUBLE") return OpCode::TO_DOUBLE;
    if (name == "CALL_IMPORT") return OpCode::CALL_IMPORT;
    if (name == "LOAD_IMPORT_GLOBAL") return OpCode::LOAD_IMPORT_GLOBAL;
    if (name == "PUSH_IMPORT_FUNCTION") return OpCode::PUSH_IMPORT_FUNCTION;
    throw std::runtime_error("unknown opcode: " + name);
}

static bool hasIntOperand(OpCode opcode)
{
    switch (opcode) {
    case OpCode::PUSH:
    case OpCode::LOAD:
    case OpCode::STORE:
    case OpCode::JMP:
    case OpCode::JMP_IF_FALSE:
    case OpCode::CALL:
    case OpCode::NEW_ARRAY:
    case OpCode::PUSH_FUNCTION:
    case OpCode::CALL_NATIVE:
    case OpCode::LOAD_GLOBAL:
    case OpCode::STORE_GLOBAL:
    case OpCode::CALL_IMPORT:
    case OpCode::LOAD_IMPORT_GLOBAL:
    case OpCode::PUSH_IMPORT_FUNCTION:
        return true;
    default:
        return false;
    }
}

static RuntimeType parseRuntimeType(const std::string& text, int line)
{
    if (text == "I") return RuntimeType::INT;
    if (text == "D") return RuntimeType::DOUBLE;
    if (text == "S") return RuntimeType::STRING;
    if (text == "IA") return RuntimeType::INT_ARRAY;
    if (text == "DA") return RuntimeType::DOUBLE_ARRAY;
    if (text == "SA") return RuntimeType::STRING_ARRAY;
    if (text == "F") return RuntimeType::FUNCTION;
    throw std::runtime_error("line " + std::to_string(line) + ": invalid runtime type: " + text);
}

static NativeType parseNativeType(const std::string& text, int line)
{
    if (text == "I") return NativeType::INT;
    if (text == "D") return NativeType::DOUBLE;
    if (text == "S") return NativeType::STRING;
    throw std::runtime_error("line " + std::to_string(line) + ": invalid native type: " + text);
}

static BindingKind parseBindingKind(const std::string& text, int line)
{
    if (text == "F") return BindingKind::FUNCTION;
    if (text == "N") return BindingKind::NATIVE;
    if (text == "G") return BindingKind::GLOBAL;
    throw std::runtime_error("line " + std::to_string(line) + ": invalid binding kind: " + text);
}

static Program parseProgram(const std::string& filename)
{
    std::ifstream in(filename);

    if (!in) {
        throw std::runtime_error("cannot open bytecode file: " + filename);
    }

    Program program;
    Module* currentModule = nullptr;
    Function* currentFunction = nullptr;
    std::string line;
    int lineNumber = 0;
    bool hasEntry = false;

    while (std::getline(in, line)) {
        ++lineNumber;
        std::istringstream stream(line);
        std::string word;

        if (!(stream >> word)) {
            continue;
        }

        if (word == "entry_module") {
            if (currentModule || currentFunction) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": entry_module in module/function");
            }

            if (!(stream >> program.entryModule)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid entry_module");
            }

            hasEntry = true;
            continue;
        }

        if (word == "module") {
            if (currentModule || currentFunction) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": nested module");
            }

            Module module;

            if (!(stream >> std::quoted(module.id) >> module.initFunction >> module.mainFunction)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid module declaration");
            }

            program.modules.push_back(std::move(module));
            currentModule = &program.modules.back();
            continue;
        }

        if (word == "end_module") {
            if (!currentModule || currentFunction) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid end_module");
            }

            currentModule = nullptr;
            continue;
        }

        if (!currentModule) {
            throw std::runtime_error("line " + std::to_string(lineNumber) + ": declaration outside module: " + word);
        }

        if (word == "global") {
            if (currentFunction) throw std::runtime_error("line " + std::to_string(lineNumber) + ": global inside function");
            Global global;
            std::string type;

            if (!(stream >> std::quoted(global.name) >> type)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid global declaration");
            }

            global.type = parseRuntimeType(type, lineNumber);
            currentModule->globals.push_back(std::move(global));
            continue;
        }

        if (word == "import") {
            if (currentFunction) throw std::runtime_error("line " + std::to_string(lineNumber) + ": import inside function");
            ImportEntry import;
            std::string kind;

            if (!(stream >> std::quoted(import.localName) >> std::quoted(import.sourceModule)
                >> std::quoted(import.importedName) >> kind)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid import declaration");
            }

            import.kind = parseBindingKind(kind, lineNumber);
            currentModule->imports.push_back(std::move(import));
            continue;
        }

        if (word == "export") {
            if (currentFunction) throw std::runtime_error("line " + std::to_string(lineNumber) + ": export inside function");
            ExportEntry exportEntry;
            std::string kind;

            if (!(stream >> std::quoted(exportEntry.name) >> kind >> exportEntry.index)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid export declaration");
            }

            exportEntry.kind = parseBindingKind(kind, lineNumber);
            currentModule->exports.push_back(std::move(exportEntry));
            continue;
        }

        if (word == "native") {
            if (currentFunction) throw std::runtime_error("line " + std::to_string(lineNumber) + ": native inside function");
            NativeFunction native;
            std::string returnType;
            uint32_t parameterCount = 0;

            if (!(stream >> std::quoted(native.name) >> std::quoted(native.library) >> std::quoted(native.symbol)
                >> returnType >> parameterCount)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid native declaration");
            }

            native.returnType = parseNativeType(returnType, lineNumber);

            for (uint32_t i = 0; i < parameterCount; ++i) {
                std::string type;

                if (!(stream >> type)) {
                    throw std::runtime_error("line " + std::to_string(lineNumber) + ": missing native parameter type");
                }

                native.parameterTypes.push_back(parseNativeType(type, lineNumber));
            }

            currentModule->natives.push_back(std::move(native));
            continue;
        }

        if (word == "function") {
            if (currentFunction) throw std::runtime_error("line " + std::to_string(lineNumber) + ": nested function");
            Function function;
            std::string returnType;
            uint32_t parameterCount = 0;

            if (!(stream >> std::quoted(function.name) >> returnType >> parameterCount >> function.localCount)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid function declaration");
            }

            function.returnType = parseRuntimeType(returnType, lineNumber);

            for (uint32_t i = 0; i < parameterCount; ++i) {
                std::string type;

                if (!(stream >> type)) {
                    throw std::runtime_error("line " + std::to_string(lineNumber) + ": missing function parameter type");
                }

                function.parameterTypes.push_back(parseRuntimeType(type, lineNumber));
            }

            currentModule->functions.push_back(std::move(function));
            currentFunction = &currentModule->functions.back();
            continue;
        }

        if (word == "end") {
            if (!currentFunction) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": end outside function");
            }

            currentFunction = nullptr;
            continue;
        }

        if (!currentFunction) {
            throw std::runtime_error("line " + std::to_string(lineNumber) + ": instruction outside function: " + word);
        }

        Instruction instruction;
        instruction.opcode = parseOpcode(word);

        if (instruction.opcode == OpCode::PUSH_STRING) {
            if (!(stream >> std::quoted(instruction.stringOperand))) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid string operand");
            }
        }
        else if (instruction.opcode == OpCode::PUSH_DOUBLE) {
            if (!(stream >> instruction.doubleOperand)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid double operand");
            }
        }
        else if (hasIntOperand(instruction.opcode)) {
            if (!(stream >> instruction.intOperand)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": missing integer operand for " + word);
            }
        }

        currentFunction->instructions.push_back(std::move(instruction));
    }

    if (currentFunction || currentModule) {
        throw std::runtime_error("unterminated function or module");
    }

    if (!hasEntry || program.entryModule >= program.modules.size()) {
        throw std::runtime_error("invalid or missing entry module");
    }

    return program;
}

template <typename T>
static void writeValue(std::ofstream& out, const T& value)
{
    out.write(reinterpret_cast<const char*>(&value), sizeof(value));

    if (!out) {
        throw std::runtime_error("failed to write binary file");
    }
}

static void writeString(std::ofstream& out, const std::string& value)
{
    uint32_t length = static_cast<uint32_t>(value.size());
    writeValue(out, length);

    if (length > 0) {
        out.write(value.data(), length);

        if (!out) {
            throw std::runtime_error("failed to write string");
        }
    }
}

static void writeProgram(const Program& program, const std::string& filename)
{
    std::ofstream out(filename, std::ios::binary);

    if (!out) {
        throw std::runtime_error("cannot create binary file: " + filename);
    }

    out.write("SVM6", 4);
    uint32_t moduleCount = static_cast<uint32_t>(program.modules.size());
    writeValue(out, moduleCount);
    writeValue(out, program.entryModule);

    for (const Module& module : program.modules) {
        writeString(out, module.id);
        writeValue(out, module.initFunction);
        writeValue(out, module.mainFunction);

        uint32_t globalCount = static_cast<uint32_t>(module.globals.size());
        writeValue(out, globalCount);

        for (const Global& global : module.globals) {
            writeString(out, global.name);
            writeValue(out, global.type);
        }

        uint32_t importCount = static_cast<uint32_t>(module.imports.size());
        writeValue(out, importCount);

        for (const ImportEntry& import : module.imports) {
            writeString(out, import.localName);
            writeString(out, import.sourceModule);
            writeString(out, import.importedName);
            writeValue(out, import.kind);
        }

        uint32_t exportCount = static_cast<uint32_t>(module.exports.size());
        writeValue(out, exportCount);

        for (const ExportEntry& exportEntry : module.exports) {
            writeString(out, exportEntry.name);
            writeValue(out, exportEntry.kind);
            writeValue(out, exportEntry.index);
        }

        uint32_t nativeCount = static_cast<uint32_t>(module.natives.size());
        writeValue(out, nativeCount);

        for (const NativeFunction& native : module.natives) {
            writeString(out, native.name);
            writeString(out, native.library);
            writeString(out, native.symbol);
            writeValue(out, native.returnType);
            uint32_t parameterCount = static_cast<uint32_t>(native.parameterTypes.size());
            writeValue(out, parameterCount);

            for (NativeType type : native.parameterTypes) {
                writeValue(out, type);
            }
        }

        uint32_t functionCount = static_cast<uint32_t>(module.functions.size());
        writeValue(out, functionCount);

        for (const Function& function : module.functions) {
            writeString(out, function.name);
            writeValue(out, function.returnType);
            uint32_t parameterCount = static_cast<uint32_t>(function.parameterTypes.size());
            writeValue(out, parameterCount);

            for (RuntimeType type : function.parameterTypes) {
                writeValue(out, type);
            }

            writeValue(out, function.localCount);
            uint32_t instructionCount = static_cast<uint32_t>(function.instructions.size());
            writeValue(out, instructionCount);

            for (const Instruction& instruction : function.instructions) {
                writeValue(out, instruction.opcode);

                if (instruction.opcode == OpCode::PUSH_STRING) {
                    writeString(out, instruction.stringOperand);
                }
                else if (instruction.opcode == OpCode::PUSH_DOUBLE) {
                    writeValue(out, instruction.doubleOperand);
                }
                else {
                    writeValue(out, instruction.intOperand);
                }
            }
        }
    }
}

int main(int argc, char* argv[])
{
    if (argc != 3) {
        std::cerr << "usage: " << argv[0] << " input.bytecode output.bin\n";
        return 1;
    }

    try {
        Program program = parseProgram(argv[1]);
        writeProgram(program, argv[2]);
        std::cout << "generated " << argv[2] << '\n';
    }
    catch (const std::exception& e) {
        std::cerr << "assembler error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
