#ifndef CAMELTHON_AST_H
#define CAMELTHON_AST_H

#include "common.h"
#include "lexer.h"

typedef enum {
    AST_PROGRAM,
    AST_FUNC_DECL,
    AST_VAR_DECL,
    AST_ASSIGN,
    AST_RETURN,
    AST_IF,
    AST_WHILE,
    AST_LOOP,
    AST_TRY_CATCH,
    AST_EXPR_STMT,
    AST_BINARY,
    AST_UNARY,
    AST_CALL,
    AST_BUILTIN_PRINT,
    AST_BUILTIN_PRINTML,
    AST_BUILTIN_INPUT,
    AST_LITERAL_INT,
    AST_LITERAL_FLOAT,
    AST_LITERAL_STRING,
    AST_LITERAL_BOOL,
    AST_LITERAL_NULL,
    AST_LITERAL_LIST,
    AST_VARIABLE,
    AST_USES,
    AST_MODDED,
    AST_TYPE_ALIAS,
    AST_INDEX,
    AST_BUILTIN_COMMAND
} ASTNodeType;

typedef enum {
    DATA_TYPE_ANY,
    DATA_TYPE_STRING,
    DATA_TYPE_INT,
    DATA_TYPE_FLOAT,
    DATA_TYPE_BOOL,
    DATA_TYPE_LIST,
    DATA_TYPE_NULL
} DataType;

typedef struct TypeExpr TypeExpr;

typedef enum {
    TYPE_NAMED,        // int, string, Bool, user-defined name
    TYPE_OPTIONAL,     // T?
    TYPE_UNION,        // A | B | ...
    TYPE_GENERIC,      // List<T>, Map<K, V>
    TYPE_ALIAS_REF     // reference to a declared type alias
} TypeKind;

struct TypeExpr {
    TypeKind kind;
    char *name;          // base name for NAMED / ALIAS_REF / generic
    TypeExpr **args;     // type arguments for OPTIONAL(1) / UNION(N) / GENERIC(N)
    size_t arg_count;
    int line;
    int col;
};

typedef struct ASTNode ASTNode;

typedef struct ASTNodeList {
    ASTNode **nodes;
    size_t count;
    size_t capacity;
} ASTNodeList;

struct ASTNode {
    ASTNodeType type;
    int line;
    int col;

    union {
        struct {
            ASTNodeList stmts;
        } program;

        struct {
            char *name;
            char **params;
            size_t param_count;
            ASTNodeList body;
            // Additional qualified names registered for this function when it is
            // imported (project path key, basename prefix, explicit alias).
            char **extra_names;
            size_t extra_name_count;
        } func_decl;

        struct {
            bool is_mutable; // false for val, true for var
            char *name;
            DataType type_annotation;
            TypeExpr *type_expr; // advanced type expression (optional/union/generic/alias)
            ASTNode *initializer;
        } var_decl;

        struct {
            char *name;
            ASTNode *value;
        } assign;

        struct {
            ASTNode *value;
        } return_stmt;

        struct {
            ASTNode *condition;
            ASTNodeList then_body;
            ASTNode **ifelse_conditions;
            ASTNodeList *ifelse_bodies;
            size_t ifelse_count;
            ASTNodeList else_body;
            bool has_else;
        } if_stmt;

        struct {
            ASTNode *condition;
            ASTNodeList body;
        } while_stmt;

        struct {
            ASTNode *count_expr;
            ASTNodeList body;
        } loop_stmt;

        struct {
            ASTNodeList try_body;
            char *catch_var;
            ASTNodeList catch_body;
        } try_catch;

        struct {
            ASTNode *expr;
        } expr_stmt;

        struct {
            TokenType op;
            ASTNode *left;
            ASTNode *right;
        } binary;

        struct {
            TokenType op;
            ASTNode *operand;
        } unary;

        struct {
            char *name;
            ASTNodeList args;
        } call;

        struct {
            ASTNode *arg;
        } print_stmt;

        struct {
            ASTNode *arg;
        } printml_stmt;

        struct {
            ASTNode *prompt;
        } input_expr;

        int64_t int_val;
        double float_val;
        char *string_val;
        bool bool_val;

        struct {
            ASTNodeList elements;
        } list_val;

        char *var_name;

        struct {
            char **paths;        // project-root absolute paths; "*" suffix = wildcard
            char **aliases;      // parallel to paths; NULL when no alias
            size_t count;
        } uses;

        struct {
            ASTNode *command;    // string expression
            ASTNode *timeout_ms; // optional int expression
        } command;

        struct {
            char **modules;
            size_t module_count;
        } modded;

        struct {
            char *name;
            TypeExpr *type_expr;
        } type_alias;

        struct {
            ASTNode *object;
            ASTNode *index;
        } index_expr;
    };
};

ASTNode *ast_alloc_node(ASTNodeType type, int line, int col);
ASTNode *ast_create_program(void);
ASTNode *ast_create_func_decl(const char *name, char **params, size_t param_count, ASTNodeList body, int line, int col);
ASTNode *ast_create_var_decl(bool is_mutable, const char *name, DataType type_ann, ASTNode *initializer, int line, int col);
ASTNode *ast_create_var_decl_typed(bool is_mutable, const char *name, DataType type_ann, TypeExpr *type_expr, ASTNode *initializer, int line, int col);
ASTNode *ast_create_assign(const char *name, ASTNode *value, int line, int col);
ASTNode *ast_create_return(ASTNode *value, int line, int col);
ASTNode *ast_create_binary(TokenType op, ASTNode *left, ASTNode *right, int line, int col);
ASTNode *ast_create_unary(TokenType op, ASTNode *operand, int line, int col);
ASTNode *ast_create_call(const char *name, ASTNodeList args, int line, int col);
ASTNode *ast_create_print(ASTNode *arg, int line, int col);
ASTNode *ast_create_printml(ASTNode *arg, int line, int col);
ASTNode *ast_create_input(ASTNode *prompt, int line, int col);
ASTNode *ast_create_literal_int(int64_t val, int line, int col);
ASTNode *ast_create_literal_float(double val, int line, int col);
ASTNode *ast_create_literal_string(const char *val, int line, int col);
ASTNode *ast_create_literal_bool(bool val, int line, int col);
ASTNode *ast_create_literal_null(int line, int col);
ASTNode *ast_create_literal_list(ASTNodeList elements, int line, int col);
ASTNode *ast_create_variable(const char *name, int line, int col);
ASTNode *ast_create_uses(char **paths, size_t count, int line, int col);
ASTNode *ast_create_command(ASTNode *command, ASTNode *timeout_ms, int line, int col);
void ast_func_decl_add_name(ASTNode *node, const char *name);
ASTNode *ast_create_modded(char **modules, size_t count, int line, int col);
ASTNode *ast_create_type_alias(const char *name, TypeExpr *type_expr, int line, int col);
ASTNode *ast_create_index(ASTNode *object, ASTNode *index, int line, int col);

TypeExpr *type_expr_create(TypeKind kind, const char *name, TypeExpr **args, size_t arg_count, int line, int col);
void type_expr_free(TypeExpr *tex);

void ast_node_list_init(ASTNodeList *list);
void ast_node_list_append(ASTNodeList *list, ASTNode *node);
void ast_free(ASTNode *node);

#endif
