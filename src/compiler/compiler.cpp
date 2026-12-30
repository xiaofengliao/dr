#include "codegen.h"
#include "frontend.h"

#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

struct ExportInfo {
    BindingKind kind = BindingKind::FUNCTION;
    ValueType type = ValueType::INT;
    std::vector<ValueType> parameterTypes;
    std::shared_ptr<ClassInterface> classInfo = nullptr;
};

struct SourceModule {
    std::string id;
    std::unique_ptr<Program> ast;
};

static std::string canonicalPath(const fs::path& path)
{
    std::error_code error;
    fs::path absolute = fs::absolute(path, error);

    if (error) {
        throw std::runtime_error("cannot resolve path: " + path.string());
    }

    fs::path canonical = fs::weakly_canonical(absolute, error);

    if (error) {
        throw std::runtime_error("cannot canonicalize path: " + absolute.string());
    }

    return canonical.string();
}

static std::string resolveImport(const std::string& importer, const std::string& specifier)
{
    fs::path source(specifier);

    if (!source.is_absolute()) {
        source = fs::path(importer).parent_path() / source;
    }

    return canonicalPath(source);
}

class ModuleGraphBuilder {
public:
    uint32_t loadEntry(const std::string& filename)
    {
        return loadModule(canonicalPath(filename));
    }

    const std::vector<std::unique_ptr<SourceModule>>& modules() const
    {
        return modules_;
    }

    uint32_t moduleIndex(const std::string& id) const
    {
        return indices_.at(id);
    }

private:
    uint32_t loadModule(const std::string& id)
    {
        auto found = indices_.find(id);

        if (found != indices_.end()) {
            return found->second;
        }

        uint32_t index = static_cast<uint32_t>(modules_.size());
        indices_[id] = index;
        auto module = std::make_unique<SourceModule>();
        module->id = id;
        modules_.push_back(std::move(module));

        std::unique_ptr<Program> ast = parseSourceFile(id);
        modules_[index]->ast = std::move(ast);

        for (const auto& declaration : modules_[index]->ast->declarations) {
            const auto* import = dynamic_cast<const ImportDecl*>(declaration.get());

            if (!import) {
                continue;
            }

            loadModule(resolveImport(id, import->source));
        }

        return index;
    }

private:
    std::vector<std::unique_ptr<SourceModule>> modules_;
    std::unordered_map<std::string, uint32_t> indices_;
};

static std::unordered_map<std::string, ExportInfo> buildModuleInterface(const SourceModule& module)
{
    std::unordered_map<std::string, ExportInfo> result;
    std::unordered_set<std::string> topLevelNames;

    for (const auto& declaration : module.ast->declarations) {
        if (const auto* cls = dynamic_cast<const ClassDecl*>(declaration.get())) {
            if (!cls->exported) continue;
            auto info = std::make_shared<ClassInterface>();
            info->layout = cls->layout;
            for (const auto& method : cls->methods) {
                auto& signature = info->methods[method->name];
                signature.returnType = method->returnType;
                for (const auto& parameter : method->parameters) signature.parameters.push_back(parameter.type);
            }
            result[cls->layout.name] = {BindingKind::CLASS, ValueType::CLASS, {}, std::move(info)};
            continue;
        }

        if (const auto* function = dynamic_cast<const FunctionDecl*>(declaration.get())) {
            if (!topLevelNames.insert(function->name).second) {
                throw std::runtime_error(module.id + ": duplicate top-level name: " + function->name);
            }

            if (function->exported) {
                ExportInfo info;
                info.kind = BindingKind::FUNCTION;
                info.type = function->returnType;

                for (const Parameter& parameter : function->parameters) {
                    info.parameterTypes.push_back(parameter.type);
                }

                result[function->name] = std::move(info);
            }

            continue;
        }

        if (const auto* native = dynamic_cast<const NativeDecl*>(declaration.get())) {
            if (!topLevelNames.insert(native->name).second) {
                throw std::runtime_error(module.id + ": duplicate top-level name: " + native->name);
            }

            if (native->exported) {
                ExportInfo info;
                info.kind = BindingKind::NATIVE;
                info.type = native->returnType;

                for (const Parameter& parameter : native->parameters) {
                    info.parameterTypes.push_back(parameter.type);
                }

                result[native->name] = std::move(info);
            }

            continue;
        }

        if (const auto* global = dynamic_cast<const GlobalDecl*>(declaration.get())) {
            if (!topLevelNames.insert(global->name).second) {
                throw std::runtime_error(module.id + ": duplicate top-level name: " + global->name);
            }

            if (global->exported) {
                result[global->name] = {BindingKind::GLOBAL, global->type, {}};
            }
        }
    }

    return result;
}

int main(int argc, char* argv[])
{
    if (argc != 3) {
        std::cerr << "usage: " << argv[0] << " entry.dr output.bytecode\n";
        return 1;
    }

    try {
        ModuleGraphBuilder graph;
        uint32_t entryModule = graph.loadEntry(argv[1]);
        const auto& modules = graph.modules();
        std::vector<std::unordered_map<std::string, ExportInfo>> interfaces;
        interfaces.reserve(modules.size());

        for (const auto& module : modules) {
            interfaces.push_back(buildModuleInterface(*module));
        }

        CompiledProgram program;
        program.entryModule = entryModule;

        for (uint32_t moduleIndex = 0; moduleIndex < modules.size(); ++moduleIndex) {
            const SourceModule& sourceModule = *modules[moduleIndex];
            ModuleCompileEnvironment environment;
            uint32_t importIndex = 0;

            for (const auto& declaration : sourceModule.ast->declarations) {
                const auto* import = dynamic_cast<const ImportDecl*>(declaration.get());

                if (!import) {
                    continue;
                }

                std::string targetId = resolveImport(sourceModule.id, import->source);
                uint32_t targetIndex = graph.moduleIndex(targetId);
                const auto& targetInterface = interfaces[targetIndex];

                for (const std::string& name : import->names) {
                    if (import->namespaceImport) {
                        environment.imports.push_back({name, targetId, "*", importIndex++,
                            BindingKind::MODULE, ValueType::MODULE, {}});
                        continue;
                    }
                    auto found = targetInterface.find(name);

                    if (found == targetInterface.end()) {
                        throw std::runtime_error(sourceModule.id + ": module '" + targetId + "' does not export '" + name + "'");
                    }

                    ImportedSymbolInfo symbol;
                    symbol.localName = name;
                    symbol.sourceModule = targetId;
                    symbol.importedName = name;
                    symbol.importIndex = importIndex++;
                    symbol.kind = found->second.kind;
                    symbol.classInfo = found->second.classInfo;
                    symbol.type = found->second.type;
                    symbol.parameterTypes = found->second.parameterTypes;
                    environment.imports.push_back(std::move(symbol));
                }
            }

            CodeGenerator generator;
            program.modules.push_back(generator.generateModule(*sourceModule.ast, sourceModule.id,
                moduleIndex == entryModule, environment));
        }

        CodeGenerator::writeBytecode(program, argv[2]);
        std::cout << "generated " << argv[2] << " with " << program.modules.size() << " module(s)\n";
    }
    catch (const std::exception& e) {
        std::cerr << "compiler error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
