#include "../include/parser.h"

static Token advance(Parser *parser) {
    parser->previous_token = parser->current_token;
    if (parser->lookahead_count > 0) {
        parser->current_token = parser->lookahead[0];
        for (int i = 1; i < parser->lookahead_count; i++) {
            parser->lookahead[i - 1] = parser->lookahead[i];
        }
        parser->lookahead_count--;
        return parser->previous_token;
    }
    for (;;) {
        parser->current_token = lexer_next_token(&parser->lexer);
        if (parser->current_token.type != TOKEN_NEWLINE) break;
        token_free(&parser->current_token);
    }
    return parser->previous_token;
}

// Ensure at least `n` tokens are buffered ahead of current_token.
static void fill_lookahead(Parser *parser, int n) {
    while (parser->lookahead_count < n) {
        Token t;
        for (;;) {
            t = lexer_next_token(&parser->lexer);
            if (t.type != TOKEN_NEWLINE) break;
            token_free(&t);
        }
        parser->lookahead[parser->lookahead_count++] = t;
    }
}

static Token peek_token(Parser *parser) {
    fill_lookahead(parser, 1);
    return parser->lookahead[0];
}

static Token peek_token2(Parser *parser) {
    fill_lookahead(parser, 2);
    return parser->lookahead[1];
}

static bool check(Parser *parser, TokenType type) {
    return parser->current_token.type == type;
}

static bool match(Parser *parser, TokenType type) {
    if (!check(parser, type)) return false;
    advance(parser);
    return true;
}

static Token consume(Parser *parser, TokenType type, const char *message) {
    if (check(parser, type)) {
        return advance(parser);
    }
    syntax_error(parser->current_token.line, parser->current_token.col, "%s (got '%s')", message, token_type_name(parser->current_token.type));
    return parser->current_token;
}

static void consume_comma(Parser *parser) {
    if (check(parser, TOKEN_COMMA)) {
        advance(parser);
    } else if (parser->repl_mode && (check(parser, TOKEN_EOF) || check(parser, TOKEN_RBRACE))) {
        // REPL allows omitting the trailing comma on the final expression
    } else {
        syntax_error(parser->current_token.line, parser->current_token.col,
            "Expected ',' at the end of simple statement");
    }
}

// Forward declarations of expression parser
static ASTNode *parse_expression(Parser *parser);
static ASTNode *parse_statement(Parser *parser);
static ASTNodeList parse_block(Parser *parser);
static TypeExpr *parse_type_expression(Parser *parser);

static ASTNode *parse_primary(Parser *parser) {
    int line = parser->current_token.line;
    int col = parser->current_token.col;

    if (match(parser, TOKEN_INT)) {
        int64_t val = parser->previous_token.int_val;
        return ast_create_literal_int(val, line, col);
    }

    if (match(parser, TOKEN_FLOAT)) {
        double val = parser->previous_token.float_val;
        return ast_create_literal_float(val, line, col);
    }

    if (match(parser, TOKEN_STRING)) {
        char *val = parser->previous_token.text;
        return ast_create_literal_string(val, line, col);
    }

    if (match(parser, TOKEN_TRUE)) return ast_create_literal_bool(true, line, col);
    if (match(parser, TOKEN_FALSE)) return ast_create_literal_bool(false, line, col);
    if (match(parser, TOKEN_NULL)) return ast_create_literal_null(line, col);

    if (match(parser, TOKEN_BUILTIN_INPUT)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after !input");
        ASTNode *prompt = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after !input prompt");
        return ast_create_input(prompt, line, col);
    }

    if (match(parser, TOKEN_BUILTIN_PRINT)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after !print");
        ASTNode *arg = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after !print argument");
        return ast_create_print(arg, line, col);
    }

    if (match(parser, TOKEN_BUILTIN_PRINTML)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after !printml");
        ASTNode *arg = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after !printml argument");
        return ast_create_printml(arg, line, col);
    }

    if (match(parser, TOKEN_BUILTIN_COMMAND)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after !command");
        ASTNode *cmd_expr = NULL;
        ASTNode *timeout_expr = NULL;
        if (!check(parser, TOKEN_RPAREN)) {
            do {
                if (check(parser, TOKEN_USES)) {
                    advance(parser);
                    consume(parser, TOKEN_COLON, "Expected ':' after uses in !command");
                    cmd_expr = parse_expression(parser);
                } else if (check(parser, TOKEN_IDENTIFIER) &&
                           strcmp(parser->current_token.text, "timeout_ms") == 0) {
                    advance(parser);
                    consume(parser, TOKEN_COLON, "Expected ':' after timeout_ms in !command");
                    timeout_expr = parse_expression(parser);
                } else {
                    syntax_error(parser->current_token.line, parser->current_token.col,
                                 "Expected named argument 'uses:' or 'timeout_ms:' in !command");
                }
            } while (match(parser, TOKEN_COMMA));
        }
        consume(parser, TOKEN_RPAREN, "Expected ')' after !command arguments");
        if (!cmd_expr) {
            syntax_error(line, col, "!command requires a 'uses:' argument");
        }
        return ast_create_command(cmd_expr, timeout_expr, line, col);
    }

    // Fully qualified project call: /path/to/module.function(...)
    if (check(parser, TOKEN_SLASH)) {
        advance(parser); // '/'
        Token first = consume(parser, TOKEN_IDENTIFIER,
                              "Expected module name after '/' in qualified call");
        char *name = strdup_safe(first.text);
        while (check(parser, TOKEN_SLASH)) {
            advance(parser);
            Token seg = consume(parser, TOKEN_IDENTIFIER,
                                "Expected module name after '/' in qualified call");
            size_t l1 = strlen(name), l2 = strlen(seg.text);
            name = realloc(name, l1 + l2 + 2);
            name[l1] = '.';
            memcpy(name + l1 + 1, seg.text, l2 + 1);
        }
        consume(parser, TOKEN_DOT,
                "Expected '.' before function name in qualified call");
        Token fn = consume(parser, TOKEN_IDENTIFIER,
                           "Expected function name after '.' in qualified call");
        size_t l1 = strlen(name), l2 = strlen(fn.text);
        name = realloc(name, l1 + l2 + 2);
        name[l1] = '.';
        memcpy(name + l1 + 1, fn.text, l2 + 1);

        consume(parser, TOKEN_LPAREN, "Expected '(' after qualified function name");
        ASTNodeList args;
        ast_node_list_init(&args);
        if (!check(parser, TOKEN_RPAREN)) {
            do {
                ast_node_list_append(&args, parse_expression(parser));
            } while (match(parser, TOKEN_COMMA));
        }
        consume(parser, TOKEN_RPAREN, "Expected ')' after function arguments");
        ASTNode *call_node = ast_create_call(name, args, line, col);
        free(name);
        return call_node;
    }

    if (match(parser, TOKEN_IDENTIFIER)) {
        char *name = strdup_safe(parser->previous_token.text);
        while (check(parser, TOKEN_DOT)) {
            advance(parser); // '.'
            Token part = consume(parser, TOKEN_IDENTIFIER,
                                 "Expected identifier after '.'");
            size_t l1 = strlen(name), l2 = strlen(part.text);
            name = realloc(name, l1 + l2 + 2);
            name[l1] = '.';
            memcpy(name + l1 + 1, part.text, l2 + 1);
        }
        if (match(parser, TOKEN_LPAREN)) {
            ASTNodeList args;
            ast_node_list_init(&args);
            if (!check(parser, TOKEN_RPAREN)) {
                do {
                    ast_node_list_append(&args, parse_expression(parser));
                } while (match(parser, TOKEN_COMMA));
            }
            consume(parser, TOKEN_RPAREN, "Expected ')' after function arguments");
            ASTNode *call_node = ast_create_call(name, args, line, col);
            free(name);
            return call_node;
        }
        ASTNode *var_node = ast_create_variable(name, line, col);
        free(name);
        return var_node;
    }

    if (match(parser, TOKEN_LPAREN)) {
        ASTNode *expr = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after expression");
        return expr;
    }

    if (match(parser, TOKEN_LBRACKET)) {
        ASTNodeList elements;
        ast_node_list_init(&elements);
        if (!check(parser, TOKEN_RBRACKET)) {
            do {
                ast_node_list_append(&elements, parse_expression(parser));
            } while (match(parser, TOKEN_COMMA));
        }
        consume(parser, TOKEN_RBRACKET, "Expected ']' after list elements");
        return ast_create_literal_list(elements, line, col);
    }

    syntax_error(line, col, "Unexpected token in expression");
    return NULL;
}

static ASTNode *parse_postfix(Parser *parser) {
    ASTNode *expr = parse_primary(parser);
    while (check(parser, TOKEN_LBRACKET)) {
        int line = parser->current_token.line;
        int col = parser->current_token.col;
        advance(parser); // consume '['
        ASTNode *idx = parse_expression(parser);
        consume(parser, TOKEN_RBRACKET, "Expected ']' after index");
        expr = ast_create_index(expr, idx, line, col);
    }
    return expr;
}

static ASTNode *parse_unary(Parser *parser) {
    if (match(parser, TOKEN_MINUS) || match(parser, TOKEN_PLUS) || match(parser, TOKEN_NOT)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *operand = parse_unary(parser);
        return ast_create_unary(op, operand, line, col);
    }
    return parse_postfix(parser);
}

static ASTNode *parse_factor(Parser *parser) {
    ASTNode *expr = parse_unary(parser);
    while (match(parser, TOKEN_STAR) || match(parser, TOKEN_SLASH) || match(parser, TOKEN_PERCENT)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *right = parse_unary(parser);
        expr = ast_create_binary(op, expr, right, line, col);
    }
    return expr;
}

static ASTNode *parse_term(Parser *parser) {
    ASTNode *expr = parse_factor(parser);
    while (match(parser, TOKEN_PLUS) || match(parser, TOKEN_MINUS)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *right = parse_factor(parser);
        expr = ast_create_binary(op, expr, right, line, col);
    }
    return expr;
}

static ASTNode *parse_comparison(Parser *parser) {
    ASTNode *expr = parse_term(parser);
    while (match(parser, TOKEN_LT) || match(parser, TOKEN_GT) || match(parser, TOKEN_LE) || match(parser, TOKEN_GE)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *right = parse_term(parser);
        expr = ast_create_binary(op, expr, right, line, col);
    }
    return expr;
}

static ASTNode *parse_equality(Parser *parser) {
    ASTNode *expr = parse_comparison(parser);
    while (match(parser, TOKEN_EQ) || match(parser, TOKEN_NE)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *right = parse_comparison(parser);
        expr = ast_create_binary(op, expr, right, line, col);
    }
    return expr;
}

static ASTNode *parse_and(Parser *parser) {
    ASTNode *expr = parse_equality(parser);
    while (match(parser, TOKEN_AND)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *right = parse_equality(parser);
        expr = ast_create_binary(op, expr, right, line, col);
    }
    return expr;
}

static ASTNode *parse_or(Parser *parser) {
    ASTNode *expr = parse_and(parser);
    while (match(parser, TOKEN_OR)) {
        TokenType op = parser->previous_token.type;
        int line = parser->previous_token.line;
        int col = parser->previous_token.col;
        ASTNode *right = parse_and(parser);
        expr = ast_create_binary(op, expr, right, line, col);
    }
    return expr;
}

static ASTNode *parse_expression(Parser *parser) {
    return parse_or(parser);
}

static TypeExpr **parse_type_args(Parser *parser, TokenType close_tok, const char *close_name, size_t *count_out) {
    *count_out = 0;
    TypeExpr **args = NULL;
    size_t count = 0;
    size_t cap = 0;
    while (!check(parser, close_tok) && !check(parser, TOKEN_EOF)) {
        TypeExpr *arg = parse_type_expression(parser);
        if (!arg) break;
        if (count + 1 > cap) {
            cap = cap < 4 ? 4 : cap * 2;
            args = realloc(args, sizeof(TypeExpr*) * cap);
        }
        args[count++] = arg;
        if (check(parser, TOKEN_COMMA)) {
            advance(parser);
        } else {
            break;
        }
    }
    consume(parser, close_tok, close_name);
    *count_out = count;
    return args;
}

static TypeExpr *parse_type_expression(Parser *parser) {
    int line = parser->current_token.line;
    int col = parser->current_token.col;
    char *base = NULL;
    TypeKind kind = TYPE_NAMED;
    TypeExpr **args = NULL;
    size_t arg_count = 0;

    if (check(parser, TOKEN_TYPE_INT)) { base = strdup_safe("int"); advance(parser); }
    else if (check(parser, TOKEN_TYPE_STRING)) { base = strdup_safe("string"); advance(parser); }
    else if (check(parser, TOKEN_TYPE_FLOAT)) { base = strdup_safe("float"); advance(parser); }
    else if (check(parser, TOKEN_TYPE_BOOL)) { base = strdup_safe("bool"); advance(parser); }
    else if (check(parser, TOKEN_TYPE_LIST)) { base = strdup_safe("list"); advance(parser); }
    else if (check(parser, TOKEN_IDENTIFIER)) {
        base = strdup_safe(parser->current_token.text);
        advance(parser);
        if (check(parser, TOKEN_LPAREN)) {
            // optional( T )  or  union( T, U, ... )
            advance(parser);
            size_t n = 0;
            TypeExpr **tmp = parse_type_args(parser, TOKEN_RPAREN, "Expected ')' after type arguments", &n);
            args = tmp; arg_count = n;
            if (strcmp(base, "optional") == 0) kind = TYPE_OPTIONAL;
            else if (strcmp(base, "union") == 0) kind = TYPE_UNION;
            else kind = TYPE_GENERIC;
        } else if (check(parser, TOKEN_LT)) {
            // Generic: List< T, U, ... >
            advance(parser);
            size_t n = 0;
            TypeExpr **tmp = parse_type_args(parser, TOKEN_GT, "Expected '>' after generic type arguments", &n);
            args = tmp; arg_count = n;
            kind = TYPE_GENERIC;
        }
    } else {
        syntax_error(line, col, "Expected a type name");
    }

    return type_expr_create(kind, base, args, arg_count, line, col);
}

// Parse a type annotation after ':'. Sets *ann_out to the basic DataType when
// a simple named type is used; returns the full TypeExpr (may be NULL).
static TypeExpr *parse_var_type(Parser *parser, DataType *ann_out) {
    *ann_out = DATA_TYPE_ANY;
    if (!match(parser, TOKEN_COLON)) return NULL;
    TypeExpr *tex = parse_type_expression(parser);
    if (tex && tex->kind == TYPE_NAMED && tex->name) {
        if (strcmp(tex->name, "int") == 0) *ann_out = DATA_TYPE_INT;
        else if (strcmp(tex->name, "string") == 0) *ann_out = DATA_TYPE_STRING;
        else if (strcmp(tex->name, "float") == 0) *ann_out = DATA_TYPE_FLOAT;
        else if (strcmp(tex->name, "bool") == 0) *ann_out = DATA_TYPE_BOOL;
        else if (strcmp(tex->name, "list") == 0) *ann_out = DATA_TYPE_LIST;
        else if (strcmp(tex->name, "null") == 0) *ann_out = DATA_TYPE_NULL;
    }
    return tex;
}

static ASTNodeList parse_block(Parser *parser) {
    consume(parser, TOKEN_LBRACE, "Expected '{' to start block");
    ASTNodeList stmts;
    ast_node_list_init(&stmts);
    while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)) {
        ast_node_list_append(&stmts, parse_statement(parser));
    }
    consume(parser, TOKEN_RBRACE, "Expected '}' to end block");
    return stmts;
}

static ASTNode *parse_statement(Parser *parser) {
    int line = parser->current_token.line;
    int col = parser->current_token.col;

    // Type alias declaration: type Name = TypeExpr,
    if (check(parser, TOKEN_IDENTIFIER) && strcmp(parser->current_token.text, "type") == 0) {
        Token n1 = peek_token(parser);
        Token n2 = peek_token2(parser);
        if (n1.type == TOKEN_IDENTIFIER && n2.type == TOKEN_ASSIGN) {
            advance(parser); // consume 'type'
            Token name_tok = consume(parser, TOKEN_IDENTIFIER, "Expected type alias name");
            consume(parser, TOKEN_ASSIGN, "Expected '=' after type alias name");
            TypeExpr *tex = parse_type_expression(parser);
            consume_comma(parser);
            return ast_create_type_alias(name_tok.text, tex, line, col);
        }
    }

    // Var / Val declaration
    if (match(parser, TOKEN_VAL) || match(parser, TOKEN_VAR)) {
        bool is_mutable = (parser->previous_token.type == TOKEN_VAR);
        Token name_tok = consume(parser, TOKEN_IDENTIFIER, "Expected variable name");
        DataType ann = DATA_TYPE_ANY;
        TypeExpr *type_expr = parse_var_type(parser, &ann);
        consume(parser, TOKEN_ASSIGN, "Expected '=' after variable declaration");
        ASTNode *init_expr = parse_expression(parser);
        consume_comma(parser);
        return ast_create_var_decl_typed(is_mutable, name_tok.text, ann, type_expr, init_expr, line, col);
    }

    // Return
    if (match(parser, TOKEN_RETURN)) {
        ASTNode *ret_expr = NULL;
        if (!check(parser, TOKEN_COMMA)) {
            ret_expr = parse_expression(parser);
        }
        consume_comma(parser);
        return ast_create_return(ret_expr, line, col);
    }

    // Output !print and !printml as statement
    if (check(parser, TOKEN_BUILTIN_PRINT) || check(parser, TOKEN_BUILTIN_PRINTML)) {
        ASTNode *builtin_expr = parse_primary(parser);
        consume_comma(parser);
        return builtin_expr;
    }

    // If / ifelse / else
    if (match(parser, TOKEN_IF)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after if");
        ASTNode *cond = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after condition");
        ASTNodeList then_body = parse_block(parser);

        size_t ifelse_cap = 4;
        size_t ifelse_count = 0;
        ASTNode **ifelse_conds = malloc(sizeof(ASTNode*) * ifelse_cap);
        ASTNodeList *ifelse_bodies = malloc(sizeof(ASTNodeList) * ifelse_cap);

        while (match(parser, TOKEN_IFELSE)) {
            consume(parser, TOKEN_LPAREN, "Expected '(' after ifelse");
            ASTNode *ie_cond = parse_expression(parser);
            consume(parser, TOKEN_RPAREN, "Expected ')' after condition");
            ASTNodeList ie_body = parse_block(parser);

            if (ifelse_count >= ifelse_cap) {
                ifelse_cap *= 2;
                ifelse_conds = realloc(ifelse_conds, sizeof(ASTNode*) * ifelse_cap);
                ifelse_bodies = realloc(ifelse_bodies, sizeof(ASTNodeList) * ifelse_cap);
            }
            ifelse_conds[ifelse_count] = ie_cond;
            ifelse_bodies[ifelse_count] = ie_body;
            ifelse_count++;
        }

        ASTNodeList else_body;
        ast_node_list_init(&else_body);
        bool has_else = false;
        if (match(parser, TOKEN_ELSE)) {
            has_else = true;
            else_body = parse_block(parser);
        }

        ASTNode *node = ast_alloc_node(AST_IF, line, col);
        node->if_stmt.condition = cond;
        node->if_stmt.then_body = then_body;
        node->if_stmt.ifelse_conditions = ifelse_conds;
        node->if_stmt.ifelse_bodies = ifelse_bodies;
        node->if_stmt.ifelse_count = ifelse_count;
        node->if_stmt.else_body = else_body;
        node->if_stmt.has_else = has_else;
        return node;
    }

    // Loop (N) { ... }
    if (match(parser, TOKEN_LOOP)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after loop");
        ASTNode *count_expr = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after count");
        ASTNodeList body = parse_block(parser);

        ASTNode *node = ast_alloc_node(AST_LOOP, line, col);
        node->loop_stmt.count_expr = count_expr;
        node->loop_stmt.body = body;
        return node;
    }

    // While (cond) { ... }
    if (match(parser, TOKEN_WHILE)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after while");
        ASTNode *cond = parse_expression(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after condition");
        ASTNodeList body = parse_block(parser);

        ASTNode *node = ast_alloc_node(AST_WHILE, line, col);
        node->while_stmt.condition = cond;
        node->while_stmt.body = body;
        return node;
    }

    // Try / catch
    if (match(parser, TOKEN_TRY)) {
        ASTNodeList try_body = parse_block(parser);
        consume(parser, TOKEN_CATCH, "Expected 'catch' after try block");
        consume(parser, TOKEN_LPAREN, "Expected '(' after catch");
        Token err_var = consume(parser, TOKEN_IDENTIFIER, "Expected catch parameter name");
        consume(parser, TOKEN_RPAREN, "Expected ')' after catch parameter");
        ASTNodeList catch_body = parse_block(parser);

        ASTNode *node = ast_alloc_node(AST_TRY_CATCH, line, col);
        node->try_catch.try_body = try_body;
        node->try_catch.catch_var = strdup_safe(err_var.text);
        node->try_catch.catch_body = catch_body;
        return node;
    }

    // Uses
    if (match(parser, TOKEN_USES)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after uses");
        if (check(parser, TOKEN_RPAREN)) {
            syntax_error(parser->current_token.line, parser->current_token.col,
                         "Empty uses() declaration");
        }

        char **paths = NULL;
        size_t count = 0;
        size_t cap = 0;

        for (;;) {
            Token p = consume(parser, TOKEN_STRING,
                              "Expected quoted project path in uses(...)");
            for (size_t k = 0; k < count; k++) {
                if (strcmp(paths[k], p.text) == 0) {
                    syntax_error(p.line, p.col, "Duplicate uses entry '%s'", p.text);
                }
            }
            if (count + 1 > cap) {
                cap = cap < 4 ? 4 : cap * 2;
                paths = realloc(paths, sizeof(char *) * cap);
            }
            paths[count++] = strdup_safe(p.text);

            if (match(parser, TOKEN_COMMA)) {
                if (check(parser, TOKEN_RPAREN)) break; // optional trailing comma
                continue;
            }
            break;
        }

        consume(parser, TOKEN_RPAREN, "Expected ')' after uses(...) entries");
        consume(parser, TOKEN_COMMA, "Expected ',' after uses(...)");
        return ast_create_uses(paths, count, line, col);
    }

    // Modded
    if (match(parser, TOKEN_MODDED)) {
        consume(parser, TOKEN_LPAREN, "Expected '(' after modded");
        if (check(parser, TOKEN_RPAREN)) {
            syntax_error(parser->current_token.line, parser->current_token.col,
                         "Empty modded() declaration");
        }

        char **modules = NULL;
        size_t count = 0;
        size_t cap = 0;

        for (;;) {
            Token m = consume(parser, TOKEN_STRING,
                              "Expected quoted module name in modded(...)");
            for (size_t k = 0; k < count; k++) {
                if (strcmp(modules[k], m.text) == 0) {
                    syntax_error(m.line, m.col, "Duplicate modded entry '%s'", m.text);
                }
            }
            if (count + 1 > cap) {
                cap = cap < 4 ? 4 : cap * 2;
                modules = realloc(modules, sizeof(char *) * cap);
            }
            modules[count++] = strdup_safe(m.text);

            if (match(parser, TOKEN_COMMA)) {
                if (check(parser, TOKEN_RPAREN)) break;
                continue;
            }
            break;
        }

        consume(parser, TOKEN_RPAREN, "Expected ')' after modded(...) entries");
        consume(parser, TOKEN_COMMA, "Expected ',' after modded(...)");
        return ast_create_modded(modules, count, line, col);
    }

    // Assignment, function declaration, call statement, or expression statement
    if (check(parser, TOKEN_IDENTIFIER)) {
        Lexer saved = parser->lexer;
        Token ahead;
        do { ahead = lexer_next_token(&saved); } while (ahead.type == TOKEN_NEWLINE);
        TokenType at = ahead.type;
        token_free(&ahead);

        if (at == TOKEN_ASSIGN) {
            Token id_tok = advance(parser);
            consume(parser, TOKEN_ASSIGN, "Expected '=' in assignment");
            ASTNode *val_node = parse_expression(parser);
            consume_comma(parser);
            return ast_create_assign(id_tok.text, val_node, line, col);
        }

        if (at == TOKEN_LPAREN) {
            Token id_tok = advance(parser);
            consume(parser, TOKEN_LPAREN, "Expected '('");

            ASTNodeList args;
            ast_node_list_init(&args);
            char **params = NULL;
            size_t param_count = 0;
            size_t param_cap = 0;

            if (!check(parser, TOKEN_RPAREN)) {
                do {
                    if (check(parser, TOKEN_IDENTIFIER)) {
                        Token param_tok = advance(parser);
                        if (param_count + 1 > param_cap) {
                            param_cap = param_cap < 4 ? 4 : param_cap * 2;
                            params = realloc(params, sizeof(char*) * param_cap);
                        }
                        params[param_count++] = strdup_safe(param_tok.text);
                        ast_node_list_append(&args, ast_create_variable(param_tok.text, param_tok.line, param_tok.col));
                    } else {
                        ast_node_list_append(&args, parse_expression(parser));
                    }
                } while (match(parser, TOKEN_COMMA));
            }
            consume(parser, TOKEN_RPAREN, "Expected ')'");

            if (check(parser, TOKEN_LBRACE)) {
                // Function declaration
                ASTNodeList body = parse_block(parser);
                for (size_t i = 0; i < args.count; i++) {
                    ast_free(args.nodes[i]);
                }
                free(args.nodes);
                return ast_create_func_decl(id_tok.text, params, param_count, body, line, col);
            } else {
                // Function call statement
                for (size_t i = 0; i < param_count; i++) free(params[i]);
                free(params);
                consume_comma(parser);
                ASTNode *call_node = ast_create_call(id_tok.text, args, line, col);
                return call_node;
            }
        }
    }

    ASTNode *expr = parse_expression(parser);
    consume_comma(parser);
    ASTNode *stmt = ast_alloc_node(AST_EXPR_STMT, line, col);
    stmt->expr_stmt.expr = expr;
    return stmt;
}

void parser_init(Parser *parser, const char *source) {
    lexer_init(&parser->lexer, source);
    parser->had_error = false;
    parser->panic_mode = false;
    parser->require_main = true;
    parser->repl_mode = false;
    parser->lookahead_count = 0;
    advance(parser);
}

ASTNode *parser_parse(Parser *parser) {
    ASTNode *program = ast_create_program();
    bool has_main = false;

    while (!check(parser, TOKEN_EOF)) {
        ASTNode *stmt = parse_statement(parser);
        if (stmt) {
            if (stmt->type == AST_FUNC_DECL && strcmp(stmt->func_decl.name, "main") == 0) {
                has_main = true;
            }
            ast_node_list_append(&program->program.stmts, stmt);
        }
    }

    if (parser->require_main && !has_main) {
        syntax_error(1, 1, "Mandatory main() function entry point missing");
    }

    return program;
}

ASTNode *parser_parse_repl(Parser *parser) {
    parser->require_main = false;
    parser->repl_mode = true;
    return parser_parse(parser);
}

// Determines whether the accumulated source forms a syntactically complete input
// (balanced braces/parens/brackets, not inside a string or comment).
bool parser_is_complete(const char *source) {
    int braces = 0, parens = 0, brackets = 0;
    bool in_string = false;
    bool in_comment = false;
    for (size_t i = 0; source[i]; i++) {
        char c = source[i];
        if (in_comment) {
            if (c == '\n') in_comment = false;
            continue;
        }
        if (in_string) {
            if (c == '\\' && source[i+1]) { i++; continue; }
            if (c == '"') in_string = false;
            continue;
        }
        if (c == '#') { in_comment = true; continue; }
        if (c == '"') { in_string = true; continue; }
        if (c == '{') braces++;
        else if (c == '}') braces--;
        else if (c == '(') parens++;
        else if (c == ')') parens--;
        else if (c == '[') brackets++;
        else if (c == ']') brackets--;
    }
    return braces <= 0 && parens <= 0 && brackets <= 0 && !in_string;
}
