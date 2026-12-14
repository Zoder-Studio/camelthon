#ifndef CAMELTHON_PARSER_H
#define CAMELTHON_PARSER_H

#include "lexer.h"
#include "ast.h"

typedef struct {
    Lexer lexer;
    Token current_token;
    Token previous_token;
    bool had_error;
    bool panic_mode;
    bool require_main;
    bool repl_mode;
    Token lookahead[2];
    int lookahead_count;
} Parser;

void parser_init(Parser *parser, const char *source);
ASTNode *parser_parse(Parser *parser);
ASTNode *parser_parse_repl(Parser *parser);
bool parser_is_complete(const char *source);

#endif
