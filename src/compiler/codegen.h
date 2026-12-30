#pragma once

#include "ast.h"
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct BytecodeInstruction {
    std::string op;
    int32_t intOperand = 0;
    double doubleOperand = 0.0;
    std::string stringOperand;
    bool hasIntOperand = false;
    bool hasDoubleOperand = false;
    bool hasStringOperand = false;
};

struct CompiledFunction {
    std::string name;
    ValueType returnType = ValueType::INT;
    std::vector<ValueType> parameterTypes;
    uint32_t localCount = 0;
    std::vector<BytecodeInstruction> code;
};

struct CompiledNative {
    std::string name;
    std::string library;
    std::string symbol;
    ValueType returnType = ValueType::INT;
    std::vector<ValueType> parameterTypes;
};

struct CompiledGlobal {
    std::string name;
    ValueType type = ValueType::INT;
};

struct CompiledImport {
    std::string localName;
    std::string sourceModule;
    std::string importedName;
    BindingKind kind = BindingKind::FUNCTION;
};

struct CompiledExport {
    std::string name;
    BindingKind kind = BindingKind::FUNCTION;
    uint32_t index = 0;
};

struct CompiledModule {
    std::vector<ClassLayout> classes;
    std::string id;
    uint32_t initFunction = 0;
    int32_t mainFunction = -1;
    std::vector<CompiledGlobal> globals;
    std::vector<CompiledImport> imports;
    std::vector<CompiledExport> exports;
    std::vector<CompiledNative> natives;
    std::vector<CompiledFunction> functions;
};

struct CompiledProgram {
    uint32_t entryModule = 0;
    std::vector<CompiledModule> modules;
};

struct MethodSignature {
    ValueType returnType;
    std::vector<ValueType> parameters;
};

struct ClassInterface {
    ClassLayout layout;
    std::unordered_map<std::string, MethodSignature> methods;
};

struct ImportedSymbolInfo {
    std::string localName;
    std::string sourceModule;
    std::string importedName;
    uint32_t importIndex = 0;
    BindingKind kind = BindingKind::FUNCTION;
    ValueType type = ValueType::INT;
    std::vector<ValueType> parameterTypes;
    std::shared_ptr<ClassInterface> classInfo = nullptr;
};

struct ModuleCompileEnvironment {
    std::vector<ImportedSymbolInfo> imports;
};

struct ReplFunctionSymbol {
    std::string name;
    uint32_t index = 0;
    ValueType returnType = ValueType::INT;
    std::vector<ValueType> parameterTypes;
    bool imported = false;
};

struct ReplNativeSymbol {
    std::string name;
    uint32_t index = 0;
    ValueType returnType = ValueType::INT;
    std::vector<ValueType> parameterTypes;
    bool imported = false;
};

struct ReplGlobalSymbol {
    std::string name;
    uint32_t index = 0;
    ValueType type = ValueType::INT;
    bool imported = false;
};

struct ReplCompileEnvironment {
    std::unordered_map<std::string, std::string> importSources;
    std::vector<ImportedSymbolInfo> references;
    std::vector<ClassLayout> classes;
    std::vector<ReplFunctionSymbol> functions;
    std::vector<ReplNativeSymbol> natives;
    std::vector<ReplGlobalSymbol> globals;
};

struct CompiledReplGlobal {
    std::string name;
    uint32_t index = 0;
    ValueType type = ValueType::INT;
};

struct CompiledReplFragment {
    CompiledFunction function;
    std::vector<CompiledReplGlobal> newGlobals;
};

class CodeGenerator {
public:
    CompiledModule generateModule(const Program& program, const std::string& moduleId, bool entryModule,
        const ModuleCompileEnvironment& environment);
    std::vector<CompiledFunction> generateDynamicClass(const ClassDecl& cls,
        const ReplCompileEnvironment& environment, uint32_t firstIndex);
    CompiledFunction generateDynamicFunction(const FunctionDecl& function, const ReplCompileEnvironment& environment);
    CompiledReplFragment generateReplFragment(const FunctionDecl& function, const ReplCompileEnvironment& environment);
    static void validateClass(const ClassLayout& layout, const std::vector<ClassLayout>& classes,
        const std::unordered_set<std::string>& importedClasses);
    static void writeBytecode(const CompiledProgram& program, const std::string& filename);

private:
    struct FunctionSymbol {
        uint32_t index = 0;
        ValueType returnType = ValueType::INT;
        std::vector<ValueType> parameterTypes;
        bool imported = false;
    };

    struct NativeSymbol {
        uint32_t index = 0;
        ValueType returnType = ValueType::INT;
        std::vector<ValueType> parameterTypes;
        bool imported = false;
    };

    struct LocalSymbol {
        uint32_t index = 0;
        ValueType type = ValueType::INT;
    };

    struct GlobalSymbol {
        uint32_t index = 0;
        ValueType type = ValueType::INT;
        bool imported = false;
    };

    int32_t classIndex(const std::string& name, int line) const;
    void checkType(const ValueType& type, int line, bool exported = false) const;
    ValueType importedType(const ValueType& type, const std::string& source) const;
    void compileArguments(const CallExpr& call, const std::string& name,
        const std::vector<ValueType>& types, size_t offset, const std::string& source = {});
    ValueType compileMemberCall(const CallExpr& call, const ValueType& receiver, bool construct);
    bool dynamicReceiver(const ValueType& type) const;
    const FieldInfo& resolveField(const FieldExpr& field, const ValueType& receiver, int32_t& slot) const;
    void compileDefault(const ValueType& type, int line);
    void registerFunction(const FunctionDecl& function, uint32_t index);
    void registerMethods(const ClassDecl& cls, uint32_t firstIndex);
    ValueType compileFunctionCall(const CallExpr& call, const std::string& name,
        const FunctionSymbol& function, bool hasReceiver);
    void resetState();
    void buildModuleSymbolTables(const Program& program, const ModuleCompileEnvironment& environment, bool entryModule);
    void loadReplEnvironment(const ReplCompileEnvironment& environment);
    CompiledFunction compileFunction(const FunctionDecl& function);
    CompiledFunction compileModuleInit();
    void compileBlock(const BlockStmt& block);
    void compileStatement(const Stmt& statement);
    ValueType compileExpression(const Expr& expression);
    ValueType compileTimer(const CallExpr& call);
    ValueType compileContainerCall(const CallExpr& call, const ValueType& receiver);
    void emitNamed(const std::string& op, size_t count, const std::string& name);
    ValueType coerce(ValueType actual, ValueType expected, int line, const std::string& message);
    uint32_t declareLocal(const std::string& name, ValueType type, int line);
    uint32_t declareReplGlobal(const std::string& name, ValueType type, int line);
    size_t emit(const std::string& op);
    size_t emit(const std::string& op, int32_t operand);
    size_t emitDouble(const std::string& op, double operand);
    size_t emitString(const std::string& op, const std::string& operand);
    static bool isNumeric(ValueType type);
    static bool isFfiType(ValueType type);
    static std::string typeCode(ValueType type);
    static char bindingCode(BindingKind kind);
    static std::runtime_error errorAt(int line, const std::string& message);

private:
    std::unordered_map<std::string, FunctionSymbol> functions_;
    std::unordered_map<std::string, NativeSymbol> natives_;
    std::unordered_map<std::string, LocalSymbol> locals_;
    std::unordered_map<std::string, GlobalSymbol> globals_;
    std::vector<ClassLayout> classes_;
    std::unordered_map<std::string, ImportedSymbolInfo> references_;
    std::unordered_map<std::string, std::string> importSources_;
    std::unordered_set<std::string> importedClasses_;
    std::unordered_set<std::string> exportedClasses_;
    std::vector<const FunctionDecl*> functionOrder_;
    std::vector<const NativeDecl*> nativeOrder_;
    std::vector<const GlobalDecl*> globalOrder_;
    std::vector<CompiledImport> compiledImports_;
    std::vector<BytecodeInstruction> code_;
    std::vector<CompiledReplGlobal> newReplGlobals_;
    const FunctionDecl* currentFunction_ = nullptr;
    uint32_t nextLocal_ = 0;
    uint32_t nextGlobal_ = 0;
    uint32_t blockDepth_ = 0;
    int32_t mainFunction_ = -1;
    bool replMode_ = false;
};
