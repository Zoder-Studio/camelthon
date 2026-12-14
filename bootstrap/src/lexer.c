#include "../include/lexer.h"

void lexer_init(Lexer *lexer, const char *source) {
    lexer->source = source;
    lexer->length = strlen(source);
    lexer->pos = 0;
    lexer->line = 1;
    lexer->col = 1;
    lexer->at_line_start = true;
}

void token_free(Token *tok) {
    if (tok->text) {
        free(tok->text);
        tok->text = NULL;
    }
}

const char *token_type_name(TokenType type) {
    switch (type) {
        case TOKEN_EOF: return "EOF";
        case TOKEN_ERROR: return "ERROR";
        case TOKEN_NEWLINE: return "NEWLINE";
        case TOKEN_IDENTIFIER: return "IDENTIFIER";
        case TOKEN_INT: return "INT";
        case TOKEN_FLOAT: return "FLOAT";
        case TOKEN_STRING: return "STRING";
        case TOKEN_VAL: return "val";
        case TOKEN_VAR: return "var";
        case TOKEN_IF: return "if";
        case TOKEN_IFELSE: return "ifelse";
        case TOKEN_ELSE: return "else";
        case TOKEN_WHILE: return "while";
        case TOKEN_LOOP: return "loop";
        case TOKEN_RETURN: return "return";
        case TOKEN_TRY: return "try";
        case TOKEN_CATCH: return "catch";
        case TOKEN_TRUE: return "true";
        case TOKEN_FALSE: return "false";
        case TOKEN_NULL: return "null";
        case TOKEN_MODDED: return "modded";
        case TOKEN_USES: return "uses";
        case TOKEN_AND: return "and";
        case TOKEN_OR: return "or";
        case TOKEN_NOT: return "not";
        case TOKEN_TYPE_STRING: return "string";
        case TOKEN_TYPE_INT: return "int";
        case TOKEN_TYPE_FLOAT: return "float";
        case TOKEN_TYPE_BOOL: return "bool";
        case TOKEN_TYPE_LIST: return "list";
        case TOKEN_BUILTIN_PRINT: return "!print";
        case TOKEN_BUILTIN_PRINTML: return "!printml";
        case TOKEN_BUILTIN_INPUT: return "!input";
        case TOKEN_BUILTIN_COMMAND: return "!command";
        case TOKEN_PLUS: return "+";
        case TOKEN_MINUS: return "-";
        case TOKEN_STAR: return "*";
        case TOKEN_SLASH: return "/";
        case TOKEN_PERCENT: return "%";
        case TOKEN_ASSIGN: return "=";
        case TOKEN_COLON: return ":";
        case TOKEN_COMMA: return ",";
        case TOKEN_DOT: return ".";
        case TOKEN_EQ: return "==";
        case TOKEN_NE: return "!=";
        case TOKEN_LT: return "<";
        case TOKEN_GT: return ">";
        case TOKEN_LE: return "<=";
        case TOKEN_GE: return ">=";
        case TOKEN_LPAREN: return "(";
        case TOKEN_RPAREN: return ")";
        case TOKEN_LBRACE: return "{";
        case TOKEN_RBRACE: return "}";
        case TOKEN_LBRACKET: return "[";
        case TOKEN_RBRACKET: return "]";
        default: return "UNKNOWN";
    }
}

static char peek(Lexer *lexer) {
    if (lexer->pos >= lexer->length) return '\0';
    return lexer->source[lexer->pos];
}

static char peek_next(Lexer *lexer) {
    if (lexer->pos + 1 >= lexer->length) return '\0';
    return lexer->source[lexer->pos + 1];
}

static char advance(Lexer *lexer) {
    if (lexer->pos >= lexer->length) return '\0';
    char c = lexer->source[lexer->pos++];
    if (c == '\n') {
        lexer->line++;
        lexer->col = 1;
        lexer->at_line_start = true;
    } else {
        lexer->col++;
    }
    return c;
}

static Token make_token(TokenType type, const char *text, int line, int col) {
    Token tok;
    tok.type = type;
    tok.text = strdup_safe(text);
    tok.line = line;
    tok.col = col;
    tok.int_val = 0;
    tok.float_val = 0.0;
    return tok;
}

static void skip_whitespace_and_validate_indentation(Lexer *lexer) {
    while (lexer->pos < lexer->length) {
        if (lexer->at_line_start) {
            int space_count = 0;
            while (lexer->pos < lexer->length) {
                char c = lexer->source[lexer->pos];
                if (c == '\t') {
                    indentation_error(lexer->line, "Tabs are forbidden by default");
                } else if (c == ' ') {
                    space_count++;
                    lexer->pos++;
                    lexer->col++;
                } else {
                    break;
                }
            }
            char c = peek(lexer);
            if (c != '\n' && c != '\r' && c != '\0' && c != '#') {
                if (space_count % 4 != 0) {
                    indentation_error(lexer->line, "Inconsistent indentation level; must be multiples of 4 spaces");
                }
            }
            lexer->at_line_start = false;
        }

        char c = peek(lexer);
        if (c == ' ' || c == '\r') {
            advance(lexer);
        } else if (c == '#') {
            // Comment until newline
            while (peek(lexer) != '\n' && peek(lexer) != '\0') {
                advance(lexer);
            }
        } else {
            break;
        }
    }
}

Token lexer_next_token(Lexer *lexer) {
    skip_whitespace_and_validate_indentation(lexer);

    if (lexer->pos >= lexer->length) {
        return make_token(TOKEN_EOF, "", lexer->line, lexer->col);
    }

    int start_line = lexer->line;
    int start_col = lexer->col;
    char c = peek(lexer);

    if (c == '\n') {
        advance(lexer);
        return make_token(TOKEN_NEWLINE, "\n", start_line, start_col);
    }

    // Builtin instructions starting with '!' (only when followed by a letter)
    if (c == '!' && isalpha((unsigned char)peek_next(lexer))) {
        advance(lexer);
        char buf[64];
        int idx = 0;
        buf[idx++] = '!';
        while (isalpha(peek(lexer))) {
            if (idx < 63) buf[idx++] = advance(lexer);
            else advance(lexer);
        }
        buf[idx] = '\0';
        if (strcmp(buf, "!print") == 0) return make_token(TOKEN_BUILTIN_PRINT, buf, start_line, start_col);
        if (strcmp(buf, "!printml") == 0) return make_token(TOKEN_BUILTIN_PRINTML, buf, start_line, start_col);
        if (strcmp(buf, "!input") == 0) return make_token(TOKEN_BUILTIN_INPUT, buf, start_line, start_col);
        if (strcmp(buf, "!command") == 0) return make_token(TOKEN_BUILTIN_COMMAND, buf, start_line, start_col);
        syntax_error(start_line, start_col, "Unknown builtin directive '%s'", buf);
    }

    // Identifiers & Keywords
    if (isalpha(c) || c == '_') {
        size_t start_pos = lexer->pos;
        while (isalnum(peek(lexer)) || peek(lexer) == '_') {
            advance(lexer);
        }
        size_t len = lexer->pos - start_pos;
        char *word = malloc(len + 1);
        strncpy(word, lexer->source + start_pos, len);
        word[len] = '\0';

        TokenType type = TOKEN_IDENTIFIER;
        if (strcmp(word, "val") == 0) type = TOKEN_VAL;
        else if (strcmp(word, "var") == 0) type = TOKEN_VAR;
        else if (strcmp(word, "if") == 0) type = TOKEN_IF;
        else if (strcmp(word, "ifelse") == 0) type = TOKEN_IFELSE;
        else if (strcmp(word, "else") == 0) type = TOKEN_ELSE;
        else if (strcmp(word, "while") == 0) type = TOKEN_WHILE;
        else if (strcmp(word, "loop") == 0) type = TOKEN_LOOP;
        else if (strcmp(word, "return") == 0) type = TOKEN_RETURN;
        else if (strcmp(word, "try") == 0) type = TOKEN_TRY;
        else if (strcmp(word, "catch") == 0) type = TOKEN_CATCH;
        else if (strcmp(word, "true") == 0) type = TOKEN_TRUE;
        else if (strcmp(word, "false") == 0) type = TOKEN_FALSE;
        else if (strcmp(word, "null") == 0) type = TOKEN_NULL;
        else if (strcmp(word, "modded") == 0) type = TOKEN_MODDED;
        else if (strcmp(word, "uses") == 0) type = TOKEN_USES;
        else if (strcmp(word, "and") == 0) type = TOKEN_AND;
        else if (strcmp(word, "or") == 0) type = TOKEN_OR;
        else if (strcmp(word, "not") == 0) type = TOKEN_NOT;
        else if (strcmp(word, "string") == 0) type = TOKEN_TYPE_STRING;
        else if (strcmp(word, "int") == 0) type = TOKEN_TYPE_INT;
        else if (strcmp(word, "float") == 0) type = TOKEN_TYPE_FLOAT;
        else if (strcmp(word, "bool") == 0) type = TOKEN_TYPE_BOOL;
        else if (strcmp(word, "list") == 0) type = TOKEN_TYPE_LIST;

        Token tok = make_token(type, word, start_line, start_col);
        free(word);
        return tok;
    }

    // Numbers (int / float)
    if (isdigit(c)) {
        size_t start_pos = lexer->pos;
        bool is_float = false;
        while (isdigit(peek(lexer)) || peek(lexer) == '.') {
            if (peek(lexer) == '.') {
                if (is_float) break;
                is_float = true;
            }
            advance(lexer);
        }
        size_t len = lexer->pos - start_pos;
        char *numstr = malloc(len + 1);
        strncpy(numstr, lexer->source + start_pos, len);
        numstr[len] = '\0';

        Token tok;
        if (is_float) {
            tok = make_token(TOKEN_FLOAT, numstr, start_line, start_col);
            tok.float_val = atof(numstr);
        } else {
            tok = make_token(TOKEN_INT, numstr, start_line, start_col);
            tok.int_val = atoll(numstr);
        }
        free(numstr);
        return tok;
    }

    // Strings (single-line or multi-line)
    if (c == '"') {
        advance(lexer);
        size_t cap = 256;
        size_t len = 0;
        char *str = malloc(cap);

        while (peek(lexer) != '"' && peek(lexer) != '\0') {
            char ch = advance(lexer);
            if (ch == '\\' && peek(lexer) != '\0') {
                char esc = advance(lexer);
                if (esc == 'n') ch = '\n';
                else if (esc == 't') ch = '\t';
                else if (esc == 'r') ch = '\r';
                else if (esc == '\\') ch = '\\';
                else if (esc == '"') ch = '"';
                else ch = esc;
            }
            if (len + 2 >= cap) {
                cap *= 2;
                str = realloc(str, cap);
            }
            str[len++] = ch;
        }

        if (peek(lexer) != '"') {
            syntax_error(start_line, start_col, "Unterminated string literal");
        }
        advance(lexer); // closing quote
        str[len] = '\0';

        Token tok = make_token(TOKEN_STRING, str, start_line, start_col);
        free(str);
        return tok;
    }

    // Custom UTF-8 quotes/operators like «» or «=»
    if ((unsigned char)c == 0xC2 && (unsigned char)peek_next(lexer) == 0xAB) { // «
        advance(lexer); advance(lexer); // consume «
        // check if next is » (0xC2 0xBB) or =» (0x3D 0xC2 0xBB)
        if ((unsigned char)peek(lexer) == 0xC2 && (unsigned char)peek_next(lexer) == 0xBB) {
            advance(lexer); advance(lexer);
            return make_token(TOKEN_NE, "«»", start_line, start_col);
        } else if (peek(lexer) == '=' && (unsigned char)lexer->source[lexer->pos+1] == 0xC2 && (unsigned char)lexer->source[lexer->pos+2] == 0xBB) {
            advance(lexer); advance(lexer); advance(lexer);
            return make_token(TOKEN_LE, "«=»", start_line, start_col);
        }
    }

    // Operators & Punctuation
    advance(lexer);
    switch (c) {
        case '+': return make_token(TOKEN_PLUS, "+", start_line, start_col);
        case '-': return make_token(TOKEN_MINUS, "-", start_line, start_col);
        case '*': return make_token(TOKEN_STAR, "*", start_line, start_col);
        case '/': return make_token(TOKEN_SLASH, "/", start_line, start_col);
        case '%': return make_token(TOKEN_PERCENT, "%", start_line, start_col);
        case ':': return make_token(TOKEN_COLON, ":", start_line, start_col);
        case ',': return make_token(TOKEN_COMMA, ",", start_line, start_col);
        case '.': return make_token(TOKEN_DOT, ".", start_line, start_col);
        case '(': return make_token(TOKEN_LPAREN, "(", start_line, start_col);
        case ')': return make_token(TOKEN_RPAREN, ")", start_line, start_col);
        case '{': return make_token(TOKEN_LBRACE, "{", start_line, start_col);
        case '}': return make_token(TOKEN_RBRACE, "}", start_line, start_col);
        case '[': return make_token(TOKEN_LBRACKET, "[", start_line, start_col);
        case ']': return make_token(TOKEN_RBRACKET, "]", start_line, start_col);
        case '=':
            if (peek(lexer) == '=') { advance(lexer); return make_token(TOKEN_EQ, "==", start_line, start_col); }
            return make_token(TOKEN_ASSIGN, "=", start_line, start_col);
        case '!':
            if (peek(lexer) == '=') { advance(lexer); return make_token(TOKEN_NE, "!=", start_line, start_col); }
            syntax_error(start_line, start_col, "Unexpected character '!'");
        case '<':
            if (peek(lexer) == '=') { advance(lexer); return make_token(TOKEN_LE, "<=", start_line, start_col); }
            return make_token(TOKEN_LT, "<", start_line, start_col);
        case '>':
            if (peek(lexer) == '=') { advance(lexer); return make_token(TOKEN_GE, ">=", start_line, start_col); }
            return make_token(TOKEN_GT, ">", start_line, start_col);
    }

    syntax_error(start_line, start_col, "Unexpected character '%c'", c);
    return make_token(TOKEN_ERROR, "", start_line, start_col);
}
