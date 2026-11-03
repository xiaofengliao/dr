#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

enum class ValueType {
    INT,
    DOUBLE,
    STRING,
    INT_ARRAY,
    DOUBLE_ARRAY,
    STRING_ARRAY,
    FUNCTION
};

enum class BinaryOp {
    ADD,
    SUB,
    MUL,
    DIV,
    GT
};

struct Expr {
    int line = 0;
    virtual ~Expr() = default;
};

struct NumberExpr : Expr {
    explicit NumberExpr(int32_t value) : value(value) {}
    int32_t value;
};

struct DoubleExpr : Expr {
    explicit DoubleExpr(double value) : value(value) {}
    double value;
};

struct StringExpr : Expr {
    explicit StringExpr(std::string value) : value(std::move(value)) {}
    std::string value;
};

struct VariableExpr : Expr {
    explicit VariableExpr(std::string name) : name(std::move(name)) {}
    std::string name;
};

struct BinaryExpr : Expr {
    BinaryExpr(BinaryOp op, Expr* left, Expr* right) : op(op), left(left), right(right) {}
    BinaryOp op;
    std::unique_ptr<Expr> left;
    std::unique_ptr<Expr> right;
};

struct CallExpr : Expr {
    CallExpr(std::string name, std::vector<Expr*>* arguments) : name(std::move(name)) {
        for (Expr* argument : *arguments) {
            this->arguments.emplace_back(argument);
        }
        delete arguments;
    }

    std::string name;
    std::vector<std::unique_ptr<Expr>> arguments;
};

struct ArrayLiteralExpr : Expr {
    explicit ArrayLiteralExpr(std::vector<Expr*>* elements) {
        for (Expr* element : *elements) {
            this->elements.emplace_back(element);
        }
        delete elements;
    }

    std::vector<std::unique_ptr<Expr>> elements;
};

struct IndexExpr : Expr {
    IndexExpr(Expr* array, Expr* index) : array(array), index(index) {}
    std::unique_ptr<Expr> array;
    std::unique_ptr<Expr> index;
};

struct Stmt {
    int line = 0;
    virtual ~Stmt() = default;
};

struct BlockStmt : Stmt {
    explicit BlockStmt(std::vector<Stmt*>* statements) {
        for (Stmt* statement : *statements) {
            this->statements.emplace_back(statement);
        }
        delete statements;
    }

    std::vector<std::unique_ptr<Stmt>> statements;
};

struct VarDeclStmt : Stmt {
    VarDeclStmt(ValueType type, std::string name, Expr* initializer)
        : type(type), name(std::move(name)), initializer(initializer) {}

    ValueType type;
    std::string name;
    std::unique_ptr<Expr> initializer;
};

struct AssignStmt : Stmt {
    AssignStmt(std::string name, Expr* value) : name(std::move(name)), value(value) {}
    std::string name;
    std::unique_ptr<Expr> value;
};

struct IndexAssignStmt : Stmt {
    IndexAssignStmt(std::string name, Expr* index, Expr* value)
        : name(std::move(name)), index(index), value(value) {}

    std::string name;
    std::unique_ptr<Expr> index;
    std::unique_ptr<Expr> value;
};

struct WhileStmt : Stmt {
    WhileStmt(Expr* condition, BlockStmt* body) : condition(condition), body(body) {}
    std::unique_ptr<Expr> condition;
    std::unique_ptr<BlockStmt> body;
};

struct IfStmt : Stmt {
    IfStmt(Expr* condition, BlockStmt* thenBlock, BlockStmt* elseBlock)
        : condition(condition), thenBlock(thenBlock), elseBlock(elseBlock) {}

    std::unique_ptr<Expr> condition;
    std::unique_ptr<BlockStmt> thenBlock;
    std::unique_ptr<BlockStmt> elseBlock;
};

struct ReturnStmt : Stmt {
    explicit ReturnStmt(Expr* value) : value(value) {}
    std::unique_ptr<Expr> value;
};

struct PrintStmt : Stmt {
    explicit PrintStmt(Expr* value) : value(value) {}
    std::unique_ptr<Expr> value;
};

struct ExprStmt : Stmt {
    explicit ExprStmt(Expr* value) : value(value) {}
    std::unique_ptr<Expr> value;
};

struct Parameter {
    ValueType type;
    std::string name;
    int line = 0;
};

struct TopLevelDecl {
    int line = 0;
    bool exported = false;
    virtual ~TopLevelDecl() = default;
};

struct ImportDecl : TopLevelDecl {
    ImportDecl(std::vector<std::string>* names, std::string source)
        : names(std::move(*names)), source(std::move(source)) {
        delete names;
    }

    std::vector<std::string> names;
    std::string source;
};

struct GlobalDecl : TopLevelDecl {
    GlobalDecl(ValueType type, std::string name, Expr* initializer)
        : type(type), name(std::move(name)), initializer(initializer) {}

    ValueType type;
    std::string name;
    std::unique_ptr<Expr> initializer;
};

struct FunctionDecl : TopLevelDecl {
    FunctionDecl(ValueType returnType, std::string name, std::vector<Parameter>* parameters, BlockStmt* body)
        : returnType(returnType), name(std::move(name)), parameters(std::move(*parameters)), body(body) {
        delete parameters;
    }

    ValueType returnType;
    std::string name;
    std::vector<Parameter> parameters;
    std::unique_ptr<BlockStmt> body;
};

struct NativeDecl : TopLevelDecl {
    NativeDecl(ValueType returnType, std::string name, std::vector<Parameter>* parameters,
        std::string library, std::string symbol)
        : returnType(returnType), name(std::move(name)), parameters(std::move(*parameters)),
          library(std::move(library)), symbol(std::move(symbol)) {
        delete parameters;
    }

    ValueType returnType;
    std::string name;
    std::vector<Parameter> parameters;
    std::string library;
    std::string symbol;
};

struct Program {
    explicit Program(std::vector<TopLevelDecl*>* declarations) {
        for (TopLevelDecl* declaration : *declarations) {
            this->declarations.emplace_back(declaration);
        }
        delete declarations;
    }

    std::vector<std::unique_ptr<TopLevelDecl>> declarations;
};
