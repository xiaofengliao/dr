#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Numeric tags are part of the binary format. Append new tags after the SVM6 set.
struct ValueType {
    enum Kind : uint8_t {
        INT = 1, DOUBLE, STRING, INT_ARRAY, DOUBLE_ARRAY, STRING_ARRAY, FUNCTION, INSTANCE
    };

    ValueType(Kind kind = INT) : kind(kind) {}
    explicit ValueType(std::string name) : kind(INSTANCE), className(std::move(name)) {}

    bool operator==(Kind other) const { return kind == other; }
    bool operator!=(Kind other) const { return kind != other; }
    bool operator==(const ValueType& other) const {
        return kind == other.kind && className == other.className;
    }
    bool operator!=(const ValueType& other) const { return !(*this == other); }

    Kind kind;
    std::string className;
};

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
    CHECK_RECEIVER
};

inline OpCode parseOpcode(const std::string& name)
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
    if (name == "NEW_OBJECT") return OpCode::NEW_OBJECT;
    if (name == "GET_FIELD") return OpCode::GET_FIELD;
    if (name == "SET_FIELD") return OpCode::SET_FIELD;
    if (name == "CHECK_RECEIVER") return OpCode::CHECK_RECEIVER;
    if (name == "PUSH_NULL") return OpCode::PUSH_NULL;
    throw std::runtime_error("unknown opcode: " + name);
}
