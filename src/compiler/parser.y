%code requires {
#include "ast.h"
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

// Keep YYSTYPE trivial. Only a named class owns a token buffer.
struct ParsedType {
    ValueType::Kind kind;
    char* name;

    ValueType take() {
        if (!name) return kind;
        ValueType type{std::string(name)};
        std::free(name);
        return type;
    }
};
}

%{
#include "ast.h"
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>

extern int yylex();
void yyerror(const char* message);

std::unique_ptr<Program> g_program;

static std::string takeText(char* text)
{
    std::string value(text);
    std::free(text);
    return value;
}
%}

%define parse.error verbose
%locations

%union {
    int32_t intValue;
    double doubleValue;
    char* text;
    ParsedType type;
    ClassDecl* classDecl;
    FunctionDecl* function;
    Expr* expr;
    Stmt* stmt;
    BlockStmt* block;
    TopLevelDecl* declaration;
    std::vector<Parameter>* parameters;
    std::vector<Expr*>* arguments;
    std::vector<Stmt*>* statements;
    std::vector<TopLevelDecl*>* declarations;
    std::vector<std::string>* names;
}

%token <intValue> NUMBER
%token <doubleValue> DOUBLE_NUMBER
%token <text> IDENTIFIER STRING_LITERAL
%token CLASS NEW THIS
%token INT DOUBLE STRING WHILE IF ELSE RETURN PRINT NATIVE FROM SYMBOL IMPORT EXPORT

%type <type> type
%type <classDecl> class_body
%type <expr> expression primary atom
%type <stmt> statement
%type <block> block
%type <function> function
%type <declaration> declaration native_declaration global_declaration import_declaration exportable_declaration
%type <parameters> parameter_list parameter_list_opt
%type <arguments> argument_list argument_list_opt
%type <statements> statement_list
%type <declarations> declaration_list
%type <names> import_name_list

%left '>'
%left '+' '-'
%left '*' '/'

%start program

%%

program
    : declaration_list {
        g_program = std::make_unique<Program>($1);
    }
    ;

declaration_list
    : declaration {
        $$ = new std::vector<TopLevelDecl*>();
        $$->push_back($1);
    }
    | declaration_list declaration {
        $$ = $1;
        $$->push_back($2);
    }
    ;

declaration
    : exportable_declaration {
        $$ = $1;
    }
    | EXPORT exportable_declaration {
        $2->exported = true;
        $$ = $2;
    }
    | class_body '}' {
        $$ = $1;
    }
    | import_declaration {
        $$ = $1;
    }
    ;

class_body
    : CLASS IDENTIFIER '{' {
        $$ = new ClassDecl();
        $$->layout.name = takeText($2);
        $$->line = @1.first_line;
    }
    | class_body type IDENTIFIER ';' {
        $$ = $1;
        $$->layout.fields.push_back({$2.take(), takeText($3), @2.first_line});
    }
    | class_body function {
        $$ = $1;
        $$->addMethod($2);
    }
    | class_body IDENTIFIER '(' parameter_list_opt ')' block {
        $$ = $1;
        std::string name = takeText($2);
        auto* ctor = new FunctionDecl(ValueType(name), name, $4, $6);
        ctor->line = @2.first_line;
        ctor->constructor = true;
        $$->addMethod(ctor);
    }
    ;

exportable_declaration
    : function {
        $$ = $1;
    }
    | native_declaration {
        $$ = $1;
    }
    | global_declaration {
        $$ = $1;
    }
    ;

import_declaration
    : IMPORT '{' import_name_list '}' FROM STRING_LITERAL ';' {
        $$ = new ImportDecl($3, takeText($6));
        $$->line = @1.first_line;
    }
    ;

import_name_list
    : IDENTIFIER {
        $$ = new std::vector<std::string>();
        $$->push_back(takeText($1));
    }
    | import_name_list ',' IDENTIFIER {
        $$ = $1;
        $$->push_back(takeText($3));
    }
    ;

function
    : type IDENTIFIER '(' parameter_list_opt ')' block {
        $$ = new FunctionDecl($1.take(), takeText($2), $4, $6);
        $$->line = @1.first_line;
    }
    ;

native_declaration
    : NATIVE type IDENTIFIER '(' parameter_list_opt ')' FROM STRING_LITERAL SYMBOL STRING_LITERAL ';' {
        $$ = new NativeDecl($2.take(), takeText($3), $5, takeText($8), takeText($10));
        $$->line = @1.first_line;
    }
    ;

global_declaration
    : type IDENTIFIER ';' {
        $$ = new GlobalDecl($1.take(), takeText($2), nullptr);
        $$->line = @1.first_line;
    }
    | type IDENTIFIER '=' expression ';' {
        $$ = new GlobalDecl($1.take(), takeText($2), $4);
        $$->line = @1.first_line;
    }
    ;

type
    : IDENTIFIER {
        $$ = {ValueType::INSTANCE, $1};
    }
    | INT {
        $$ = {ValueType::INT, nullptr};
    }
    | DOUBLE {
        $$ = {ValueType::DOUBLE, nullptr};
    }
    | STRING {
        $$ = {ValueType::STRING, nullptr};
    }
    | INT '[' ']' {
        $$ = {ValueType::INT_ARRAY, nullptr};
    }
    | DOUBLE '[' ']' {
        $$ = {ValueType::DOUBLE_ARRAY, nullptr};
    }
    | STRING '[' ']' {
        $$ = {ValueType::STRING_ARRAY, nullptr};
    }
    ;

parameter_list_opt
    : %empty {
        $$ = new std::vector<Parameter>();
    }
    | parameter_list {
        $$ = $1;
    }
    ;

parameter_list
    : type IDENTIFIER {
        $$ = new std::vector<Parameter>();
        $$->push_back({$1.take(), takeText($2), @1.first_line});
    }
    | parameter_list ',' type IDENTIFIER {
        $$ = $1;
        $$->push_back({$3.take(), takeText($4), @3.first_line});
    }
    ;

block
    : '{' statement_list '}' {
        $$ = new BlockStmt($2);
        $$->line = @1.first_line;
    }
    ;

statement_list
    : %empty {
        $$ = new std::vector<Stmt*>();
    }
    | statement_list statement {
        $$ = $1;
        $$->push_back($2);
    }
    ;

statement
    : type IDENTIFIER ';' {
        $$ = new VarDeclStmt($1.take(), takeText($2), nullptr);
        $$->line = @1.first_line;
    }
    | type IDENTIFIER '=' expression ';' {
        $$ = new VarDeclStmt($1.take(), takeText($2), $4);
        $$->line = @1.first_line;
    }
    | primary '=' expression ';' {
        $$ = new AssignStmt($1, $3);
        $$->line = @1.first_line;
    }
    | WHILE '(' expression ')' block {
        $$ = new WhileStmt($3, $5);
        $$->line = @1.first_line;
    }
    | IF '(' expression ')' block {
        $$ = new IfStmt($3, $5, nullptr);
        $$->line = @1.first_line;
    }
    | IF '(' expression ')' block ELSE block {
        $$ = new IfStmt($3, $5, $7);
        $$->line = @1.first_line;
    }
    | RETURN expression ';' {
        $$ = new ReturnStmt($2);
        $$->line = @1.first_line;
    }
    | PRINT '(' expression ')' ';' {
        $$ = new PrintStmt($3);
        $$->line = @1.first_line;
    }
    | expression ';' {
        $$ = new ExprStmt($1);
        $$->line = @1.first_line;
    }
    ;

expression
    : expression '+' expression {
        $$ = new BinaryExpr(BinaryOp::ADD, $1, $3);
        $$->line = @2.first_line;
    }
    | expression '-' expression {
        $$ = new BinaryExpr(BinaryOp::SUB, $1, $3);
        $$->line = @2.first_line;
    }
    | expression '*' expression {
        $$ = new BinaryExpr(BinaryOp::MUL, $1, $3);
        $$->line = @2.first_line;
    }
    | expression '/' expression {
        $$ = new BinaryExpr(BinaryOp::DIV, $1, $3);
        $$->line = @2.first_line;
    }
    | expression '>' expression {
        $$ = new BinaryExpr(BinaryOp::GT, $1, $3);
        $$->line = @2.first_line;
    }
    | primary {
        $$ = $1;
    }
    ;

primary
    : atom {
        $$ = $1;
    }
    | primary '.' IDENTIFIER {
        $$ = new FieldExpr($1, takeText($3));
        $$->line = @2.first_line;
    }
    | primary '.' IDENTIFIER '(' argument_list_opt ')' {
        $$ = new CallExpr(takeText($3), $5, $1);
        $$->line = @2.first_line;
    }
    | primary '[' expression ']' {
        $$ = new IndexExpr($1, $3);
        $$->line = @2.first_line;
    }
    ;

atom
    : NEW IDENTIFIER '(' argument_list_opt ')' {
        $$ = new NewExpr(takeText($2), $4);
        $$->line = @1.first_line;
    }
    | THIS {
        $$ = new VariableExpr("this");
        $$->line = @1.first_line;
    }
    | NUMBER {
        $$ = new NumberExpr($1);
        $$->line = @1.first_line;
    }
    | DOUBLE_NUMBER {
        $$ = new DoubleExpr($1);
        $$->line = @1.first_line;
    }
    | STRING_LITERAL {
        $$ = new StringExpr(takeText($1));
        $$->line = @1.first_line;
    }
    | IDENTIFIER {
        $$ = new VariableExpr(takeText($1));
        $$->line = @1.first_line;
    }
    | IDENTIFIER '(' argument_list_opt ')' {
        $$ = new CallExpr(takeText($1), $3);
        $$->line = @1.first_line;
    }
    | '[' argument_list ']' {
        $$ = new ArrayLiteralExpr($2);
        $$->line = @1.first_line;
    }
    | '(' expression ')' {
        $$ = $2;
    }
    ;

argument_list_opt
    : %empty {
        $$ = new std::vector<Expr*>();
    }
    | argument_list {
        $$ = $1;
    }
    ;

argument_list
    : expression {
        $$ = new std::vector<Expr*>();
        $$->push_back($1);
    }
    | argument_list ',' expression {
        $$ = $1;
        $$->push_back($3);
    }
    ;

%%

void yyerror(const char* message)
{
    throw std::runtime_error("parse error at line " + std::to_string(yylloc.first_line) + ": " + message);
}
