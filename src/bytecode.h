#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Numeric tags are part of the binary format. Append new tags after the SVM6 set.
struct ValueType {
    enum Kind : uint8_t {
        INT = 1, DOUBLE, STRING, INT_ARRAY, DOUBLE_ARRAY, STRING_ARRAY, FUNCTION, INSTANCE,
        MODULE, CLASS, OBJECT, ARRAY, INT_MAP, STRING_MAP,
        DYNAMIC, ERROR, EMPTY_ARRAY // Compiler-only types.
    };

    ValueType(Kind kind = INT) : kind(kind) {}
    explicit ValueType(std::string name) : kind(INSTANCE), className(std::move(name)) {}

    bool operator==(Kind other) const { return kind == other; }
    bool operator!=(Kind other) const { return kind != other; }
    bool operator==(const ValueType& other) const {
        return kind == other.kind && element == other.element && className == other.className;
    }
    bool operator!=(const ValueType& other) const { return !(*this == other); }

    Kind kind;
    Kind element = INT;
    std::string className;

    bool isMap() const { return kind == INT_MAP || kind == STRING_MAP; }
    bool isArray() const { return kind == ARRAY || kind == INT_ARRAY || kind == DOUBLE_ARRAY || kind == STRING_ARRAY; }
    bool isContainer() const { return isMap() || isArray(); }
    ValueType keyType() const { return kind == STRING_MAP ? STRING : INT; }

    ValueType elementType() const {
        if (kind == INT_ARRAY) return INT;
        if (kind == DOUBLE_ARRAY) return DOUBLE;
        if (kind == STRING_ARRAY) return STRING;
        if (!isContainer()) throw std::runtime_error("expected array or map");
        return element == INSTANCE ? ValueType(className) : ValueType(element);
    }

    static ValueType container(Kind kind, const ValueType& item) {
        if (item.isContainer() || item == FUNCTION || item.kind >= DYNAMIC) {
            throw std::runtime_error("unsupported container element type");
        }
        if (kind == ARRAY) {
            if (item == INT) return INT_ARRAY;
            if (item == DOUBLE) return DOUBLE_ARRAY;
            if (item == STRING) return STRING_ARRAY;
        }
        ValueType result(kind);
        result.element = item.kind;
        result.className = item.className;
        return result;
    }
};

enum class BindingKind : uint8_t {
    FUNCTION = 1, NATIVE, GLOBAL, CLASS, MODULE
};

inline ValueType parseValueType(const std::string& text, int line = 0)
{
    if (text.size() > 2 && text[1] == ':' && (text[0] == 'A' || text[0] == 'K' || text[0] == 'V')) {
        auto kind = text[0] == 'A' ? ValueType::ARRAY : text[0] == 'K' ? ValueType::INT_MAP : ValueType::STRING_MAP;
        return ValueType::container(kind, parseValueType(text.substr(2), line));
    }
    if (text == "M") return ValueType::MODULE;
    if (text == "T") return ValueType::CLASS;
    if (text == "O") return ValueType::OBJECT;
    if (text == "I") return ValueType::INT;
    if (text == "D") return ValueType::DOUBLE;
    if (text == "S") return ValueType::STRING;
    if (text == "IA") return ValueType::INT_ARRAY;
    if (text == "DA") return ValueType::DOUBLE_ARRAY;
    if (text == "SA") return ValueType::STRING_ARRAY;
    if (text == "F") return ValueType::FUNCTION;
    if (text.size() > 2 && text.compare(0, 2, "C:") == 0) return ValueType(text.substr(2));
    throw std::runtime_error("line " + std::to_string(line) + ": invalid runtime type: " + text);
}

struct FieldInfo {
    ValueType type;
    std::string name;
    int line = 0;
};

struct ClassLayout {
    std::string name;
    std::vector<FieldInfo> fields;
};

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
    PUSH_IMPORT_FUNCTION,
    NEW_OBJECT,
    GET_FIELD,
    SET_FIELD,
    PUSH_NULL,
    CHECK_RECEIVER,
    PUSH_CLASS,
    PUSH_IMPORT,
    CONSTRUCT,
    GET_MEMBER,
    SET_MEMBER,
    INVOKE,
    CHECK_TYPE,
    SET_DYNAMIC_INDEX,
    NEW_CONTAINER,
    CONTAINER_CALL,
    LENGTH,
    SCHEDULE_TIMEOUT,
    SCHEDULE_INTERVAL,
    CANCEL_TIMER,
    TRY_BEGIN,
    TRY_END,
    THROW,
    COLLECT_GARBAGE
};

inline bool hasCountAndString(OpCode op)
{
    return op == OpCode::INVOKE || op == OpCode::NEW_CONTAINER || op == OpCode::CONTAINER_CALL ||
        op == OpCode::SCHEDULE_TIMEOUT || op == OpCode::SCHEDULE_INTERVAL;
}

inline bool hasStringOperand(OpCode op)
{
    return op == OpCode::PUSH_STRING || op == OpCode::GET_MEMBER || op == OpCode::SET_MEMBER ||
        hasCountAndString(op) || op == OpCode::CHECK_TYPE;
}

inline OpCode parseOpcode(const std::string& name)
{
    if (name == "NEW_CONTAINER") return OpCode::NEW_CONTAINER;
    if (name == "CONTAINER_CALL") return OpCode::CONTAINER_CALL;
    if (name == "LENGTH") return OpCode::LENGTH;
    if (name == "SCHEDULE_TIMEOUT") return OpCode::SCHEDULE_TIMEOUT;
    if (name == "SCHEDULE_INTERVAL") return OpCode::SCHEDULE_INTERVAL;
    if (name == "CANCEL_TIMER") return OpCode::CANCEL_TIMER;
    if (name == "TRY_BEGIN") return OpCode::TRY_BEGIN;
    if (name == "TRY_END") return OpCode::TRY_END;
    if (name == "COLLECT_GARBAGE") return OpCode::COLLECT_GARBAGE;
    if (name == "THROW") return OpCode::THROW;
    if (name == "PUSH_CLASS") return OpCode::PUSH_CLASS;
    if (name == "PUSH_IMPORT") return OpCode::PUSH_IMPORT;
    if (name == "CONSTRUCT") return OpCode::CONSTRUCT;
    if (name == "GET_MEMBER") return OpCode::GET_MEMBER;
    if (name == "SET_MEMBER") return OpCode::SET_MEMBER;
    if (name == "INVOKE") return OpCode::INVOKE;
    if (name == "CHECK_TYPE") return OpCode::CHECK_TYPE;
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
    if (name == "SET_DYNAMIC_INDEX") return OpCode::SET_DYNAMIC_INDEX;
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
    if (name == "NEW_OBJECT") return OpCode::NEW_OBJECT;
    if (name == "GET_FIELD") return OpCode::GET_FIELD;
    if (name == "SET_FIELD") return OpCode::SET_FIELD;
    if (name == "CHECK_RECEIVER") return OpCode::CHECK_RECEIVER;
    if (name == "PUSH_NULL") return OpCode::PUSH_NULL;
    throw std::runtime_error("unknown opcode: " + name);
}
