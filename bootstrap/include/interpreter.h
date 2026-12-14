#ifndef CAMELTHON_INTERPRETER_H
#define CAMELTHON_INTERPRETER_H

#include "ast.h"
#include "types.h"

typedef enum {
    VAL_NULL,
    VAL_INT,
    VAL_FLOAT,
    VAL_BOOL,
    VAL_STRING,
    VAL_LIST,
    VAL_FUNC,
    VAL_NATIVE_FUNC,
    VAL_RETURN_SIGNAL,
    VAL_ERROR_SIGNAL
} ValueType;

typedef struct Value Value;
typedef struct Environment Environment;
typedef struct Interpreter Interpreter;

// Signature for C-implemented ("native") functions callable from Camelthon.
// Implementations own their return Value and must not retain `args`.
typedef Value (*NativeFn)(Interpreter *interp, Value *args, size_t argc, int line);

typedef struct ValueList {
    Value *items;
    size_t count;
    size_t capacity;
} ValueList;

struct Value {
    ValueType type;
    union {
        int64_t int_val;
        double float_val;
        bool bool_val;
        char *string_val;
        ValueList list_val;
        struct {
            ASTNode *decl;
            Environment *closure;
        } func_val;
        NativeFn native_fn;
        Value *inner_val; // For return or error values
    };
};

typedef struct Symbol {
    char *name;
    Value value;
    bool is_mutable;
    DataType type_annotation;
    TypeExpr *type_expr; // advanced type expression (optional/union/generic/alias)
} Symbol;

struct Environment {
    Symbol *symbols;
    size_t count;
    size_t capacity;
    Environment *parent;
};

Environment *env_create(Environment *parent);
void env_free(Environment *env);
bool env_define(Environment *env, const char *name, Value val, bool is_mutable, DataType ann);
bool env_define_native(Environment *env, const char *name, NativeFn fn);
bool env_assign(Environment *env, const char *name, Value val, int line);
bool env_get(Environment *env, const char *name, Value *out_val);

Value value_create_null(void);
Value value_create_int(int64_t val);
Value value_create_float(double val);
Value value_create_bool(bool val);
Value value_create_string(const char *val);
Value value_create_list(ValueList items);
Value value_dup(Value v);
void value_free(Value v);
char *value_to_string(Value v);
bool value_is_equal(Value a, Value b);

struct Interpreter {
    Environment *global_env;
    bool had_runtime_error;
    TypeAliasTable type_aliases;
};

void interpreter_init(Interpreter *interp);
void interpreter_cleanup(Interpreter *interp);
Value evaluate_program(Interpreter *interp, ASTNode *program_node);
Value evaluate_node(Interpreter *interp, ASTNode *node, Environment *env);

bool env_define_full(Environment *env, const char *name, Value val, bool is_mutable, DataType ann, TypeExpr *type_expr);
TypeExpr *env_symbol_type_expr(Environment *env, const char *name);

#endif
