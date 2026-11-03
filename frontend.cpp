#include "frontend.h"
#include <cstdio>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

struct yy_buffer_state;
using YY_BUFFER_STATE = yy_buffer_state*;

extern FILE* yyin;
extern int yyparse();
extern int yylineno;
extern std::unique_ptr<Program> g_program;
extern YY_BUFFER_STATE yy_scan_bytes(const char* bytes, int length);
extern void yy_delete_buffer(YY_BUFFER_STATE buffer);

static std::unique_ptr<Program> finishParse(int parseResult)
{
    if (parseResult != 0 || !g_program) {
        throw std::runtime_error("parse failed");
    }

    return std::move(g_program);
}

std::unique_ptr<Program> parseSourceFile(const std::string& filename)
{
    FILE* input = std::fopen(filename.c_str(), "r");

    if (!input) {
        throw std::runtime_error("cannot open source file: " + filename);
    }

    yyin = input;
    yylineno = 1;
    g_program.reset();

    try {
        int parseResult = yyparse();
        std::fclose(input);
        yyin = nullptr;
        return finishParse(parseResult);
    }
    catch (...) {
        std::fclose(input);
        yyin = nullptr;
        throw;
    }
}

std::unique_ptr<Program> parseSourceString(const std::string& source)
{
    if (source.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("source is too large");
    }

    yylineno = 1;
    g_program.reset();
    YY_BUFFER_STATE buffer = yy_scan_bytes(source.data(), static_cast<int>(source.size()));

    if (!buffer) {
        throw std::runtime_error("cannot create lexer buffer");
    }

    try {
        int parseResult = yyparse();
        yy_delete_buffer(buffer);
        return finishParse(parseResult);
    }
    catch (...) {
        yy_delete_buffer(buffer);
        throw;
    }
}
