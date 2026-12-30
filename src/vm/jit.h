#pragma once

// Included after the VM's runtime records. Plans contain indices only: REPL
// declarations may relocate the functions and globals of an existing module.
enum class JitType : uint8_t { UNKNOWN, INT, DOUBLE, SELF };

struct JitStep {
    JitType left = JitType::UNKNOWN;
    JitType right = JitType::UNKNOWN;
    int32_t binding = -1;
};

struct JitBinding {
    bool field;
    uint32_t module;
    uint32_t index;
    ValueTag tag;
};

struct JitPlan {
    std::vector<JitStep> steps;
    std::vector<JitBinding> bindings;
    int32_t receiverClass = -1;
    JitCode code = nullptr;
    uint64_t executions = 0;
    uint64_t guardMisses = 0;

    static JitType numericType(const ValueType& type)
    {
        if (type == ValueType::INT) return JitType::INT;
        if (type == ValueType::DOUBLE) return JitType::DOUBLE;
        return JitType::UNKNOWN;
    }

    // A shadow stack proves the operand types of each reachable instruction.
    // A local is usable only when all incoming paths agree on its type.
    static std::unique_ptr<JitPlan> analyze(const std::vector<Module>& modules,
        uint32_t owner, const Function& fn)
    {
        using T = JitType;
        const size_t count = fn.instructions.size();
        const Module& module = modules[owner];
        const T result = numericType(fn.returnType);
        if (result == T::UNKNOWN || fn.name == "main" || fn.name == "__module_init__" || !count) return {};

        // Bound analysis and code size. Larger functions remain interpretable.
        if (count > 16384 || count * (size_t(fn.localCount) + fn.maxStack) > 4 * 1024 * 1024) return {};
        auto plan = std::make_unique<JitPlan>();
        plan->steps.resize(count);
        struct State {
            std::vector<T> locals;
            std::vector<T> stack;
        };
        std::vector<std::optional<State>> states(count);
        auto& entry = states[0].emplace();
        entry.locals.resize(fn.localCount, T::UNKNOWN);
        for (size_t i = 0; i < fn.parameterTypes.size(); ++i) {
            const auto& param = fn.parameterTypes[i];
            T type = numericType(param);
            if (i == 0 && param == ValueType::INSTANCE && fn.name.find(param.className + ".") == 0) {
                for (size_t k = 0; k < module.classes.size(); ++k) {
                    if (module.classes[k].name == param.className) {
                        plan->receiverClass = static_cast<int32_t>(k);
                        type = T::SELF;
                        break;
                    }
                }
            }
            if (type == T::UNKNOWN) return {};
            entry.locals[i] = type;
        }

        // Repeated uses of the same field or global share one entry guard.
        std::map<std::tuple<bool, uint32_t, uint32_t>, int32_t> bindingIndices;
        std::deque<size_t> pending{0};
        while (!pending.empty()) {
            size_t pc = pending.front();
            pending.pop_front();
            State state = *states[pc];
            auto& stack = state.stack;
            const auto& ins = fn.instructions[pc];
            auto& step = plan->steps[pc];
            const auto index = static_cast<uint32_t>(ins.intOperand);
            if (stack.size() != static_cast<size_t>(fn.stackDepth[pc])) return {};

            auto propagate = [&](size_t target) {
                if (target >= count) return false;
                if (!states[target]) {
                    states[target] = state;
                    pending.push_back(target);
                    return true;
                }
                auto& old = *states[target];
                if (old.stack != stack) return false;
                bool changed = false;
                for (size_t i = 0; i < old.locals.size(); ++i) {
                    if (old.locals[i] != T::UNKNOWN && old.locals[i] != state.locals[i]) {
                        old.locals[i] = T::UNKNOWN;
                        changed = true;
                    }
                }
                if (changed) pending.push_back(target);
                return true;
            };
            auto bind = [&](bool field, uint32_t mod, uint32_t slot, T type) {
                if (step.binding >= 0) return;
                auto [it, added] = bindingIndices.emplace(std::make_tuple(field, mod, slot),
                    static_cast<int32_t>(plan->bindings.size()));
                step.binding = it->second;
                if (added) {
                    plan->bindings.push_back({field, mod, slot, type == T::INT ? ValueTag::INT : ValueTag::DOUBLE});
                }
            };

            switch (ins.opcode) {
            case OpCode::PUSH: stack.push_back(T::INT); break;
            case OpCode::PUSH_DOUBLE: stack.push_back(T::DOUBLE); break;
            case OpCode::LOAD:
                step.left = state.locals.at(index);
                if (step.left == T::UNKNOWN) return {};
                stack.push_back(step.left);
                break;
            case OpCode::STORE:
                if (stack.empty() || stack.back() == T::SELF || state.locals.at(index) == T::SELF) return {};
                state.locals[index] = step.left = stack.back();
                stack.pop_back();
                break;
            case OpCode::POP:
                if (stack.empty()) return {};
                stack.pop_back();
                break;
            case OpCode::GET_FIELD:
            case OpCode::SET_FIELD: {
                if (plan->receiverClass < 0) return {};
                const auto& fields = module.classes[plan->receiverClass].fields;
                if (index >= fields.size()) return {};
                step.left = numericType(fields[index].type);
                if (step.left == T::UNKNOWN) return {};
                bind(true, owner, index, step.left);
                if (ins.opcode == OpCode::SET_FIELD) {
                    if (stack.empty() || stack.back() != step.left) return {};
                    stack.pop_back();
                }
                if (stack.empty() || stack.back() != T::SELF) return {};
                stack.pop_back();
                if (ins.opcode == OpCode::GET_FIELD) stack.push_back(step.left);
                break;
            }
            case OpCode::LOAD_GLOBAL:
            case OpCode::LOAD_IMPORT_GLOBAL:
            case OpCode::STORE_GLOBAL: {
                uint32_t mod = owner, slot = index;
                if (ins.opcode == OpCode::LOAD_IMPORT_GLOBAL) {
                    const auto& link = module.imports.at(index);
                    if (!link.linked || link.kind != BindingKind::GLOBAL) return {};
                    mod = link.targetModule;
                    slot = link.targetIndex;
                }
                step.left = numericType(modules.at(mod).globals.at(slot).type);
                if (step.left == T::UNKNOWN) return {};
                bind(false, mod, slot, step.left);
                if (ins.opcode == OpCode::STORE_GLOBAL) {
                    if (stack.empty() || stack.back() != step.left) return {};
                    stack.pop_back();
                } else stack.push_back(step.left);
                break;
            }
            case OpCode::TO_DOUBLE:
                if (stack.empty() || stack.back() != T::INT) return {};
                stack.back() = T::DOUBLE;
                break;
            case OpCode::ADD:
            case OpCode::SUB:
            case OpCode::MUL:
            case OpCode::DIV:
            case OpCode::GT:
                if (stack.size() < 2) return {};
                step.right = stack.back();
                stack.pop_back();
                step.left = stack.back();
                if (step.left == T::SELF || step.right == T::SELF) return {};
                stack.back() = ins.opcode == OpCode::GT || (step.left == T::INT && step.right == T::INT)
                    ? T::INT : T::DOUBLE;
                break;
            case OpCode::JMP_IF_FALSE:
                if (stack.empty() || stack.back() != T::INT) return {};
                stack.pop_back();
                if (!propagate(index)) return {};
                break;
            case OpCode::JMP:
                if (!propagate(index)) return {};
                continue;
            case OpCode::RETURN:
                if (stack.size() != 1 || stack.back() != result) return {};
                continue;
            default:
                return {};
            }
            if (!propagate(pc + 1)) return {};
        }
        return plan;
    }

    // Do all guards before entering machine code. Fallback is never allowed
    // after a store, which would execute a visible side effect twice.
    bool prepare(std::vector<Module>& modules, FunctionAddress address,
        const std::vector<Value>& args, std::vector<Value*>& slots) const
    {
        const auto& params = modules[address.moduleIndex].functions[address.functionIndex].parameterTypes;
        if (params.size() != args.size()) return false;
        ObjInstance* self = nullptr;
        for (size_t i = 0; i < args.size(); ++i) {
            if (i == 0 && receiverClass >= 0) {
                if (args[i].tag != ValueTag::OBJECT || !args[i].object || args[i].object->type != ObjType::INSTANCE) {
                    return false;
                }
                self = static_cast<ObjInstance*>(args[i].object);
                if (self->moduleIndex != address.moduleIndex || self->classIndex != uint32_t(receiverClass)) return false;
            } else if (args[i].tag != (params[i] == ValueType::INT ? ValueTag::INT : ValueTag::DOUBLE)) {
                return false;
            }
        }
        slots.clear();
        for (const auto& binding : bindings) {
            Value* value;
            if (binding.field) {
                if (!self || binding.index >= self->fields.size()) return false;
                value = &self->fields[binding.index];
            } else {
                auto& global = modules[binding.module].globals[binding.index];
                if (!global.initialized) return false;
                value = &global.value;
            }
            if (value->tag != binding.tag) return false;
            slots.push_back(value);
        }
        return true;
    }
};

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
        using namespace asmjit::x86;
        const auto& plan = *function.jit;
        asmjit::CodeHolder code;
        auto check = [](asmjit::Error error) {
            if (error != asmjit::Error()) throw asmjitError("AsmJit code generation", error);
        };
        check(initAsmCode(code, runtime_, PriorityTag<2>{}));
        Assembler a(&code);
        std::vector<asmjit::Label> labels(function.instructions.size());
        for (auto& label : labels) label = newAsmLabel(a, 0);
        auto intZero = newAsmLabel(a, 0);
        auto doubleZero = newAsmLabel(a, 0);

        // Leaf routine. Use volatile registers only, keeping bases out of
        // rax/rdx because the signed division instruction clobbers both.
#if defined(_WIN32)
        const Gp frame = rcx;
        check(a.mov(r10, rdx));
#else
        const Gp frame = rdi;
        check(a.mov(r10, rsi));
#endif
        check(a.mov(r8, qword_ptr(frame, offsetof(FrameData, stack))));
        check(a.mov(r9, qword_ptr(frame, offsetof(FrameData, locals))));
        static_assert(offsetof(Value, integer) == offsetof(Value, number));
        auto payload = [](const Gp& base, int32_t index, JitType type) {
            int32_t offset = static_cast<int32_t>(index * sizeof(Value) + offsetof(Value, integer));
            return type == JitType::DOUBLE ? qword_ptr(base, offset) : dword_ptr(base, offset);
        };
        auto copy = [&](const Gp& dst, int32_t to, const Gp& src, int32_t from, JitType type) {
            if (type == JitType::SELF) return; // Symbolic receiver, checked before execution.
            Gp reg = type == JitType::DOUBLE ? Gp(rax) : Gp(eax);
            check(a.mov(reg, payload(src, from, type)));
            check(a.mov(payload(dst, to, type), reg));
        };
        auto asDouble = [&](const auto& reg, int32_t index, JitType type) {
            auto src = payload(r8, index, type);
            if (type == JitType::INT) check(a.cvtsi2sd(reg, src));
            else check(a.movsd(reg, src));
        };
        auto finish = [&](JitStatus status) {
            check(a.mov(eax, static_cast<int32_t>(status)));
            check(a.ret());
        };

        for (size_t pc = 0; pc < function.instructions.size(); ++pc) {
            int32_t depth = function.stackDepth[pc];
            if (depth < 0) continue; // Unreachable instructions have no inferred types.
            check(a.bind(labels[pc]));
            const auto& ins = function.instructions[pc];
            const auto& step = plan.steps[pc];
            if (step.binding >= 0) check(a.mov(r11, qword_ptr(r10, step.binding * sizeof(Value*))));
            switch (ins.opcode) {
            case OpCode::PUSH:
                check(a.mov(payload(r8, depth, JitType::INT), ins.intOperand));
                break;
            case OpCode::PUSH_DOUBLE: {
                uint64_t bits;
                std::memcpy(&bits, &ins.doubleOperand, sizeof(bits));
                check(a.mov(rax, bits));
                check(a.mov(payload(r8, depth, JitType::DOUBLE), rax));
                break;
            }
            case OpCode::LOAD:
                copy(r8, depth, r9, ins.intOperand, step.left);
                break;
            case OpCode::STORE:
                copy(r9, ins.intOperand, r8, depth - 1, step.left);
                break;
            case OpCode::LOAD_GLOBAL:
            case OpCode::LOAD_IMPORT_GLOBAL:
            case OpCode::GET_FIELD:
                copy(r8, depth - (ins.opcode == OpCode::GET_FIELD), r11, 0, step.left);
                break;
            case OpCode::STORE_GLOBAL:
            case OpCode::SET_FIELD:
                copy(r11, 0, r8, depth - 1, step.left);
                break;
            case OpCode::POP:
                break;
            case OpCode::TO_DOUBLE:
                asDouble(xmm0, depth - 1, JitType::INT);
                check(a.movsd(payload(r8, depth - 1, JitType::DOUBLE), xmm0));
                break;
            case OpCode::ADD:
            case OpCode::SUB:
            case OpCode::MUL:
            case OpCode::DIV:
            case OpCode::GT: {
                const int32_t lhs = depth - 2, rhs = depth - 1;
                if (step.left == JitType::INT && step.right == JitType::INT) {
                    auto left = payload(r8, lhs, JitType::INT);
                    auto right = payload(r8, rhs, JitType::INT);
                    if (ins.opcode == OpCode::DIV) {
                        // Match the interpreter: widen first so INT_MIN / -1
                        // cannot trap, then retain the low 32 bits.
                        check(a.movsxd(rax, left));
                        check(a.movsxd(r11, right));
                        check(a.test(r11, r11));
                        check(a.jz(intZero));
                        check(a.cqo());
                        check(a.idiv(r11));
                    } else {
                        check(a.mov(eax, left));
                        if (ins.opcode == OpCode::ADD) check(a.add(eax, right));
                        else if (ins.opcode == OpCode::SUB) check(a.sub(eax, right));
                        else if (ins.opcode == OpCode::MUL) check(a.imul(eax, right));
                        else {
                            check(a.cmp(eax, right));
                            check(a.setg(al));
                            check(a.movzx(eax, al));
                        }
                    }
                    check(a.mov(left, eax));
                    break;
                }
                asDouble(xmm0, lhs, step.left);
                asDouble(xmm1, rhs, step.right);
                if (ins.opcode == OpCode::GT) {
                    check(a.ucomisd(xmm0, xmm1));
                    check(a.seta(al)); // Unordered comparisons (NaN) are false.
                    check(a.movzx(eax, al));
                    check(a.mov(payload(r8, lhs, JitType::INT), eax));
                    break;
                }
                if (ins.opcode == OpCode::ADD) check(a.addsd(xmm0, xmm1));
                else if (ins.opcode == OpCode::SUB) check(a.subsd(xmm0, xmm1));
                else if (ins.opcode == OpCode::MUL) check(a.mulsd(xmm0, xmm1));
                else {
                    check(a.movq(rax, xmm1));
                    check(a.shl(rax, 1)); // Both signed zeros, never NaN.
                    check(a.jz(doubleZero));
                    check(a.divsd(xmm0, xmm1));
                }
                check(a.movsd(payload(r8, lhs, JitType::DOUBLE), xmm0));
                break;
            }
            case OpCode::JMP:
                check(a.jmp(labels.at(ins.intOperand)));
                break;
            case OpCode::JMP_IF_FALSE:
                check(a.cmp(payload(r8, depth - 1, JitType::INT), 0));
                check(a.je(labels.at(ins.intOperand)));
                break;
            case OpCode::RETURN: {
                // The verifier proves a single result at slot zero. Intermediate
                // slots are private to this allocation-free native invocation.
                auto tag = function.returnType == ValueType::INT ? ValueTag::INT : ValueTag::DOUBLE;
                check(a.mov(byte_ptr(r8, offsetof(Value, tag)), static_cast<int>(tag)));
                check(a.mov(dword_ptr(frame, offsetof(FrameData, sp)), 1));
                finish(JitStatus::OK);
                break;
            }
            default:
                throw std::runtime_error("unsupported opcode in JIT plan");
            }
        }

        // Errors cross the native boundary as statuses, never as C++ exceptions.
        check(a.bind(intZero));
        finish(JitStatus::INT_ZERO);
        check(a.bind(doubleZero));
        finish(JitStatus::DOUBLE_ZERO);
        JitCode compiled = nullptr;
        check(runtime_.add(&compiled, &code));
        code_.push_back(compiled);
        return compiled;
    }

private:
    asmjit::JitRuntime runtime_;
    std::vector<JitCode> code_;
};
