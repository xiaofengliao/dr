#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "../bytecode.h"

enum class NativeType : uint8_t {
    INT = 1,
    DOUBLE = 2,
    STRING = 3
};

struct Instruction {
    OpCode opcode;
    int32_t intOperand = 0;
    double doubleOperand = 0.0;
    std::string stringOperand;
};

struct Function {
    std::string name;
    ValueType returnType = ValueType::INT;
    std::vector<ValueType> parameterTypes;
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
    ValueType type = ValueType::INT;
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
    std::vector<ClassLayout> classes;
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

static bool hasIntOperand(OpCode opcode)
{
    switch (opcode) {
    case OpCode::PUSH:
    case OpCode::LOAD:
    case OpCode::STORE:
    case OpCode::TRY_BEGIN:
    case OpCode::JMP:
    case OpCode::JMP_IF_FALSE:
    case OpCode::CALL:
    case OpCode::PUSH_CLASS:
    case OpCode::PUSH_IMPORT:
    case OpCode::CONSTRUCT:
    case OpCode::CHECK_RECEIVER:
    case OpCode::NEW_OBJECT:
    case OpCode::GET_FIELD:
    case OpCode::SET_FIELD:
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
    if (text == "C") return BindingKind::CLASS;
    if (text == "M") return BindingKind::MODULE;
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

        if (word == "class") {
            ClassLayout layout;
            uint32_t count;
            if (currentFunction || !(stream >> std::quoted(layout.name) >> count)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid class declaration");
            }
            for (uint32_t i = 0; i < count; ++i) {
                std::string name, type;
                if (!(stream >> std::quoted(name) >> type)) {
                    throw std::runtime_error("line " + std::to_string(lineNumber) + ": missing class field");
                }
                layout.fields.push_back({parseValueType(type, lineNumber), name, lineNumber});
            }
            currentModule->classes.push_back(std::move(layout));
            continue;
        }

        if (word == "global") {
            if (currentFunction) throw std::runtime_error("line " + std::to_string(lineNumber) + ": global inside function");
            Global global;
            std::string type;

            if (!(stream >> std::quoted(global.name) >> type)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": invalid global declaration");
            }

            global.type = parseValueType(type, lineNumber);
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

            function.returnType = parseValueType(returnType, lineNumber);

            for (uint32_t i = 0; i < parameterCount; ++i) {
                std::string type;

                if (!(stream >> type)) {
                    throw std::runtime_error("line " + std::to_string(lineNumber) + ": missing function parameter type");
                }

                function.parameterTypes.push_back(parseValueType(type, lineNumber));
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

        if (hasStringOperand(instruction.opcode)) {
            if (hasCountAndString(instruction.opcode) && !(stream >> instruction.intOperand)) {
                throw std::runtime_error("line " + std::to_string(lineNumber) + ": missing argument count");
            }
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

static void writeType(std::ofstream& out, const ValueType& type)
{
    writeValue(out, type.kind);
    if (type.kind == ValueType::INSTANCE) writeString(out, type.className);
    if (type.kind == ValueType::ARRAY || type.isMap()) writeType(out, type.elementType());
}

static void writeProgram(const Program& program, const std::string& filename)
{
    std::ofstream out(filename, std::ios::binary);

    if (!out) {
        throw std::runtime_error("cannot create binary file: " + filename);
    }

    bool extended = false;
    bool svm9 = false;
    auto checkType = [&](const ValueType& type) {
        if (type.kind > ValueType::INSTANCE) extended = true;
        if (type.kind > ValueType::OBJECT) svm9 = true;
    };
    bool hasClasses = false;
    for (const Module& module : program.modules) {
        if (!module.classes.empty()) hasClasses = true;
        for (const auto& binding : module.imports) if (binding.kind > BindingKind::GLOBAL) extended = true;
        for (const auto& binding : module.exports) if (binding.kind > BindingKind::GLOBAL) extended = true;
        for (const auto& global : module.globals) checkType(global.type);
        for (const auto& layout : module.classes) {
            for (const auto& field : layout.fields) checkType(field.type);
        }
        for (const auto& function : module.functions) {
            checkType(function.returnType);
            for (const auto& type : function.parameterTypes) checkType(type);
            for (const auto& ins : function.instructions) {
                if (ins.opcode > OpCode::CHECK_RECEIVER) extended = true;
                if (ins.opcode > OpCode::SET_DYNAMIC_INDEX) svm9 = true;
            }
        }
    }
    hasClasses |= extended;
    out.write(svm9 ? "SVM9" : extended ? "SVM8" : hasClasses ? "SVM7" : "SVM6", 4);
    uint32_t moduleCount = static_cast<uint32_t>(program.modules.size());
    writeValue(out, moduleCount);
    writeValue(out, program.entryModule);

    for (const Module& module : program.modules) {
        writeString(out, module.id);
        writeValue(out, module.initFunction);
        writeValue(out, module.mainFunction);

        if (hasClasses) {
            writeValue(out, static_cast<uint32_t>(module.classes.size()));
            for (const ClassLayout& layout : module.classes) {
                writeString(out, layout.name);
                writeValue(out, static_cast<uint32_t>(layout.fields.size()));
                for (const FieldInfo& field : layout.fields) {
                    writeString(out, field.name);
                    writeType(out, field.type);
                }
            }
        }

        uint32_t globalCount = static_cast<uint32_t>(module.globals.size());
        writeValue(out, globalCount);

        for (const Global& global : module.globals) {
            writeString(out, global.name);
            writeType(out, global.type);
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
            writeType(out, function.returnType);
            uint32_t parameterCount = static_cast<uint32_t>(function.parameterTypes.size());
            writeValue(out, parameterCount);

            for (const ValueType& type : function.parameterTypes) {
                writeType(out, type);
            }

            writeValue(out, function.localCount);
            uint32_t instructionCount = static_cast<uint32_t>(function.instructions.size());
            writeValue(out, instructionCount);

            for (const Instruction& instruction : function.instructions) {
                writeValue(out, instruction.opcode);

                if (hasStringOperand(instruction.opcode)) {
                    if (hasCountAndString(instruction.opcode)) writeValue(out, instruction.intOperand);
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
