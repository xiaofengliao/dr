/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 0

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1




/* First part of user prologue.  */
#line 8 "parser.y"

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

#line 91 "parser.tab.cpp"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "parser.tab.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_NUMBER = 3,                     /* NUMBER  */
  YYSYMBOL_DOUBLE_NUMBER = 4,              /* DOUBLE_NUMBER  */
  YYSYMBOL_IDENTIFIER = 5,                 /* IDENTIFIER  */
  YYSYMBOL_STRING_LITERAL = 6,             /* STRING_LITERAL  */
  YYSYMBOL_INT = 7,                        /* INT  */
  YYSYMBOL_DOUBLE = 8,                     /* DOUBLE  */
  YYSYMBOL_STRING = 9,                     /* STRING  */
  YYSYMBOL_WHILE = 10,                     /* WHILE  */
  YYSYMBOL_IF = 11,                        /* IF  */
  YYSYMBOL_ELSE = 12,                      /* ELSE  */
  YYSYMBOL_RETURN = 13,                    /* RETURN  */
  YYSYMBOL_PRINT = 14,                     /* PRINT  */
  YYSYMBOL_NATIVE = 15,                    /* NATIVE  */
  YYSYMBOL_FROM = 16,                      /* FROM  */
  YYSYMBOL_SYMBOL = 17,                    /* SYMBOL  */
  YYSYMBOL_IMPORT = 18,                    /* IMPORT  */
  YYSYMBOL_EXPORT = 19,                    /* EXPORT  */
  YYSYMBOL_20_ = 20,                       /* '>'  */
  YYSYMBOL_21_ = 21,                       /* '+'  */
  YYSYMBOL_22_ = 22,                       /* '-'  */
  YYSYMBOL_23_ = 23,                       /* '*'  */
  YYSYMBOL_24_ = 24,                       /* '/'  */
  YYSYMBOL_25_ = 25,                       /* '{'  */
  YYSYMBOL_26_ = 26,                       /* '}'  */
  YYSYMBOL_27_ = 27,                       /* ';'  */
  YYSYMBOL_28_ = 28,                       /* ','  */
  YYSYMBOL_29_ = 29,                       /* '('  */
  YYSYMBOL_30_ = 30,                       /* ')'  */
  YYSYMBOL_31_ = 31,                       /* '='  */
  YYSYMBOL_32_ = 32,                       /* '['  */
  YYSYMBOL_33_ = 33,                       /* ']'  */
  YYSYMBOL_YYACCEPT = 34,                  /* $accept  */
  YYSYMBOL_program = 35,                   /* program  */
  YYSYMBOL_declaration_list = 36,          /* declaration_list  */
  YYSYMBOL_declaration = 37,               /* declaration  */
  YYSYMBOL_exportable_declaration = 38,    /* exportable_declaration  */
  YYSYMBOL_import_declaration = 39,        /* import_declaration  */
  YYSYMBOL_import_name_list = 40,          /* import_name_list  */
  YYSYMBOL_function = 41,                  /* function  */
  YYSYMBOL_native_declaration = 42,        /* native_declaration  */
  YYSYMBOL_global_declaration = 43,        /* global_declaration  */
  YYSYMBOL_type = 44,                      /* type  */
  YYSYMBOL_parameter_list_opt = 45,        /* parameter_list_opt  */
  YYSYMBOL_parameter_list = 46,            /* parameter_list  */
  YYSYMBOL_block = 47,                     /* block  */
  YYSYMBOL_statement_list = 48,            /* statement_list  */
  YYSYMBOL_statement = 49,                 /* statement  */
  YYSYMBOL_expression = 50,                /* expression  */
  YYSYMBOL_primary = 51,                   /* primary  */
  YYSYMBOL_atom = 52,                      /* atom  */
  YYSYMBOL_argument_list_opt = 53,         /* argument_list_opt  */
  YYSYMBOL_argument_list = 54              /* argument_list  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_uint8 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#define YY_ASSERT(E) ((void) (0 && (E)))

#if 1

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_USE_ALLOCA
#  if YYSTACK_USE_ALLOCA
#   ifdef __GNUC__
#    define YYSTACK_ALLOC __builtin_alloca
#   elif defined __BUILTIN_VA_ARG_INCR
#    include <alloca.h> /* INFRINGES ON USER NAME SPACE */
#   elif defined _AIX
#    define YYSTACK_ALLOC __alloca
#   elif defined _MSC_VER
#    include <malloc.h> /* INFRINGES ON USER NAME SPACE */
#    define alloca _alloca
#   else
#    define YYSTACK_ALLOC alloca
#    if ! defined _ALLOCA_H && ! defined EXIT_SUCCESS
#     include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
      /* Use EXIT_SUCCESS as a witness for stdlib.h.  */
#     ifndef EXIT_SUCCESS
#      define EXIT_SUCCESS 0
#     endif
#    endif
#   endif
#  endif
# endif

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
#endif /* 1 */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL \
             && defined YYSTYPE_IS_TRIVIAL && YYSTYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
  YYLTYPE yyls_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE) \
             + YYSIZEOF (YYLTYPE)) \
      + 2 * YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  22
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   196

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  34
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  21
/* YYNRULES -- Number of rules.  */
#define YYNRULES  59
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  133

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   274


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_int8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
      29,    30,    23,    21,    28,    22,     2,    24,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,    27,
       2,    31,    20,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,    32,     2,    33,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    25,     2,    26,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,    72,    72,    78,    82,    89,    92,    96,   102,   105,
     108,   114,   121,   125,   132,   139,   146,   150,   157,   160,
     163,   166,   169,   172,   178,   181,   187,   191,   198,   205,
     208,   215,   219,   223,   227,   231,   235,   239,   243,   247,
     251,   258,   262,   266,   270,   274,   278,   284,   287,   294,
     298,   302,   306,   310,   314,   318,   324,   327,   333,   337
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if 1
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

/* YYTNAME[SYMBOL-NUM] -- String name of the symbol SYMBOL-NUM.
   First, the terminals, then, starting at YYNTOKENS, nonterminals.  */
static const char *const yytname[] =
{
  "\"end of file\"", "error", "\"invalid token\"", "NUMBER",
  "DOUBLE_NUMBER", "IDENTIFIER", "STRING_LITERAL", "INT", "DOUBLE",
  "STRING", "WHILE", "IF", "ELSE", "RETURN", "PRINT", "NATIVE", "FROM",
  "SYMBOL", "IMPORT", "EXPORT", "'>'", "'+'", "'-'", "'*'", "'/'", "'{'",
  "'}'", "';'", "','", "'('", "')'", "'='", "'['", "']'", "$accept",
  "program", "declaration_list", "declaration", "exportable_declaration",
  "import_declaration", "import_name_list", "function",
  "native_declaration", "global_declaration", "type", "parameter_list_opt",
  "parameter_list", "block", "statement_list", "statement", "expression",
  "primary", "atom", "argument_list_opt", "argument_list", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-119)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-1)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
      91,   -10,    -7,    -1,    54,     9,    49,    37,    91,  -119,
    -119,  -119,  -119,  -119,  -119,    44,    26,    32,    33,    48,
      68,  -119,  -119,  -119,    23,  -119,  -119,  -119,    51,  -119,
      12,  -119,    54,    42,    54,    65,    77,    79,    56,    59,
    -119,  -119,    60,  -119,    42,    42,   124,    58,  -119,    67,
     101,  -119,  -119,    83,    54,    42,    92,   172,   -27,    42,
      42,    42,    42,    42,  -119,    42,    95,    96,  -119,  -119,
     119,   109,    98,  -119,    42,  -119,    80,    20,    20,  -119,
    -119,    55,   134,  -119,    10,  -119,  -119,   172,  -119,   125,
     -22,   112,   120,    42,   121,  -119,   152,  -119,   132,   159,
      42,    42,    42,    42,   140,    42,   -23,  -119,   131,   148,
      72,    97,   108,  -119,   113,  -119,    42,  -119,  -119,    94,
      83,    83,   139,   156,    42,  -119,   161,  -119,  -119,   164,
      83,  -119,  -119
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int8 yydefact[] =
{
       0,    18,    19,    20,     0,     0,     0,     0,     2,     3,
       5,     7,     8,     9,    10,     0,     0,     0,     0,     0,
       0,     6,     1,     4,     0,    21,    22,    23,     0,    12,
       0,    16,    24,     0,    24,     0,     0,     0,     0,    25,
      49,    50,    52,    51,     0,     0,     0,    46,    47,     0,
       0,    13,    26,     0,     0,    56,     0,    58,     0,     0,
       0,     0,     0,     0,    17,     0,     0,     0,    29,    14,
       0,     0,    57,    55,     0,    54,    45,    41,    42,    43,
      44,     0,     0,    11,     0,    27,    53,    59,    48,     0,
      52,     0,     0,     0,     0,    28,     0,    30,     0,     0,
       0,     0,     0,     0,     0,     0,     0,    40,     0,     0,
       0,     0,     0,    38,     0,    31,     0,    15,    33,     0,
       0,     0,     0,     0,     0,    35,    36,    39,    32,     0,
       0,    34,    37
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -119,  -119,  -119,   166,   175,  -119,  -119,  -119,  -119,  -119,
       1,   155,  -119,  -118,  -119,  -119,   -33,  -119,  -119,  -119,
     127
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int8 yydefgoto[] =
{
       0,     7,     8,     9,    10,    11,    30,    12,    13,    14,
      15,    38,    39,    69,    84,    97,    57,    47,    48,    71,
      58
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_uint8 yytable[] =
{
      46,    74,   125,   126,   115,    19,    75,    55,   116,   100,
     101,    56,   132,    40,    41,    90,    43,     1,     2,     3,
      91,    92,    16,    93,    94,    17,    76,    77,    78,    79,
      80,    18,    81,    37,    20,    37,    95,    22,    35,    44,
      36,    87,    45,    62,    63,    40,    41,    42,    43,    24,
      31,    98,    32,    28,    33,    70,     1,     2,     3,    25,
     104,     1,     2,     3,     4,    26,    27,   109,   110,   111,
     112,    44,   114,    29,    45,    59,    60,    61,    62,    63,
      34,    50,    51,   123,    52,    96,    53,    54,    88,    55,
      65,   129,    59,    60,    61,    62,    63,    66,     1,     2,
       3,    60,    61,    62,    63,   119,     4,    67,    68,     5,
       6,    82,    59,    60,    61,    62,    63,    59,    60,    61,
      62,    63,    73,    83,    85,   124,    74,   120,    59,    60,
      61,    62,    63,    59,    60,    61,    62,    63,   121,    86,
      89,   102,    99,   122,    59,    60,    61,    62,    63,   103,
     105,    64,    59,    60,    61,    62,    63,   106,   117,   107,
      59,    60,    61,    62,    63,   108,   127,   113,    59,    60,
      61,    62,    63,   130,    23,   118,    59,    60,    61,    62,
      63,    21,    72,   128,    59,    60,    61,    62,    63,    49,
       0,   131,    59,    60,    61,    62,    63
};

static const yytype_int16 yycheck[] =
{
      33,    28,   120,   121,    27,     4,    33,    29,    31,    31,
      32,    44,   130,     3,     4,     5,     6,     7,     8,     9,
      10,    11,    32,    13,    14,    32,    59,    60,    61,    62,
      63,    32,    65,    32,    25,    34,    26,     0,    26,    29,
      28,    74,    32,    23,    24,     3,     4,     5,     6,     5,
      27,    84,    29,     5,    31,    54,     7,     8,     9,    33,
      93,     7,     8,     9,    15,    33,    33,   100,   101,   102,
     103,    29,   105,     5,    32,    20,    21,    22,    23,    24,
      29,    16,     5,   116,     5,    84,    30,    28,    33,    29,
      32,   124,    20,    21,    22,    23,    24,    30,     7,     8,
       9,    21,    22,    23,    24,    33,    15,     6,    25,    18,
      19,    16,    20,    21,    22,    23,    24,    20,    21,    22,
      23,    24,    30,    27,     5,    31,    28,    30,    20,    21,
      22,    23,    24,    20,    21,    22,    23,    24,    30,    30,
       6,    29,    17,    30,    20,    21,    22,    23,    24,    29,
      29,    27,    20,    21,    22,    23,    24,     5,    27,    27,
      20,    21,    22,    23,    24,     6,    27,    27,    20,    21,
      22,    23,    24,    12,     8,    27,    20,    21,    22,    23,
      24,     6,    55,    27,    20,    21,    22,    23,    24,    34,
      -1,    27,    20,    21,    22,    23,    24
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_int8 yystos[] =
{
       0,     7,     8,     9,    15,    18,    19,    35,    36,    37,
      38,    39,    41,    42,    43,    44,    32,    32,    32,    44,
      25,    38,     0,    37,     5,    33,    33,    33,     5,     5,
      40,    27,    29,    31,    29,    26,    28,    44,    45,    46,
       3,     4,     5,     6,    29,    32,    50,    51,    52,    45,
      16,     5,     5,    30,    28,    29,    50,    50,    54,    20,
      21,    22,    23,    24,    27,    32,    30,     6,    25,    47,
      44,    53,    54,    30,    28,    33,    50,    50,    50,    50,
      50,    50,    16,    27,    48,     5,    30,    50,    33,     6,
       5,    10,    11,    13,    14,    26,    44,    49,    50,    17,
      31,    32,    29,    29,    50,    29,     5,    27,     6,    50,
      50,    50,    50,    27,    50,    27,    31,    27,    27,    33,
      30,    30,    30,    50,    31,    47,    47,    27,    27,    50,
      12,    27,    47
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr1[] =
{
       0,    34,    35,    36,    36,    37,    37,    37,    38,    38,
      38,    39,    40,    40,    41,    42,    43,    43,    44,    44,
      44,    44,    44,    44,    45,    45,    46,    46,    47,    48,
      48,    49,    49,    49,    49,    49,    49,    49,    49,    49,
      49,    50,    50,    50,    50,    50,    50,    51,    51,    52,
      52,    52,    52,    52,    52,    52,    53,    53,    54,    54
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     1,     1,     2,     1,     2,     1,     1,     1,
       1,     7,     1,     3,     6,    11,     3,     5,     1,     1,
       1,     3,     3,     3,     0,     1,     2,     4,     3,     0,
       2,     3,     5,     4,     7,     5,     5,     7,     3,     5,
       2,     3,     3,     3,     3,     3,     1,     1,     4,     1,
       1,     1,     1,     4,     3,     3,     0,     1,     1,     3
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = YYEMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == YYEMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use YYerror or YYUNDEF. */
#define YYERRCODE YYUNDEF

/* YYLLOC_DEFAULT -- Set CURRENT to span from RHS[1] to RHS[N].
   If N is 0, then set CURRENT to the empty location which ends
   the previous symbol: RHS[0] (always defined).  */

#ifndef YYLLOC_DEFAULT
# define YYLLOC_DEFAULT(Current, Rhs, N)                                \
    do                                                                  \
      if (N)                                                            \
        {                                                               \
          (Current).first_line   = YYRHSLOC (Rhs, 1).first_line;        \
          (Current).first_column = YYRHSLOC (Rhs, 1).first_column;      \
          (Current).last_line    = YYRHSLOC (Rhs, N).last_line;         \
          (Current).last_column  = YYRHSLOC (Rhs, N).last_column;       \
        }                                                               \
      else                                                              \
        {                                                               \
          (Current).first_line   = (Current).last_line   =              \
            YYRHSLOC (Rhs, 0).last_line;                                \
          (Current).first_column = (Current).last_column =              \
            YYRHSLOC (Rhs, 0).last_column;                              \
        }                                                               \
    while (0)
#endif

#define YYRHSLOC(Rhs, K) ((Rhs)[K])


/* Enable debugging if requested.  */
#if YYDEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)


/* YYLOCATION_PRINT -- Print the location on the stream.
   This macro was not mandated originally: define only if we know
   we won't break user code: when these are the locations we know.  */

# ifndef YYLOCATION_PRINT

#  if defined YY_LOCATION_PRINT

   /* Temporary convenience wrapper in case some people defined the
      undocumented and private YY_LOCATION_PRINT macros.  */
#   define YYLOCATION_PRINT(File, Loc)  YY_LOCATION_PRINT(File, *(Loc))

#  elif defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL

/* Print *YYLOCP on YYO.  Private, do not rely on its existence. */

YY_ATTRIBUTE_UNUSED
static int
yy_location_print_ (FILE *yyo, YYLTYPE const * const yylocp)
{
  int res = 0;
  int end_col = 0 != yylocp->last_column ? yylocp->last_column - 1 : 0;
  if (0 <= yylocp->first_line)
    {
      res += YYFPRINTF (yyo, "%d", yylocp->first_line);
      if (0 <= yylocp->first_column)
        res += YYFPRINTF (yyo, ".%d", yylocp->first_column);
    }
  if (0 <= yylocp->last_line)
    {
      if (yylocp->first_line < yylocp->last_line)
        {
          res += YYFPRINTF (yyo, "-%d", yylocp->last_line);
          if (0 <= end_col)
            res += YYFPRINTF (yyo, ".%d", end_col);
        }
      else if (0 <= end_col && yylocp->first_column < end_col)
        res += YYFPRINTF (yyo, "-%d", end_col);
    }
  return res;
}

#   define YYLOCATION_PRINT  yy_location_print_

    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT(File, Loc)  YYLOCATION_PRINT(File, &(Loc))

#  else

#   define YYLOCATION_PRINT(File, Loc) ((void) 0)
    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT  YYLOCATION_PRINT

#  endif
# endif /* !defined YYLOCATION_PRINT */


# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value, Location); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  YY_USE (yylocationp);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  YYLOCATION_PRINT (yyo, yylocationp);
  YYFPRINTF (yyo, ": ");
  yy_symbol_value_print (yyo, yykind, yyvaluep, yylocationp);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp, YYLTYPE *yylsp,
                 int yyrule)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)],
                       &(yylsp[(yyi + 1) - (yynrhs)]));
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, yylsp, Rule); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !YYDEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !YYDEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif


/* Context of a parse error.  */
typedef struct
{
  yy_state_t *yyssp;
  yysymbol_kind_t yytoken;
  YYLTYPE *yylloc;
} yypcontext_t;

/* Put in YYARG at most YYARGN of the expected tokens given the
   current YYCTX, and return the number of tokens stored in YYARG.  If
   YYARG is null, return the number of expected tokens (guaranteed to
   be less than YYNTOKENS).  Return YYENOMEM on memory exhaustion.
   Return 0 if there are more than YYARGN expected tokens, yet fill
   YYARG up to YYARGN. */
static int
yypcontext_expected_tokens (const yypcontext_t *yyctx,
                            yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  int yyn = yypact[+*yyctx->yyssp];
  if (!yypact_value_is_default (yyn))
    {
      /* Start YYX at -YYN if negative to avoid negative indexes in
         YYCHECK.  In other words, skip the first -YYN actions for
         this state because they are default actions.  */
      int yyxbegin = yyn < 0 ? -yyn : 0;
      /* Stay within bounds of both yycheck and yytname.  */
      int yychecklim = YYLAST - yyn + 1;
      int yyxend = yychecklim < YYNTOKENS ? yychecklim : YYNTOKENS;
      int yyx;
      for (yyx = yyxbegin; yyx < yyxend; ++yyx)
        if (yycheck[yyx + yyn] == yyx && yyx != YYSYMBOL_YYerror
            && !yytable_value_is_error (yytable[yyx + yyn]))
          {
            if (!yyarg)
              ++yycount;
            else if (yycount == yyargn)
              return 0;
            else
              yyarg[yycount++] = YY_CAST (yysymbol_kind_t, yyx);
          }
    }
  if (yyarg && yycount == 0 && 0 < yyargn)
    yyarg[0] = YYSYMBOL_YYEMPTY;
  return yycount;
}




#ifndef yystrlen
# if defined __GLIBC__ && defined _STRING_H
#  define yystrlen(S) (YY_CAST (YYPTRDIFF_T, strlen (S)))
# else
/* Return the length of YYSTR.  */
static YYPTRDIFF_T
yystrlen (const char *yystr)
{
  YYPTRDIFF_T yylen;
  for (yylen = 0; yystr[yylen]; yylen++)
    continue;
  return yylen;
}
# endif
#endif

#ifndef yystpcpy
# if defined __GLIBC__ && defined _STRING_H && defined _GNU_SOURCE
#  define yystpcpy stpcpy
# else
/* Copy YYSRC to YYDEST, returning the address of the terminating '\0' in
   YYDEST.  */
static char *
yystpcpy (char *yydest, const char *yysrc)
{
  char *yyd = yydest;
  const char *yys = yysrc;

  while ((*yyd++ = *yys++) != '\0')
    continue;

  return yyd - 1;
}
# endif
#endif

#ifndef yytnamerr
/* Copy to YYRES the contents of YYSTR after stripping away unnecessary
   quotes and backslashes, so that it's suitable for yyerror.  The
   heuristic is that double-quoting is unnecessary unless the string
   contains an apostrophe, a comma, or backslash (other than
   backslash-backslash).  YYSTR is taken from yytname.  If YYRES is
   null, do not copy; instead, return the length of what the result
   would have been.  */
static YYPTRDIFF_T
yytnamerr (char *yyres, const char *yystr)
{
  if (*yystr == '"')
    {
      YYPTRDIFF_T yyn = 0;
      char const *yyp = yystr;
      for (;;)
        switch (*++yyp)
          {
          case '\'':
          case ',':
            goto do_not_strip_quotes;

          case '\\':
            if (*++yyp != '\\')
              goto do_not_strip_quotes;
            else
              goto append;

          append:
          default:
            if (yyres)
              yyres[yyn] = *yyp;
            yyn++;
            break;

          case '"':
            if (yyres)
              yyres[yyn] = '\0';
            return yyn;
          }
    do_not_strip_quotes: ;
    }

  if (yyres)
    return yystpcpy (yyres, yystr) - yyres;
  else
    return yystrlen (yystr);
}
#endif


static int
yy_syntax_error_arguments (const yypcontext_t *yyctx,
                           yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  /* There are many possibilities here to consider:
     - If this state is a consistent state with a default action, then
       the only way this function was invoked is if the default action
       is an error action.  In that case, don't check for expected
       tokens because there are none.
     - The only way there can be no lookahead present (in yychar) is if
       this state is a consistent state with a default action.  Thus,
       detecting the absence of a lookahead is sufficient to determine
       that there is no unexpected or expected token to report.  In that
       case, just report a simple "syntax error".
     - Don't assume there isn't a lookahead just because this state is a
       consistent state with a default action.  There might have been a
       previous inconsistent state, consistent state with a non-default
       action, or user semantic action that manipulated yychar.
     - Of course, the expected token list depends on states to have
       correct lookahead information, and it depends on the parser not
       to perform extra reductions after fetching a lookahead from the
       scanner and before detecting a syntax error.  Thus, state merging
       (from LALR or IELR) and default reductions corrupt the expected
       token list.  However, the list is correct for canonical LR with
       one exception: it will still contain any token that will not be
       accepted due to an error action in a later state.
  */
  if (yyctx->yytoken != YYSYMBOL_YYEMPTY)
    {
      int yyn;
      if (yyarg)
        yyarg[yycount] = yyctx->yytoken;
      ++yycount;
      yyn = yypcontext_expected_tokens (yyctx,
                                        yyarg ? yyarg + 1 : yyarg, yyargn - 1);
      if (yyn == YYENOMEM)
        return YYENOMEM;
      else
        yycount += yyn;
    }
  return yycount;
}

/* Copy into *YYMSG, which is of size *YYMSG_ALLOC, an error message
   about the unexpected token YYTOKEN for the state stack whose top is
   YYSSP.

   Return 0 if *YYMSG was successfully written.  Return -1 if *YYMSG is
   not large enough to hold the message.  In that case, also set
   *YYMSG_ALLOC to the required number of bytes.  Return YYENOMEM if the
   required number of bytes is too large to store.  */
static int
yysyntax_error (YYPTRDIFF_T *yymsg_alloc, char **yymsg,
                const yypcontext_t *yyctx)
{
  enum { YYARGS_MAX = 5 };
  /* Internationalized format string. */
  const char *yyformat = YY_NULLPTR;
  /* Arguments of yyformat: reported tokens (one for the "unexpected",
     one per "expected"). */
  yysymbol_kind_t yyarg[YYARGS_MAX];
  /* Cumulated lengths of YYARG.  */
  YYPTRDIFF_T yysize = 0;

  /* Actual size of YYARG. */
  int yycount = yy_syntax_error_arguments (yyctx, yyarg, YYARGS_MAX);
  if (yycount == YYENOMEM)
    return YYENOMEM;

  switch (yycount)
    {
#define YYCASE_(N, S)                       \
      case N:                               \
        yyformat = S;                       \
        break
    default: /* Avoid compiler warnings. */
      YYCASE_(0, YY_("syntax error"));
      YYCASE_(1, YY_("syntax error, unexpected %s"));
      YYCASE_(2, YY_("syntax error, unexpected %s, expecting %s"));
      YYCASE_(3, YY_("syntax error, unexpected %s, expecting %s or %s"));
      YYCASE_(4, YY_("syntax error, unexpected %s, expecting %s or %s or %s"));
      YYCASE_(5, YY_("syntax error, unexpected %s, expecting %s or %s or %s or %s"));
#undef YYCASE_
    }

  /* Compute error message size.  Don't count the "%s"s, but reserve
     room for the terminator.  */
  yysize = yystrlen (yyformat) - 2 * yycount + 1;
  {
    int yyi;
    for (yyi = 0; yyi < yycount; ++yyi)
      {
        YYPTRDIFF_T yysize1
          = yysize + yytnamerr (YY_NULLPTR, yytname[yyarg[yyi]]);
        if (yysize <= yysize1 && yysize1 <= YYSTACK_ALLOC_MAXIMUM)
          yysize = yysize1;
        else
          return YYENOMEM;
      }
  }

  if (*yymsg_alloc < yysize)
    {
      *yymsg_alloc = 2 * yysize;
      if (! (yysize <= *yymsg_alloc
             && *yymsg_alloc <= YYSTACK_ALLOC_MAXIMUM))
        *yymsg_alloc = YYSTACK_ALLOC_MAXIMUM;
      return -1;
    }

  /* Avoid sprintf, as that infringes on the user's name space.
     Don't have undefined behavior even if the translation
     produced a string with the wrong number of "%s"s.  */
  {
    char *yyp = *yymsg;
    int yyi = 0;
    while ((*yyp = *yyformat) != '\0')
      if (*yyp == '%' && yyformat[1] == 's' && yyi < yycount)
        {
          yyp += yytnamerr (yyp, yytname[yyarg[yyi++]]);
          yyformat += 2;
        }
      else
        {
          ++yyp;
          ++yyformat;
        }
  }
  return 0;
}


/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep, YYLTYPE *yylocationp)
{
  YY_USE (yyvaluep);
  YY_USE (yylocationp);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/* Lookahead token kind.  */
int yychar;

/* The semantic value of the lookahead symbol.  */
YYSTYPE yylval;
/* Location data for the lookahead symbol.  */
YYLTYPE yylloc
# if defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL
  = { 1, 1, 1, 1 }
# endif
;
/* Number of syntax errors so far.  */
int yynerrs;




/*----------.
| yyparse.  |
`----------*/

int
yyparse (void)
{
    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

    /* The location stack: array, bottom, top.  */
    YYLTYPE yylsa[YYINITDEPTH];
    YYLTYPE *yyls = yylsa;
    YYLTYPE *yylsp = yyls;

  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;
  YYLTYPE yyloc;

  /* The locations where the error started and ended.  */
  YYLTYPE yyerror_range[3];

  /* Buffer for error messages, and its allocated size.  */
  char yymsgbuf[128];
  char *yymsg = yymsgbuf;
  YYPTRDIFF_T yymsg_alloc = sizeof yymsgbuf;

#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N), yylsp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = YYEMPTY; /* Cause a token to be read.  */

  yylsp[0] = yylloc;
  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;
        YYLTYPE *yyls1 = yyls;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yyls1, yysize * YYSIZEOF (*yylsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
        yyls = yyls1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
        YYSTACK_RELOCATE (yyls_alloc, yyls);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;
      yylsp = yyls + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == YYEMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex ();
    }

  if (yychar <= YYEOF)
    {
      yychar = YYEOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == YYerror)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = YYUNDEF;
      yytoken = YYSYMBOL_YYerror;
      yyerror_range[1] = yylloc;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    goto yydefault;
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END
  *++yylsp = yylloc;

  /* Discard the shifted token.  */
  yychar = YYEMPTY;
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];

  /* Default location. */
  YYLLOC_DEFAULT (yyloc, (yylsp - yylen), yylen);
  yyerror_range[1] = yyloc;
  YY_REDUCE_PRINT (yyn);
  switch (yyn)
    {
  case 2: /* program: declaration_list  */
#line 72 "parser.y"
                       {
        g_program = std::make_unique<Program>((yyvsp[0].declarations));
    }
#line 1613 "parser.tab.cpp"
    break;

  case 3: /* declaration_list: declaration  */
#line 78 "parser.y"
                  {
        (yyval.declarations) = new std::vector<TopLevelDecl*>();
        (yyval.declarations)->push_back((yyvsp[0].declaration));
    }
#line 1622 "parser.tab.cpp"
    break;

  case 4: /* declaration_list: declaration_list declaration  */
#line 82 "parser.y"
                                   {
        (yyval.declarations) = (yyvsp[-1].declarations);
        (yyval.declarations)->push_back((yyvsp[0].declaration));
    }
#line 1631 "parser.tab.cpp"
    break;

  case 5: /* declaration: exportable_declaration  */
#line 89 "parser.y"
                             {
        (yyval.declaration) = (yyvsp[0].declaration);
    }
#line 1639 "parser.tab.cpp"
    break;

  case 6: /* declaration: EXPORT exportable_declaration  */
#line 92 "parser.y"
                                    {
        (yyvsp[0].declaration)->exported = true;
        (yyval.declaration) = (yyvsp[0].declaration);
    }
#line 1648 "parser.tab.cpp"
    break;

  case 7: /* declaration: import_declaration  */
#line 96 "parser.y"
                         {
        (yyval.declaration) = (yyvsp[0].declaration);
    }
#line 1656 "parser.tab.cpp"
    break;

  case 8: /* exportable_declaration: function  */
#line 102 "parser.y"
               {
        (yyval.declaration) = (yyvsp[0].declaration);
    }
#line 1664 "parser.tab.cpp"
    break;

  case 9: /* exportable_declaration: native_declaration  */
#line 105 "parser.y"
                         {
        (yyval.declaration) = (yyvsp[0].declaration);
    }
#line 1672 "parser.tab.cpp"
    break;

  case 10: /* exportable_declaration: global_declaration  */
#line 108 "parser.y"
                         {
        (yyval.declaration) = (yyvsp[0].declaration);
    }
#line 1680 "parser.tab.cpp"
    break;

  case 11: /* import_declaration: IMPORT '{' import_name_list '}' FROM STRING_LITERAL ';'  */
#line 114 "parser.y"
                                                              {
        (yyval.declaration) = new ImportDecl((yyvsp[-4].names), takeText((yyvsp[-1].text)));
        (yyval.declaration)->line = (yylsp[-6]).first_line;
    }
#line 1689 "parser.tab.cpp"
    break;

  case 12: /* import_name_list: IDENTIFIER  */
#line 121 "parser.y"
                 {
        (yyval.names) = new std::vector<std::string>();
        (yyval.names)->push_back(takeText((yyvsp[0].text)));
    }
#line 1698 "parser.tab.cpp"
    break;

  case 13: /* import_name_list: import_name_list ',' IDENTIFIER  */
#line 125 "parser.y"
                                      {
        (yyval.names) = (yyvsp[-2].names);
        (yyval.names)->push_back(takeText((yyvsp[0].text)));
    }
#line 1707 "parser.tab.cpp"
    break;

  case 14: /* function: type IDENTIFIER '(' parameter_list_opt ')' block  */
#line 132 "parser.y"
                                                       {
        (yyval.declaration) = new FunctionDecl((yyvsp[-5].type), takeText((yyvsp[-4].text)), (yyvsp[-2].parameters), (yyvsp[0].block));
        (yyval.declaration)->line = (yylsp[-5]).first_line;
    }
#line 1716 "parser.tab.cpp"
    break;

  case 15: /* native_declaration: NATIVE type IDENTIFIER '(' parameter_list_opt ')' FROM STRING_LITERAL SYMBOL STRING_LITERAL ';'  */
#line 139 "parser.y"
                                                                                                      {
        (yyval.declaration) = new NativeDecl((yyvsp[-9].type), takeText((yyvsp[-8].text)), (yyvsp[-6].parameters), takeText((yyvsp[-3].text)), takeText((yyvsp[-1].text)));
        (yyval.declaration)->line = (yylsp[-10]).first_line;
    }
#line 1725 "parser.tab.cpp"
    break;

  case 16: /* global_declaration: type IDENTIFIER ';'  */
#line 146 "parser.y"
                          {
        (yyval.declaration) = new GlobalDecl((yyvsp[-2].type), takeText((yyvsp[-1].text)), nullptr);
        (yyval.declaration)->line = (yylsp[-2]).first_line;
    }
#line 1734 "parser.tab.cpp"
    break;

  case 17: /* global_declaration: type IDENTIFIER '=' expression ';'  */
#line 150 "parser.y"
                                         {
        (yyval.declaration) = new GlobalDecl((yyvsp[-4].type), takeText((yyvsp[-3].text)), (yyvsp[-1].expr));
        (yyval.declaration)->line = (yylsp[-4]).first_line;
    }
#line 1743 "parser.tab.cpp"
    break;

  case 18: /* type: INT  */
#line 157 "parser.y"
          {
        (yyval.type) = ValueType::INT;
    }
#line 1751 "parser.tab.cpp"
    break;

  case 19: /* type: DOUBLE  */
#line 160 "parser.y"
             {
        (yyval.type) = ValueType::DOUBLE;
    }
#line 1759 "parser.tab.cpp"
    break;

  case 20: /* type: STRING  */
#line 163 "parser.y"
             {
        (yyval.type) = ValueType::STRING;
    }
#line 1767 "parser.tab.cpp"
    break;

  case 21: /* type: INT '[' ']'  */
#line 166 "parser.y"
                  {
        (yyval.type) = ValueType::INT_ARRAY;
    }
#line 1775 "parser.tab.cpp"
    break;

  case 22: /* type: DOUBLE '[' ']'  */
#line 169 "parser.y"
                     {
        (yyval.type) = ValueType::DOUBLE_ARRAY;
    }
#line 1783 "parser.tab.cpp"
    break;

  case 23: /* type: STRING '[' ']'  */
#line 172 "parser.y"
                     {
        (yyval.type) = ValueType::STRING_ARRAY;
    }
#line 1791 "parser.tab.cpp"
    break;

  case 24: /* parameter_list_opt: %empty  */
#line 178 "parser.y"
             {
        (yyval.parameters) = new std::vector<Parameter>();
    }
#line 1799 "parser.tab.cpp"
    break;

  case 25: /* parameter_list_opt: parameter_list  */
#line 181 "parser.y"
                     {
        (yyval.parameters) = (yyvsp[0].parameters);
    }
#line 1807 "parser.tab.cpp"
    break;

  case 26: /* parameter_list: type IDENTIFIER  */
#line 187 "parser.y"
                      {
        (yyval.parameters) = new std::vector<Parameter>();
        (yyval.parameters)->push_back({(yyvsp[-1].type), takeText((yyvsp[0].text)), (yylsp[-1]).first_line});
    }
#line 1816 "parser.tab.cpp"
    break;

  case 27: /* parameter_list: parameter_list ',' type IDENTIFIER  */
#line 191 "parser.y"
                                         {
        (yyval.parameters) = (yyvsp[-3].parameters);
        (yyval.parameters)->push_back({(yyvsp[-1].type), takeText((yyvsp[0].text)), (yylsp[-1]).first_line});
    }
#line 1825 "parser.tab.cpp"
    break;

  case 28: /* block: '{' statement_list '}'  */
#line 198 "parser.y"
                             {
        (yyval.block) = new BlockStmt((yyvsp[-1].statements));
        (yyval.block)->line = (yylsp[-2]).first_line;
    }
#line 1834 "parser.tab.cpp"
    break;

  case 29: /* statement_list: %empty  */
#line 205 "parser.y"
             {
        (yyval.statements) = new std::vector<Stmt*>();
    }
#line 1842 "parser.tab.cpp"
    break;

  case 30: /* statement_list: statement_list statement  */
#line 208 "parser.y"
                               {
        (yyval.statements) = (yyvsp[-1].statements);
        (yyval.statements)->push_back((yyvsp[0].stmt));
    }
#line 1851 "parser.tab.cpp"
    break;

  case 31: /* statement: type IDENTIFIER ';'  */
#line 215 "parser.y"
                          {
        (yyval.stmt) = new VarDeclStmt((yyvsp[-2].type), takeText((yyvsp[-1].text)), nullptr);
        (yyval.stmt)->line = (yylsp[-2]).first_line;
    }
#line 1860 "parser.tab.cpp"
    break;

  case 32: /* statement: type IDENTIFIER '=' expression ';'  */
#line 219 "parser.y"
                                         {
        (yyval.stmt) = new VarDeclStmt((yyvsp[-4].type), takeText((yyvsp[-3].text)), (yyvsp[-1].expr));
        (yyval.stmt)->line = (yylsp[-4]).first_line;
    }
#line 1869 "parser.tab.cpp"
    break;

  case 33: /* statement: IDENTIFIER '=' expression ';'  */
#line 223 "parser.y"
                                    {
        (yyval.stmt) = new AssignStmt(takeText((yyvsp[-3].text)), (yyvsp[-1].expr));
        (yyval.stmt)->line = (yylsp[-3]).first_line;
    }
#line 1878 "parser.tab.cpp"
    break;

  case 34: /* statement: IDENTIFIER '[' expression ']' '=' expression ';'  */
#line 227 "parser.y"
                                                       {
        (yyval.stmt) = new IndexAssignStmt(takeText((yyvsp[-6].text)), (yyvsp[-4].expr), (yyvsp[-1].expr));
        (yyval.stmt)->line = (yylsp[-6]).first_line;
    }
#line 1887 "parser.tab.cpp"
    break;

  case 35: /* statement: WHILE '(' expression ')' block  */
#line 231 "parser.y"
                                     {
        (yyval.stmt) = new WhileStmt((yyvsp[-2].expr), (yyvsp[0].block));
        (yyval.stmt)->line = (yylsp[-4]).first_line;
    }
#line 1896 "parser.tab.cpp"
    break;

  case 36: /* statement: IF '(' expression ')' block  */
#line 235 "parser.y"
                                  {
        (yyval.stmt) = new IfStmt((yyvsp[-2].expr), (yyvsp[0].block), nullptr);
        (yyval.stmt)->line = (yylsp[-4]).first_line;
    }
#line 1905 "parser.tab.cpp"
    break;

  case 37: /* statement: IF '(' expression ')' block ELSE block  */
#line 239 "parser.y"
                                             {
        (yyval.stmt) = new IfStmt((yyvsp[-4].expr), (yyvsp[-2].block), (yyvsp[0].block));
        (yyval.stmt)->line = (yylsp[-6]).first_line;
    }
#line 1914 "parser.tab.cpp"
    break;

  case 38: /* statement: RETURN expression ';'  */
#line 243 "parser.y"
                            {
        (yyval.stmt) = new ReturnStmt((yyvsp[-1].expr));
        (yyval.stmt)->line = (yylsp[-2]).first_line;
    }
#line 1923 "parser.tab.cpp"
    break;

  case 39: /* statement: PRINT '(' expression ')' ';'  */
#line 247 "parser.y"
                                   {
        (yyval.stmt) = new PrintStmt((yyvsp[-2].expr));
        (yyval.stmt)->line = (yylsp[-4]).first_line;
    }
#line 1932 "parser.tab.cpp"
    break;

  case 40: /* statement: expression ';'  */
#line 251 "parser.y"
                     {
        (yyval.stmt) = new ExprStmt((yyvsp[-1].expr));
        (yyval.stmt)->line = (yylsp[-1]).first_line;
    }
#line 1941 "parser.tab.cpp"
    break;

  case 41: /* expression: expression '+' expression  */
#line 258 "parser.y"
                                {
        (yyval.expr) = new BinaryExpr(BinaryOp::ADD, (yyvsp[-2].expr), (yyvsp[0].expr));
        (yyval.expr)->line = (yylsp[-1]).first_line;
    }
#line 1950 "parser.tab.cpp"
    break;

  case 42: /* expression: expression '-' expression  */
#line 262 "parser.y"
                                {
        (yyval.expr) = new BinaryExpr(BinaryOp::SUB, (yyvsp[-2].expr), (yyvsp[0].expr));
        (yyval.expr)->line = (yylsp[-1]).first_line;
    }
#line 1959 "parser.tab.cpp"
    break;

  case 43: /* expression: expression '*' expression  */
#line 266 "parser.y"
                                {
        (yyval.expr) = new BinaryExpr(BinaryOp::MUL, (yyvsp[-2].expr), (yyvsp[0].expr));
        (yyval.expr)->line = (yylsp[-1]).first_line;
    }
#line 1968 "parser.tab.cpp"
    break;

  case 44: /* expression: expression '/' expression  */
#line 270 "parser.y"
                                {
        (yyval.expr) = new BinaryExpr(BinaryOp::DIV, (yyvsp[-2].expr), (yyvsp[0].expr));
        (yyval.expr)->line = (yylsp[-1]).first_line;
    }
#line 1977 "parser.tab.cpp"
    break;

  case 45: /* expression: expression '>' expression  */
#line 274 "parser.y"
                                {
        (yyval.expr) = new BinaryExpr(BinaryOp::GT, (yyvsp[-2].expr), (yyvsp[0].expr));
        (yyval.expr)->line = (yylsp[-1]).first_line;
    }
#line 1986 "parser.tab.cpp"
    break;

  case 46: /* expression: primary  */
#line 278 "parser.y"
              {
        (yyval.expr) = (yyvsp[0].expr);
    }
#line 1994 "parser.tab.cpp"
    break;

  case 47: /* primary: atom  */
#line 284 "parser.y"
           {
        (yyval.expr) = (yyvsp[0].expr);
    }
#line 2002 "parser.tab.cpp"
    break;

  case 48: /* primary: primary '[' expression ']'  */
#line 287 "parser.y"
                                 {
        (yyval.expr) = new IndexExpr((yyvsp[-3].expr), (yyvsp[-1].expr));
        (yyval.expr)->line = (yylsp[-2]).first_line;
    }
#line 2011 "parser.tab.cpp"
    break;

  case 49: /* atom: NUMBER  */
#line 294 "parser.y"
             {
        (yyval.expr) = new NumberExpr((yyvsp[0].intValue));
        (yyval.expr)->line = (yylsp[0]).first_line;
    }
#line 2020 "parser.tab.cpp"
    break;

  case 50: /* atom: DOUBLE_NUMBER  */
#line 298 "parser.y"
                    {
        (yyval.expr) = new DoubleExpr((yyvsp[0].doubleValue));
        (yyval.expr)->line = (yylsp[0]).first_line;
    }
#line 2029 "parser.tab.cpp"
    break;

  case 51: /* atom: STRING_LITERAL  */
#line 302 "parser.y"
                     {
        (yyval.expr) = new StringExpr(takeText((yyvsp[0].text)));
        (yyval.expr)->line = (yylsp[0]).first_line;
    }
#line 2038 "parser.tab.cpp"
    break;

  case 52: /* atom: IDENTIFIER  */
#line 306 "parser.y"
                 {
        (yyval.expr) = new VariableExpr(takeText((yyvsp[0].text)));
        (yyval.expr)->line = (yylsp[0]).first_line;
    }
#line 2047 "parser.tab.cpp"
    break;

  case 53: /* atom: IDENTIFIER '(' argument_list_opt ')'  */
#line 310 "parser.y"
                                           {
        (yyval.expr) = new CallExpr(takeText((yyvsp[-3].text)), (yyvsp[-1].arguments));
        (yyval.expr)->line = (yylsp[-3]).first_line;
    }
#line 2056 "parser.tab.cpp"
    break;

  case 54: /* atom: '[' argument_list ']'  */
#line 314 "parser.y"
                            {
        (yyval.expr) = new ArrayLiteralExpr((yyvsp[-1].arguments));
        (yyval.expr)->line = (yylsp[-2]).first_line;
    }
#line 2065 "parser.tab.cpp"
    break;

  case 55: /* atom: '(' expression ')'  */
#line 318 "parser.y"
                         {
        (yyval.expr) = (yyvsp[-1].expr);
    }
#line 2073 "parser.tab.cpp"
    break;

  case 56: /* argument_list_opt: %empty  */
#line 324 "parser.y"
             {
        (yyval.arguments) = new std::vector<Expr*>();
    }
#line 2081 "parser.tab.cpp"
    break;

  case 57: /* argument_list_opt: argument_list  */
#line 327 "parser.y"
                    {
        (yyval.arguments) = (yyvsp[0].arguments);
    }
#line 2089 "parser.tab.cpp"
    break;

  case 58: /* argument_list: expression  */
#line 333 "parser.y"
                 {
        (yyval.arguments) = new std::vector<Expr*>();
        (yyval.arguments)->push_back((yyvsp[0].expr));
    }
#line 2098 "parser.tab.cpp"
    break;

  case 59: /* argument_list: argument_list ',' expression  */
#line 337 "parser.y"
                                   {
        (yyval.arguments) = (yyvsp[-2].arguments);
        (yyval.arguments)->push_back((yyvsp[0].expr));
    }
#line 2107 "parser.tab.cpp"
    break;


#line 2111 "parser.tab.cpp"

      default: break;
    }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;
  *++yylsp = yyloc;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == YYEMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      {
        yypcontext_t yyctx
          = {yyssp, yytoken, &yylloc};
        char const *yymsgp = YY_("syntax error");
        int yysyntax_error_status;
        yysyntax_error_status = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
        if (yysyntax_error_status == 0)
          yymsgp = yymsg;
        else if (yysyntax_error_status == -1)
          {
            if (yymsg != yymsgbuf)
              YYSTACK_FREE (yymsg);
            yymsg = YY_CAST (char *,
                             YYSTACK_ALLOC (YY_CAST (YYSIZE_T, yymsg_alloc)));
            if (yymsg)
              {
                yysyntax_error_status
                  = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
                yymsgp = yymsg;
              }
            else
              {
                yymsg = yymsgbuf;
                yymsg_alloc = sizeof yymsgbuf;
                yysyntax_error_status = YYENOMEM;
              }
          }
        yyerror (yymsgp);
        if (yysyntax_error_status == YYENOMEM)
          YYNOMEM;
      }
    }

  yyerror_range[1] = yylloc;
  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= YYEOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == YYEOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval, &yylloc);
          yychar = YYEMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;

      yyerror_range[1] = *yylsp;
      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp, yylsp);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  yyerror_range[2] = yylloc;
  ++yylsp;
  YYLLOC_DEFAULT (*yylsp, yyerror_range, 2);

  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != YYEMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval, &yylloc);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp, yylsp);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif
  if (yymsg != yymsgbuf)
    YYSTACK_FREE (yymsg);
  return yyresult;
}

#line 343 "parser.y"


void yyerror(const char* message)
{
    throw std::runtime_error("parse error at line " + std::to_string(yylloc.first_line) + ": " + message);
}
