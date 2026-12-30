#include "codegen.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <limits>
#include <unordered_set>

CompiledModule CodeGenerator::generateModule(const Program& program, const std::string& moduleId, bool entryModule,
    const ModuleCompileEnvironment& environment)
{
    resetState();
    buildModuleSymbolTables(program, environment, entryModule);

    CompiledModule result;
    result.classes = classes_;
    result.id = moduleId;
    result.mainFunction = mainFunction_;
    result.imports = compiledImports_;

    for (const GlobalDecl* global : globalOrder_) {
        result.globals.push_back({global->name, global->type});
    }

    for (const NativeDecl* native : nativeOrder_) {
        CompiledNative compiled;
        compiled.name = native->name;
        compiled.library = native->library;
        compiled.symbol = native->symbol;
        compiled.returnType = native->returnType;

        for (const Parameter& parameter : native->parameters) {
            compiled.parameterTypes.push_back(parameter.type);
        }

        result.natives.push_back(std::move(compiled));
    }

    for (const FunctionDecl* function : functionOrder_) {
        result.functions.push_back(compileFunction(*function));
    }

    result.initFunction = static_cast<uint32_t>(result.functions.size());
    result.functions.push_back(compileModuleInit());

    for (const auto& declaration : program.declarations) {
        if (!declaration->exported) {
            continue;
        }

        if (const auto* cls = dynamic_cast<const ClassDecl*>(declaration.get())) {
            const auto& name = cls->layout.name;
            result.exports.push_back({name, BindingKind::CLASS, static_cast<uint32_t>(classIndex(name, cls->line))});
            continue;
        }

        if (const auto* function = dynamic_cast<const FunctionDecl*>(declaration.get())) {
            result.exports.push_back({function->name, BindingKind::FUNCTION, functions_.at(function->name).index});
            continue;
        }

        if (const auto* native = dynamic_cast<const NativeDecl*>(declaration.get())) {
            result.exports.push_back({native->name, BindingKind::NATIVE, natives_.at(native->name).index});
            continue;
        }

        if (const auto* global = dynamic_cast<const GlobalDecl*>(declaration.get())) {
            result.exports.push_back({global->name, BindingKind::GLOBAL, globals_.at(global->name).index});
            continue;
        }
    }

    return result;
}

std::vector<CompiledFunction> CodeGenerator::generateDynamicClass(const ClassDecl& cls,
    const ReplCompileEnvironment& environment, uint32_t firstIndex)
{
    resetState();
    loadReplEnvironment(environment);
    validateClass(cls.layout, classes_, importedClasses_);
    classes_.push_back(cls.layout);
    registerMethods(cls, firstIndex);
    std::vector<CompiledFunction> result;
    for (const auto& method : cls.methods) result.push_back(compileFunction(*method));
    return result;
}

CompiledFunction CodeGenerator::generateDynamicFunction(const FunctionDecl& function, const ReplCompileEnvironment& environment)
{
    resetState();
    loadReplEnvironment(environment);
    return compileFunction(function);
}

CompiledReplFragment CodeGenerator::generateReplFragment(const FunctionDecl& function, const ReplCompileEnvironment& environment)
{
    resetState();
    replMode_ = true;
    loadReplEnvironment(environment);

    CompiledReplFragment result;
    result.function = compileFunction(function);
    result.newGlobals = std::move(newReplGlobals_);
    return result;
}

void CodeGenerator::resetState()
{
    classes_.clear();
    references_.clear();
    importSources_.clear();
    importedClasses_.clear();
    exportedClasses_.clear();
    functions_.clear();
    natives_.clear();
    locals_.clear();
    globals_.clear();
    functionOrder_.clear();
    nativeOrder_.clear();
    globalOrder_.clear();
    compiledImports_.clear();
    code_.clear();
    newReplGlobals_.clear();
    currentFunction_ = nullptr;
    nextLocal_ = 0;
    nextGlobal_ = 0;
    blockDepth_ = 0;
    mainFunction_ = -1;
    replMode_ = false;
}

void CodeGenerator::validateClass(const ClassLayout& layout, const std::vector<ClassLayout>& classes,
    const std::unordered_set<std::string>& importedClasses)
{
    std::unordered_set<std::string> fields;
    for (const FieldInfo& field : layout.fields) {
        if (!fields.insert(field.name).second) {
            throw errorAt(field.line, "duplicate field: " + layout.name + "." + field.name);
        }
        auto type = field.type.isContainer() ? field.type.elementType() : field.type;
        if (type == ValueType::FUNCTION) throw errorAt(field.line, "function fields are not supported");
        if (type == ValueType::INSTANCE && type.className != layout.name && !importedClasses.count(type.className) &&
            std::none_of(classes.begin(), classes.end(), [&](const ClassLayout& c) { return c.name == type.className; })) {
            throw errorAt(field.line, "unknown class: " + type.className);
        }
    }
}

int32_t CodeGenerator::classIndex(const std::string& name, int line) const
{
    for (size_t i = 0; i < classes_.size(); ++i) {
        if (classes_[i].name == name) return static_cast<int32_t>(i);
    }
    throw errorAt(line, "unknown class: " + name);
}

void CodeGenerator::checkType(const ValueType& type, int line, bool exported) const
{
    if (type.isContainer()) return checkType(type.elementType(), line, exported);
    if (type.kind != ValueType::INSTANCE) return;
    if (importedClasses_.count(type.className)) return;
    classIndex(type.className, line);
    if (exported && !exportedClasses_.count(type.className)) throw errorAt(line, "cannot export module-local type: " + type.className);
}

bool CodeGenerator::dynamicReceiver(const ValueType& type) const
{
    return type == ValueType::DYNAMIC || type == ValueType::OBJECT || type == ValueType::MODULE;
}

const FieldInfo& CodeGenerator::resolveField(const FieldExpr& field, const ValueType& receiver, int32_t& slot) const
{
    if (receiver.kind != ValueType::INSTANCE) {
        throw errorAt(field.line, "field access requires a class instance");
    }
    const auto& fields = importedClasses_.count(receiver.className)
        ? references_.at(receiver.className).classInfo->layout.fields
        : classes_[classIndex(receiver.className, field.line)].fields;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (fields[i].name == field.name) {
            slot = static_cast<int32_t>(i);
            return fields[i];
        }
    }
    throw errorAt(field.line, "unknown field: " + receiver.className + "." + field.name);
}

void CodeGenerator::registerFunction(const FunctionDecl& function, uint32_t index)
{
    FunctionSymbol symbol;
    symbol.index = index;
    symbol.returnType = function.returnType;
    for (const Parameter& parameter : function.parameters) {
        symbol.parameterTypes.push_back(parameter.type);
    }
    functions_.emplace(function.name, std::move(symbol));
    functionOrder_.push_back(&function);
}

void CodeGenerator::registerMethods(const ClassDecl& cls, uint32_t firstIndex)
{
    const std::string& owner = cls.layout.name;
    std::unordered_set<std::string> names;
    for (const auto& field : cls.layout.fields) names.insert(owner + "." + field.name);
    for (const auto& method : cls.methods) {
        if (method->constructor && method->returnType.className != owner) {
            throw errorAt(method->line, "constructor name must match class " + owner);
        }
        if (method->name == owner + "." + owner) {
            throw errorAt(method->line, "constructor cannot declare a return type");
        }
        if (!names.insert(method->name).second) {
            throw errorAt(method->line, method->constructor ? "duplicate constructor: " + owner
                                                           : "duplicate member: " + method->name);
        }
        registerFunction(*method, firstIndex++);
    }
}

void CodeGenerator::buildModuleSymbolTables(const Program& program, const ModuleCompileEnvironment& environment, bool entryModule)
{
    std::unordered_set<std::string> names;

    // Collect all names first so fields may refer to later or recursive declarations.
    for (const auto& declaration : program.declarations) {
        if (const auto* cls = dynamic_cast<const ClassDecl*>(declaration.get())) {
            if (!names.insert(cls->layout.name).second) {
                throw errorAt(cls->line, "duplicate class: " + cls->layout.name);
            }
            classes_.push_back(cls->layout);
            if (cls->exported) exportedClasses_.insert(cls->layout.name);
        }
    }

    for (const ImportedSymbolInfo& source : environment.imports) {
        if (!names.insert(source.localName).second) {
            throw std::runtime_error("duplicate imported name: " + source.localName);
        }

        importSources_[source.localName] = source.sourceModule;
        compiledImports_.push_back({source.localName, source.sourceModule, source.importedName, source.kind});

        if (source.kind == BindingKind::MODULE || source.kind == BindingKind::CLASS) {
            references_[source.localName] = source;
            if (source.kind == BindingKind::CLASS) importedClasses_.insert(source.localName);
        }
        else if (source.kind == BindingKind::FUNCTION) {
            functions_[source.localName] = {source.importIndex, source.type, source.parameterTypes, true};
        }
        else if (source.kind == BindingKind::NATIVE) {
            natives_[source.localName] = {source.importIndex, source.type, source.parameterTypes, true};
        }
        else {
            globals_[source.localName] = {source.importIndex, source.type, true};
        }
    }

    for (const auto& layout : classes_) validateClass(layout, classes_, importedClasses_);

    for (const auto& declaration : program.declarations) {
        if (dynamic_cast<const ImportDecl*>(declaration.get())) continue;
        if (const auto* cls = dynamic_cast<const ClassDecl*>(declaration.get())) {
            registerMethods(*cls, static_cast<uint32_t>(functionOrder_.size()));
            continue;
        }

        if (const auto* function = dynamic_cast<const FunctionDecl*>(declaration.get())) {
            if (!names.insert(function->name).second) {
                throw errorAt(function->line, "duplicate top-level name: " + function->name);
            }

            uint32_t index = static_cast<uint32_t>(functionOrder_.size());
            registerFunction(*function, index);

            if (function->name == "main") {
                if (!entryModule) {
                    throw errorAt(function->line, "only the entry module may define main");
                }

                if (function->returnType != ValueType::INT) {
                    throw errorAt(function->line, "main function must return int");
                }

                if (!function->parameters.empty()) {
                    throw errorAt(function->line, "main function cannot have parameters");
                }

                mainFunction_ = static_cast<int32_t>(index);
            }

            continue;
        }

        if (const auto* native = dynamic_cast<const NativeDecl*>(declaration.get())) {
            if (!names.insert(native->name).second) {
                throw errorAt(native->line, "duplicate top-level name: " + native->name);
            }

            if (!isFfiType(native->returnType)) {
                throw errorAt(native->line, "native return type must be int, double, or string");
            }

            NativeSymbol symbol;
            symbol.index = static_cast<uint32_t>(nativeOrder_.size());
            symbol.returnType = native->returnType;

            for (const Parameter& parameter : native->parameters) {
                if (!isFfiType(parameter.type)) {
                    throw errorAt(parameter.line, "native parameter type must be int, double, or string");
                }

                symbol.parameterTypes.push_back(parameter.type);
            }

            natives_[native->name] = symbol;
            nativeOrder_.push_back(native);
            continue;
        }

        if (const auto* global = dynamic_cast<const GlobalDecl*>(declaration.get())) {
            if (!names.insert(global->name).second) {
                throw errorAt(global->line, "duplicate top-level name: " + global->name);
            }

            checkType(global->type, global->line, global->exported);
            uint32_t index = static_cast<uint32_t>(globalOrder_.size());
            globals_[global->name] = {index, global->type, false};
            globalOrder_.push_back(global);
            nextGlobal_ = static_cast<uint32_t>(globalOrder_.size());
            continue;
        }

        throw std::runtime_error("unsupported top-level declaration");
    }

    if (entryModule && mainFunction_ < 0) {
        throw std::runtime_error("main function not found in entry module");
    }
}

void CodeGenerator::loadReplEnvironment(const ReplCompileEnvironment& environment)
{
    classes_ = environment.classes;
    importSources_ = environment.importSources;
    for (const auto& source : environment.references) {
        references_[source.localName] = source;
        if (source.kind == BindingKind::CLASS) importedClasses_.insert(source.localName);
    }
    for (const ReplFunctionSymbol& source : environment.functions) {
        functions_[source.name] = {source.index, source.returnType, source.parameterTypes, source.imported};
    }

    for (const ReplNativeSymbol& source : environment.natives) {
        natives_[source.name] = {source.index, source.returnType, source.parameterTypes, source.imported};
    }

    for (const ReplGlobalSymbol& source : environment.globals) {
        globals_[source.name] = {source.index, source.type, source.imported};

        if (!source.imported) {
            nextGlobal_ = std::max(nextGlobal_, source.index + 1);
        }
    }
}

CompiledFunction CodeGenerator::compileFunction(const FunctionDecl& function)
{
    checkType(function.returnType, function.line, function.exported);
    currentFunction_ = &function;
    locals_.clear();
    code_.clear();
    nextLocal_ = 0;

    std::vector<ValueType> parameterTypes;

    for (const Parameter& parameter : function.parameters) {
        checkType(parameter.type, parameter.line, function.exported);
        declareLocal(parameter.name, parameter.type, parameter.line);
        parameterTypes.push_back(parameter.type);
    }

    compileBlock(*function.body);

    if (function.constructor) {
        emit("LOAD", 0);
        emit("RETURN");
    }
    else if (function.name == "main") {
        emit("PUSH", 0);
        emit("RETURN");
    }

    return {function.name, function.returnType, std::move(parameterTypes), nextLocal_, code_};
}

void CodeGenerator::compileDefault(const ValueType& type, int line)
{
    if (type == ValueType::INT) emit("PUSH", 0);
    else if (type == ValueType::DOUBLE) emitDouble("PUSH_DOUBLE", 0.0);
    else if (type == ValueType::STRING) emitString("PUSH_STRING", "");
    else if (type.isContainer()) emitNamed("NEW_CONTAINER", 0, typeCode(type));
    else if (type == ValueType::INSTANCE || type == ValueType::OBJECT ||
             type == ValueType::MODULE || type == ValueType::CLASS) emit("PUSH_NULL");
    else throw errorAt(line, "unsupported variable type");
}

CompiledFunction CodeGenerator::compileModuleInit()
{
    currentFunction_ = nullptr;
    locals_.clear();
    code_.clear();
    nextLocal_ = 0;

    for (const GlobalDecl* global : globalOrder_) {
        if (global->initializer) {
            ValueType actual = compileExpression(*global->initializer);
            coerce(actual, global->type, global->line, "global initializer type mismatch");
        }
        else {
            compileDefault(global->type, global->line);
        }

        emit("STORE_GLOBAL", static_cast<int32_t>(globals_.at(global->name).index));
    }

    emit("PUSH", 0);
    emit("RETURN");
    return {"__module_init__", ValueType::INT, {}, 0, code_};
}

void CodeGenerator::compileBlock(const BlockStmt& block)
{
    ++blockDepth_;

    for (const auto& statement : block.statements) {
        compileStatement(*statement);
    }

    --blockDepth_;
}

void CodeGenerator::compileStatement(const Stmt& statement)
{
    if (const auto* attempt = dynamic_cast<const TryStmt*>(&statement)) {
        const auto outer = locals_;
        size_t start = emit("TRY_BEGIN", -1);
        compileBlock(*attempt->body);
        emit("TRY_END");
        size_t done = emit("JMP", -1);
        code_[start].intOperand = static_cast<int32_t>(code_.size());
        locals_ = outer;
        locals_.erase(attempt->name);
        auto type = attempt->errorObject ? ValueType::ERROR : ValueType::STRING;
        emit("STORE", declareLocal(attempt->name, type, attempt->line));
        compileBlock(*attempt->handler);
        locals_ = outer;
        code_[done].intOperand = static_cast<int32_t>(code_.size());
        return;
    }

    if (const auto* raised = dynamic_cast<const ThrowStmt*>(&statement)) {
        ValueType message = compileExpression(*raised->value);
        if (message != ValueType::ERROR) coerce(message, ValueType::STRING, raised->line, "throw requires a string or Error");
        emit("THROW");
        return;
    }

    if (const auto* varDecl = dynamic_cast<const VarDeclStmt*>(&statement)) {
        checkType(varDecl->type, varDecl->line);
        if (varDecl->initializer) {
            ValueType initializerType = compileExpression(*varDecl->initializer);
            coerce(initializerType, varDecl->type, varDecl->line, "variable initializer type mismatch");
        }
        else {
            compileDefault(varDecl->type, varDecl->line);
        }

        // The new binding is visible only after its initializer has been checked.
        bool persistentReplDeclaration = replMode_ && blockDepth_ == 1;
        uint32_t index = persistentReplDeclaration ? declareReplGlobal(varDecl->name, varDecl->type, varDecl->line)
                                                   : declareLocal(varDecl->name, varDecl->type, varDecl->line);
        emit(persistentReplDeclaration ? "STORE_GLOBAL" : "STORE", static_cast<int32_t>(index));
        return;
    }

    if (const auto* assign = dynamic_cast<const AssignStmt*>(&statement)) {
        if (const auto* field = dynamic_cast<const FieldExpr*>(assign->target.get())) {
            ValueType receiver = compileExpression(*field->object);
            if (receiver == ValueType::MODULE) throw errorAt(field->line, "module bindings are read-only");
            if (dynamicReceiver(receiver)) {
                compileExpression(*assign->value);
                emitString("SET_MEMBER", field->name);
                return;
            }
            int32_t slot;
            const FieldInfo& info = resolveField(*field, receiver, slot);
            bool imported = importedClasses_.count(receiver.className);
            auto expected = imported ? importedType(info.type, importSources_.at(receiver.className)) : info.type;
            coerce(compileExpression(*assign->value), expected, assign->line, "field type mismatch: " + field->name);
            if (imported) emitString("SET_MEMBER", field->name);
            else emit("SET_FIELD", slot);
            return;
        }

        if (const auto* index = dynamic_cast<const IndexExpr*>(assign->target.get())) {
            ValueType array = compileExpression(*index->array);
            ValueType key = compileExpression(*index->index);
            if (array != ValueType::DYNAMIC) {
                if (!array.isContainer()) throw errorAt(index->line, "indexed assignment requires an array or map");
                coerce(key, array.keyType(), index->line, "container key type mismatch");
            }
            ValueType value = compileExpression(*assign->value);
            if (array != ValueType::DYNAMIC) {
                coerce(value, array.elementType(), assign->line, "container element type mismatch");
            }
            emit(array == ValueType::DYNAMIC ? "SET_DYNAMIC_INDEX" : "SET_INDEX");
            return;
        }

        const auto* variable = dynamic_cast<const VariableExpr*>(assign->target.get());
        if (!variable) throw errorAt(assign->line, "invalid assignment target");
        const auto& name = variable->name;
        if (name == "this") throw errorAt(assign->line, "cannot assign to this");
        auto local = locals_.find(name);
        if (local != locals_.end()) {
            coerce(compileExpression(*assign->value), local->second.type, assign->line, "assignment type mismatch");
            emit("STORE", static_cast<int32_t>(local->second.index));
            return;
        }

        auto global = globals_.find(name);
        if (global == globals_.end()) throw errorAt(assign->line, "unknown variable: " + name);
        if (global->second.imported) throw errorAt(assign->line, "cannot assign to imported binding: " + name);
        coerce(compileExpression(*assign->value), global->second.type, assign->line, "assignment type mismatch");
        emit("STORE_GLOBAL", static_cast<int32_t>(global->second.index));
        return;
    }

    if (const auto* loop = dynamic_cast<const WhileStmt*>(&statement)) {
        int32_t loopStart = static_cast<int32_t>(code_.size());
        ValueType conditionType = compileExpression(*loop->condition);
        coerce(conditionType, ValueType::INT, loop->line, "while condition must be int");
        size_t jumpIndex = emit("JMP_IF_FALSE", -1);
        compileBlock(*loop->body);
        emit("JMP", loopStart);
        code_[jumpIndex].intOperand = static_cast<int32_t>(code_.size());
        return;
    }

    if (const auto* ifStmt = dynamic_cast<const IfStmt*>(&statement)) {
        ValueType conditionType = compileExpression(*ifStmt->condition);
        coerce(conditionType, ValueType::INT, ifStmt->line, "if condition must be int");
        size_t falseJump = emit("JMP_IF_FALSE", -1);
        compileBlock(*ifStmt->thenBlock);

        if (ifStmt->elseBlock) {
            size_t endJump = emit("JMP", -1);
            code_[falseJump].intOperand = static_cast<int32_t>(code_.size());
            compileBlock(*ifStmt->elseBlock);
            code_[endJump].intOperand = static_cast<int32_t>(code_.size());
        }
        else {
            code_[falseJump].intOperand = static_cast<int32_t>(code_.size());
        }

        return;
    }

    if (const auto* returnStmt = dynamic_cast<const ReturnStmt*>(&statement)) {
        if (!currentFunction_) {
            throw errorAt(returnStmt->line, "return outside function");
        }

        if (currentFunction_->constructor) {
            throw errorAt(returnStmt->line, "constructor cannot return a value");
        }
        ValueType returnType = compileExpression(*returnStmt->value);
        coerce(returnType, currentFunction_->returnType, returnStmt->line, "return type mismatch");
        emit("RETURN");
        return;
    }

    if (const auto* printStmt = dynamic_cast<const PrintStmt*>(&statement)) {
        compileExpression(*printStmt->value);
        emit("PRINT");
        return;
    }

    if (const auto* exprStmt = dynamic_cast<const ExprStmt*>(&statement)) {
        compileExpression(*exprStmt->value);
        emit("POP");
        return;
    }

    throw errorAt(statement.line, "unsupported statement type");
}

// The same spelling in two modules need not denote the same class. If the
// caller lacks the defining class binding, preserve the value as an object.
ValueType CodeGenerator::importedType(const ValueType& type, const std::string& source) const
{
    if (source.empty() || type.className.empty()) return type;
    if (importedClasses_.count(type.className) && importSources_.at(type.className) == source) return type;
    // A mutable collection is invariant. The VM checks its element identity
    // when the caller cannot name the original class.
    if (type.isContainer()) return ValueType::DYNAMIC;
    return ValueType::OBJECT;
}

void CodeGenerator::compileArguments(const CallExpr& call, const std::string& name,
    const std::vector<ValueType>& types, size_t offset, const std::string& source)
{
    if (call.arguments.size() + offset != types.size()) {
        throw errorAt(call.line, "wrong argument count for function: " + name);
    }
    for (size_t i = 0; i < call.arguments.size(); ++i) {
        const Expr& argument = *call.arguments[i];
        coerce(compileExpression(argument), importedType(types[i + offset], source), argument.line,
            "argument type mismatch for function: " + name);
    }
}

ValueType CodeGenerator::compileFunctionCall(const CallExpr& call, const std::string& name,
    const FunctionSymbol& function, bool hasReceiver)
{
    const std::string source = function.imported ? importSources_.at(name) : "";
    compileArguments(call, name, function.parameterTypes, hasReceiver ? 1 : 0, source);
    emit(function.imported ? "CALL_IMPORT" : "CALL", static_cast<int32_t>(function.index));
    return importedType(function.returnType, source);
}

ValueType CodeGenerator::compileMemberCall(const CallExpr& call, const ValueType& receiver, bool construct)
{
    ValueType result = construct ? ValueType::OBJECT : ValueType::DYNAMIC;
    if (receiver == ValueType::INSTANCE) {
        const auto& ref = references_.at(receiver.className);
        const auto& methods = ref.classInfo->methods;
        std::string name = receiver.className + "." + (construct ? "<init>" : call.name);
        auto method = methods.find(name);
        if (method == methods.end()) {
            if (!construct) throw errorAt(call.line, "unknown method: " + name);
            if (!call.arguments.empty()) throw errorAt(call.line, "default constructor takes no arguments: " + name);
            result = receiver;
        } else {
            compileArguments(call, name, method->second.parameters, 1, ref.sourceModule);
            result = importedType(method->second.returnType, ref.sourceModule);
        }
    } else {
        for (const auto& argument : call.arguments) compileExpression(*argument);
    }
    if (construct) emit("CONSTRUCT", static_cast<int32_t>(call.arguments.size()));
    else emitNamed("INVOKE", call.arguments.size(), call.name);
    return result;
}

ValueType CodeGenerator::compileExpression(const Expr& expression)
{
    if (const auto* instance = dynamic_cast<const NewExpr*>(&expression)) {
        const auto* target = dynamic_cast<const VariableExpr*>(instance->receiver.get());
        if (target && !locals_.count(target->name) && !globals_.count(target->name) &&
            !references_.count(target->name)) {
            emit("NEW_OBJECT", classIndex(target->name, instance->line));
            std::string name = target->name + ".<init>";
            auto ctor = functions_.find(name);
            if (ctor != functions_.end()) return compileFunctionCall(*instance, name, ctor->second, true);
            if (!instance->arguments.empty()) {
                throw errorAt(instance->line, "default constructor takes no arguments: " + target->name);
            }
            return ValueType(target->name);
        }

        coerce(compileExpression(*instance->receiver), ValueType::CLASS, instance->line, "new requires a class value");
        bool named = target && !locals_.count(target->name) && importedClasses_.count(target->name);
        return compileMemberCall(*instance, named ? ValueType(target->name) : ValueType(ValueType::CLASS), true);
    }

    if (const auto* field = dynamic_cast<const FieldExpr*>(&expression)) {
        ValueType receiver = compileExpression(*field->object);
        if (receiver == ValueType::ERROR && field->name == "message") return ValueType::STRING;
        if (receiver.isContainer() && field->name == "length") {
            emit("LENGTH");
            return ValueType::INT;
        }
        if (dynamicReceiver(receiver)) {
            emitString("GET_MEMBER", field->name);
            return ValueType::DYNAMIC;
        }
        int32_t slot;
        const FieldInfo& info = resolveField(*field, receiver, slot);
        if (importedClasses_.count(receiver.className)) {
            emitString("GET_MEMBER", field->name);
            return importedType(info.type, importSources_.at(receiver.className));
        }
        emit("GET_FIELD", slot);
        return info.type;
    }

    if (const auto* number = dynamic_cast<const NumberExpr*>(&expression)) {
        emit("PUSH", number->value);
        return ValueType::INT;
    }

    if (const auto* number = dynamic_cast<const DoubleExpr*>(&expression)) {
        emitDouble("PUSH_DOUBLE", number->value);
        return ValueType::DOUBLE;
    }

    if (const auto* string = dynamic_cast<const StringExpr*>(&expression)) {
        emitString("PUSH_STRING", string->value);
        return ValueType::STRING;
    }

    if (const auto* variable = dynamic_cast<const VariableExpr*>(&expression)) {
        auto local = locals_.find(variable->name);

        if (local != locals_.end()) {
            emit("LOAD", static_cast<int32_t>(local->second.index));
            return local->second.type;
        }

        if (variable->name == "this") {
            throw errorAt(variable->line, "this is only available in a constructor or instance method");
        }
        auto global = globals_.find(variable->name);

        if (global != globals_.end()) {
            emit(global->second.imported ? "LOAD_IMPORT_GLOBAL" : "LOAD_GLOBAL", static_cast<int32_t>(global->second.index));
            if (global->second.imported) return importedType(global->second.type, importSources_.at(variable->name));
            return global->second.type;
        }

        auto ref = references_.find(variable->name);
        if (ref != references_.end()) {
            emit("PUSH_IMPORT", static_cast<int32_t>(ref->second.importIndex));
            return ref->second.type;
        }
        for (size_t i = 0; i < classes_.size(); ++i) {
            if (classes_[i].name == variable->name) {
                emit("PUSH_CLASS", static_cast<int32_t>(i));
                return ValueType::CLASS;
            }
        }

        auto function = functions_.find(variable->name);

        if (function != functions_.end()) {
            emit(function->second.imported ? "PUSH_IMPORT_FUNCTION" : "PUSH_FUNCTION", static_cast<int32_t>(function->second.index));
            return ValueType::FUNCTION;
        }

        throw errorAt(variable->line, "unknown variable or function: " + variable->name);
    }

    if (const auto* binary = dynamic_cast<const BinaryExpr*>(&expression)) {
        ValueType leftType = compileExpression(*binary->left);
        ValueType rightType = compileExpression(*binary->right);

        if (binary->op == BinaryOp::ADD && leftType == ValueType::STRING && rightType == ValueType::STRING) {
            emit("ADD");
            return ValueType::STRING;
        }

        bool dynamic = leftType == ValueType::DYNAMIC || rightType == ValueType::DYNAMIC;
        if (!dynamic && (!isNumeric(leftType) || !isNumeric(rightType))) {
            throw errorAt(binary->line, "arithmetic/comparison operands must be numeric");
        }

        switch (binary->op) {
        case BinaryOp::ADD: emit("ADD"); break;
        case BinaryOp::SUB: emit("SUB"); break;
        case BinaryOp::MUL: emit("MUL"); break;
        case BinaryOp::DIV: emit("DIV"); break;
        case BinaryOp::GT:
            emit("GT");
            return ValueType::INT;
        }

        if (dynamic) return ValueType::DYNAMIC;
        return leftType == ValueType::DOUBLE || rightType == ValueType::DOUBLE ? ValueType::DOUBLE : ValueType::INT;
    }

    if (const auto* call = dynamic_cast<const CallExpr*>(&expression)) {
        if (call->receiver) {
            ValueType receiver = compileExpression(*call->receiver);
            if (receiver.isContainer()) return compileContainerCall(*call, receiver);
            if (dynamicReceiver(receiver) || importedClasses_.count(receiver.className)) {
                return compileMemberCall(*call, receiver, false);
            }
            if (receiver != ValueType::INSTANCE) {
                throw errorAt(call->line, "method call requires a class instance");
            }
            std::string name = receiver.className + "." + call->name;
            auto method = functions_.find(name);
            if (method == functions_.end()) throw errorAt(call->line, "unknown method: " + name);
            emit("CHECK_RECEIVER", classIndex(receiver.className, call->line));
            return compileFunctionCall(*call, name, method->second, true);
        }
        if (call->name == "setTimeout" || call->name == "setInterval" ||
            call->name == "clearTimeout" || call->name == "clearInterval") return compileTimer(*call);

        auto functionIt = functions_.find(call->name);

        if (functionIt != functions_.end()) {
            return compileFunctionCall(*call, call->name, functionIt->second, false);
        }

        auto nativeIt = natives_.find(call->name);

        if (nativeIt != natives_.end()) {
            const NativeSymbol& native = nativeIt->second;

            if (call->arguments.size() != native.parameterTypes.size()) {
                throw errorAt(call->line, "wrong argument count for native function: " + call->name);
            }

            for (size_t i = 0; i < call->arguments.size(); ++i) {
                ValueType argumentType = compileExpression(*call->arguments[i]);
                coerce(argumentType, native.parameterTypes[i], call->arguments[i]->line,
                    "argument type mismatch for native function: " + call->name);
            }

            emit(native.imported ? "CALL_IMPORT" : "CALL_NATIVE", static_cast<int32_t>(native.index));
            return native.returnType;
        }

        if (call->name == "gc") {
            if (!call->arguments.empty()) throw errorAt(call->line, "gc takes no arguments");
            emit("COLLECT_GARBAGE");
            return ValueType::INT;
        }

        throw errorAt(call->line, "unknown function: " + call->name);
    }

    if (const auto* array = dynamic_cast<const ArrayLiteralExpr*>(&expression)) {
        if (array->elements.empty()) {
            emit("NEW_ARRAY", 0);
            return ValueType::EMPTY_ARRAY;
        }

        ValueType firstType = compileExpression(*array->elements[0]);

        if (firstType.kind >= ValueType::DYNAMIC || firstType.isContainer() || firstType == ValueType::FUNCTION) {
            throw errorAt(array->line, "array requires a known scalar or reference type");
        }

        for (size_t i = 1; i < array->elements.size(); ++i) {
            ValueType currentType = compileExpression(*array->elements[i]);

            if (currentType != firstType) {
                throw errorAt(array->elements[i]->line, "array literal elements must have exactly the same type");
            }
        }

        auto type = ValueType::container(ValueType::ARRAY, firstType);
        if (type == ValueType::ARRAY) emitNamed("NEW_CONTAINER", array->elements.size(), typeCode(type));
        else emit("NEW_ARRAY", static_cast<int32_t>(array->elements.size()));
        return type;
    }

    if (const auto* index = dynamic_cast<const IndexExpr*>(&expression)) {
        ValueType sourceType = compileExpression(*index->array);

        if (!sourceType.isContainer() && sourceType != ValueType::DYNAMIC) {
            throw errorAt(index->line, "indexing requires an array or map");
        }

        ValueType indexType = compileExpression(*index->index);
        if (sourceType != ValueType::DYNAMIC) coerce(indexType, sourceType.keyType(), index->line, "container key type mismatch");
        emit("GET_INDEX");
        if (sourceType == ValueType::DYNAMIC) return ValueType::DYNAMIC;
        return sourceType.elementType();
    }

    throw errorAt(expression.line, "unsupported expression type");
}

void CodeGenerator::emitNamed(const std::string& op, size_t count, const std::string& name)
{
    size_t index = emit(op, static_cast<int32_t>(count));
    code_[index].hasStringOperand = true;
    code_[index].stringOperand = name;
}

ValueType CodeGenerator::compileContainerCall(const CallExpr& call, const ValueType& receiver)
{
    ValueType result = ValueType::INT;
    std::vector<ValueType> params;
    if (call.name == "clear") {
        // Both containers return the number of removed entries.
    } else if (call.name == "remove") {
        params.push_back(receiver.keyType());
        if (receiver.isArray()) result = receiver.elementType();
    } else if (receiver.isArray() && call.name == "push") {
        params.push_back(receiver.elementType());
    } else if (receiver.isArray() && call.name == "pop") {
        result = receiver.elementType();
    } else if (receiver.isMap() && call.name == "has") {
        params.push_back(receiver.keyType());
    } else if (receiver.isMap() && call.name == "keys") {
        result = ValueType::container(ValueType::ARRAY, receiver.keyType());
    } else {
        throw errorAt(call.line, "unknown container method: " + call.name);
    }
    compileArguments(call, call.name, params, 0);
    emitNamed("CONTAINER_CALL", params.size(), call.name);
    return result;
}

ValueType CodeGenerator::compileTimer(const CallExpr& call)
{
    const auto& args = call.arguments;
    if (call.name == "clearTimeout" || call.name == "clearInterval") {
        compileArguments(call, call.name, {ValueType::INT}, 0);
        emit("CANCEL_TIMER");
        return ValueType::INT;
    }
    if (args.size() < 2) throw errorAt(call.line, call.name + " requires callback and delay");

    std::string method;
    const std::vector<ValueType>* parameters = nullptr;
    std::string source;
    if (const auto* field = dynamic_cast<const FieldExpr*>(args[0].get())) {
        auto receiver = compileExpression(*field->object);
        if (receiver == ValueType::MODULE) {
            emitString("GET_MEMBER", field->name);
            emitString("CHECK_TYPE", "F");
        } else {
            if (receiver != ValueType::INSTANCE && !dynamicReceiver(receiver)) {
                throw errorAt(call.line, "expected an instance method callback");
            }
            method = field->name;
            if (receiver == ValueType::INSTANCE) {
                const std::string qualified = receiver.className + "." + method;
                if (importedClasses_.count(receiver.className)) {
                    const auto& ref = references_.at(receiver.className);
                    const auto& methods = ref.classInfo->methods;
                    auto found = methods.find(qualified);
                    if (found != methods.end()) parameters = &found->second.parameters;
                    source = ref.sourceModule;
                } else {
                    auto found = functions_.find(qualified);
                    if (found != functions_.end()) parameters = &found->second.parameterTypes;
                }
                if (!parameters) throw errorAt(call.line, "unknown callback method: " + qualified);
            }
        }
    } else {
        coerce(compileExpression(*args[0]), ValueType::FUNCTION, call.line, "expected a timer callback");
        if (const auto* name = dynamic_cast<const VariableExpr*>(args[0].get())) {
            auto found = functions_.find(name->name);
            if (found != functions_.end()) {
                parameters = &found->second.parameterTypes;
                if (found->second.imported) source = importSources_.at(name->name);
            }
        }
    }

    coerce(compileExpression(*args[1]), ValueType::INT, call.line, "timer delay must be int milliseconds");
    size_t offset = method.empty() ? 0 : 1;
    if (parameters && parameters->size() != args.size() - 2 + offset) {
        throw errorAt(call.line, "wrong argument count for timer callback");
    }
    for (size_t i = 2; i < args.size(); ++i) {
        auto actual = compileExpression(*args[i]);
        if (parameters) {
            auto expected = importedType((*parameters)[i - 2 + offset], source);
            coerce(actual, expected, args[i]->line, "timer callback argument type mismatch");
        }
    }
    if (call.name == "setTimeout" && method.empty() && args.size() == 2) emit("SET_TIMEOUT");
    else emitNamed(call.name == "setTimeout" ? "SCHEDULE_TIMEOUT" : "SCHEDULE_INTERVAL", args.size() - 2, method);
    return ValueType::INT;
}

ValueType CodeGenerator::coerce(ValueType actual, ValueType expected, int line, const std::string& message)
{
    if (expected == ValueType::DYNAMIC) return actual;
    if (actual == ValueType::EMPTY_ARRAY && expected.isArray()) {
        code_.pop_back(); // Replace the empty literal with a typed allocation.
        emitNamed("NEW_CONTAINER", 0, typeCode(expected));
        return expected;
    }
    if (actual == ValueType::DYNAMIC || (actual == ValueType::OBJECT && expected == ValueType::INSTANCE)) {
        emitString("CHECK_TYPE", typeCode(expected));
        return expected;
    }
    if (actual == ValueType::INSTANCE && expected == ValueType::OBJECT) return expected;
    if (actual == expected) {
        return expected;
    }

    if (actual == ValueType::INT && expected == ValueType::DOUBLE) {
        emit("TO_DOUBLE");
        return ValueType::DOUBLE;
    }

    throw errorAt(line, message);
}

uint32_t CodeGenerator::declareLocal(const std::string& name, ValueType type, int line)
{
    if (locals_.count(name)) {
        throw errorAt(line, "duplicate local variable: " + name);
    }

    uint32_t index = nextLocal_++;
    locals_[name] = {index, type};
    return index;
}

uint32_t CodeGenerator::declareReplGlobal(const std::string& name, ValueType type, int line)
{
    for (const auto& layout : classes_) {
        if (layout.name == name) throw errorAt(line, "duplicate REPL name: " + name);
    }
    if (references_.count(name) || globals_.count(name) || locals_.count(name) || functions_.count(name) || natives_.count(name)) {
        throw errorAt(line, "duplicate REPL name: " + name);
    }

    uint32_t index = nextGlobal_++;
    globals_[name] = {index, type, false};
    newReplGlobals_.push_back({name, index, type});
    return index;
}

size_t CodeGenerator::emit(const std::string& op)
{
    BytecodeInstruction instruction;
    instruction.op = op;
    code_.push_back(std::move(instruction));
    return code_.size() - 1;
}

size_t CodeGenerator::emit(const std::string& op, int32_t operand)
{
    BytecodeInstruction instruction;
    instruction.op = op;
    instruction.intOperand = operand;
    instruction.hasIntOperand = true;
    code_.push_back(std::move(instruction));
    return code_.size() - 1;
}

size_t CodeGenerator::emitDouble(const std::string& op, double operand)
{
    BytecodeInstruction instruction;
    instruction.op = op;
    instruction.doubleOperand = operand;
    instruction.hasDoubleOperand = true;
    code_.push_back(std::move(instruction));
    return code_.size() - 1;
}

size_t CodeGenerator::emitString(const std::string& op, const std::string& operand)
{
    BytecodeInstruction instruction;
    instruction.op = op;
    instruction.stringOperand = operand;
    instruction.hasStringOperand = true;
    code_.push_back(std::move(instruction));
    return code_.size() - 1;
}

bool CodeGenerator::isNumeric(ValueType type)
{
    return type == ValueType::INT || type == ValueType::DOUBLE;
}

bool CodeGenerator::isFfiType(ValueType type)
{
    return type == ValueType::INT || type == ValueType::DOUBLE || type == ValueType::STRING;
}

std::string CodeGenerator::typeCode(ValueType type)
{
    switch (type.kind) {
    case ValueType::INT: return "I";
    case ValueType::DOUBLE: return "D";
    case ValueType::STRING: return "S";
    case ValueType::INT_ARRAY: return "IA";
    case ValueType::DOUBLE_ARRAY: return "DA";
    case ValueType::STRING_ARRAY: return "SA";
    case ValueType::FUNCTION: return "F";
    case ValueType::MODULE: return "M";
    case ValueType::CLASS: return "T";
    case ValueType::OBJECT: return "O";
    case ValueType::ARRAY: return "A:" + typeCode(type.elementType());
    case ValueType::INT_MAP: return "K:" + typeCode(type.elementType());
    case ValueType::STRING_MAP: return "V:" + typeCode(type.elementType());
    case ValueType::ERROR:
    case ValueType::EMPTY_ARRAY:
    case ValueType::DYNAMIC: break;
    case ValueType::INSTANCE: return "C:" + type.className;
    }

    throw std::runtime_error("unsupported bytecode type code");
}

char CodeGenerator::bindingCode(BindingKind kind)
{
    switch (kind) {
    case BindingKind::FUNCTION: return 'F';
    case BindingKind::NATIVE: return 'N';
    case BindingKind::GLOBAL: return 'G';
    case BindingKind::CLASS: return 'C';
    case BindingKind::MODULE: return 'M';
    }

    throw std::runtime_error("unsupported binding kind");
}

std::runtime_error CodeGenerator::errorAt(int line, const std::string& message)
{
    if (line <= 0) {
        return std::runtime_error(message);
    }

    return std::runtime_error("line " + std::to_string(line) + ": " + message);
}

void CodeGenerator::writeBytecode(const CompiledProgram& program, const std::string& filename)
{
    std::ofstream out(filename);

    if (!out) {
        throw std::runtime_error("cannot create bytecode file: " + filename);
    }

    out << "entry_module " << program.entryModule << "\n\n";

    for (const CompiledModule& module : program.modules) {
        out << "module " << std::quoted(module.id) << ' ' << module.initFunction << ' ' << module.mainFunction << "\n\n";

        for (const ClassLayout& layout : module.classes) {
            out << "class " << std::quoted(layout.name) << ' ' << layout.fields.size();
            for (const FieldInfo& field : layout.fields) {
                out << ' ' << std::quoted(field.name) << ' ' << typeCode(field.type);
            }
            out << '\n';
        }

        for (const CompiledGlobal& global : module.globals) {
            out << "global " << std::quoted(global.name) << ' ' << typeCode(global.type) << '\n';
        }

        if (!module.globals.empty()) out << '\n';

        for (const CompiledImport& import : module.imports) {
            out << "import " << std::quoted(import.localName) << ' ' << std::quoted(import.sourceModule) << ' '
                << std::quoted(import.importedName) << ' ' << bindingCode(import.kind) << '\n';
        }

        if (!module.imports.empty()) out << '\n';

        for (const CompiledExport& exportEntry : module.exports) {
            out << "export " << std::quoted(exportEntry.name) << ' ' << bindingCode(exportEntry.kind) << ' '
                << exportEntry.index << '\n';
        }

        if (!module.exports.empty()) out << '\n';

        for (const CompiledNative& native : module.natives) {
            out << "native " << std::quoted(native.name) << ' ' << std::quoted(native.library) << ' '
                << std::quoted(native.symbol) << ' ' << typeCode(native.returnType) << ' ' << native.parameterTypes.size();

            for (ValueType type : native.parameterTypes) {
                out << ' ' << typeCode(type);
            }

            out << "\n\n";
        }

        for (const CompiledFunction& function : module.functions) {
            out << "function " << std::quoted(function.name) << ' ' << typeCode(function.returnType) << ' '
                << function.parameterTypes.size() << ' ' << function.localCount;

            for (ValueType type : function.parameterTypes) {
                out << ' ' << typeCode(type);
            }

            out << "\n\n";

            for (const BytecodeInstruction& instruction : function.code) {
                out << instruction.op;

                if (instruction.hasIntOperand) {
                    out << ' ' << instruction.intOperand;
                }
                else if (instruction.hasDoubleOperand) {
                    out << ' ' << std::setprecision(17) << instruction.doubleOperand;
                }
                if (instruction.hasStringOperand) {
                    out << ' ' << std::quoted(instruction.stringOperand);
                }

                out << '\n';
            }

            out << "\nend\n\n";
        }

        out << "end_module\n\n";
    }
}
