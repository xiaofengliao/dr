%option noyywrap yylineno nodefault nounput

%{
#include "parser.tab.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

extern int yylineno;
#define YY_USER_ACTION yylloc.first_line = yylloc.last_line = yylineno;

static std::runtime_error lexError(const std::string& message)
{
    return std::runtime_error("lex error at line " + std::to_string(yylineno) + ": " + message);
}

static char* copyText(const std::string& text)
{
    char* result = static_cast<char*>(std::malloc(text.size() + 1));

    if (!result) {
        throw std::bad_alloc();
    }

    std::memcpy(result, text.c_str(), text.size() + 1);
    return result;
}

static std::string decodeString(const char* text, int length)
{
    std::string result;

    for (int i = 1; i < length - 1; ++i) {
        char c = text[i];

        if (c != '\\') {
            result.push_back(c);
            continue;
        }

        if (++i >= length - 1) {
            throw lexError("unfinished string escape");
        }

        switch (text[i]) {
        case 'n': result.push_back('\n'); break;
        case 't': result.push_back('\t'); break;
        case '"': result.push_back('"'); break;
        case '\\': result.push_back('\\'); break;
        default: throw lexError(std::string("unsupported string escape: ") + text[i]);
        }
    }

    return result;
}
%}

%%

[ \t\r]+                       ;
\n                             ;
"//"[^\n]*                    ;

"map"                          return MAP;
"try"                          return TRY;
"catch"                        return CATCH;
"throw"                        return THROW;
\[[ \t\r\n]*\]                 return BRACKETS;
"as"                           return AS;
"module"                       return MODULE;
"type"                         return TYPE;
"object"                       return OBJECT;
"class"                        return CLASS;
"new"                          return NEW;
"this"                         return THIS;
"int"                          return INT;
"double"                       return DOUBLE;
"string"                       return STRING;
"while"                        return WHILE;
"if"                           return IF;
"else"                         return ELSE;
"return"                       return RETURN;
"print"                        return PRINT;
"native"                       return NATIVE;
"from"                         return FROM;
"symbol"                       return SYMBOL;
"import"                       return IMPORT;
"export"                       return EXPORT;

(([0-9]+\.[0-9]*)|([0-9]*\.[0-9]+))([eE][+-]?[0-9]+)? {
    yylval.doubleValue = std::stod(yytext);
    return DOUBLE_NUMBER;
}

[0-9]+                         {
    long long value = std::stoll(yytext);

    if (value < std::numeric_limits<int32_t>::min() || value > std::numeric_limits<int32_t>::max()) {
        throw lexError("integer literal out of range");
    }

    yylval.intValue = static_cast<int32_t>(value);
    return NUMBER;
}

\"([^\"\\]|\\.)*\"            {
    yylval.text = copyText(decodeString(yytext, yyleng));
    return STRING_LITERAL;
}

[a-zA-Z_][a-zA-Z0-9_]*         {
    yylval.text = copyText(yytext);
    return IDENTIFIER;
}

[.(){}\[\];,=+<>*/]              return yytext[0];
"-"                            return '-';

.                              throw lexError(std::string("unexpected character: ") + yytext[0]);

%%
