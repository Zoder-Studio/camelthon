#ifndef CAMELTHON_LEXER_H
#define CAMELTHON_LEXER_H

#include "common.h"

typedef enum {
    TOKEN_EOF,
    TOKEN_ERROR,
    TOKEN_NEWLINE,
    TOKEN_IDENTIFIER,
    TOKEN_INT,
    TOKEN_FLOAT,
    TOKEN_STRING,

    // Keywords
    TOKEN_VAL,
    TOKEN_VAR,
    TOKEN_IF,
    TOKEN_IFELSE,
    TOKEN_ELSE,
    TOKEN_WHILE,
    TOKEN_LOOP,
    TOKEN_RETURN,
    TOKEN_TRY,
    TOKEN_CATCH,
    TOKEN_TRUE,
    TOKEN_FALSE,
    TOKEN_NULL,
    TOKEN_MODDED,
    TOKEN_USES,
    TOKEN_AND,
    TOKEN_OR,
    TOKEN_NOT,

    // Types
    TOKEN_TYPE_STRING,
    TOKEN_TYPE_INT,
    TOKEN_TYPE_FLOAT,
    TOKEN_TYPE_BOOL,
    TOKEN_TYPE_LIST,

    // Builtins
    TOKEN_BUILTIN_PRINT,
    TOKEN_BUILTIN_PRINTML,
    TOKEN_BUILTIN_INPUT,
    TOKEN_BUILTIN_COMMAND,

    // Operators & Symbols
    TOKEN_PLUS,         // +
    TOKEN_MINUS,        // -
    TOKEN_STAR,         // *
    TOKEN_SLASH,        // /
    TOKEN_PERCENT,      // %
    TOKEN_ASSIGN,       // =
    TOKEN_COLON,        // :
    TOKEN_COMMA,        // ,
    TOKEN_DOT,          // .
    TOKEN_EQ,           // ==
    TOKEN_NE,           // != or «»
    TOKEN_LT,           // <
    TOKEN_GT,           // >
    TOKEN_LE,           // <= or «=»
    TOKEN_GE,           // >=
    TOKEN_LPAREN,       // (
    TOKEN_RPAREN,       // )
    TOKEN_LBRACE,       // {
    TOKEN_RBRACE,       // }
    TOKEN_LBRACKET,     // [
    TOKEN_RBRACKET      // ]
} TokenType;

typedef struct {
    TokenType type;
    char *text;
    int line;
    int col;
    int64_t int_val;
    double float_val;
} Token;

typedef struct {
    const char *source;
    size_t length;
    size_t pos;
    int line;
    int col;
    bool at_line_start;
} Lexer;

void lexer_init(Lexer *lexer, const char *source);
Token lexer_next_token(Lexer *lexer);
void token_free(Token *tok);
const char *token_type_name(TokenType type);

#endif
