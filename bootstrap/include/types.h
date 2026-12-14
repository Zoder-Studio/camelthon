#ifndef CAMELTHON_TYPES_H
#define CAMELTHON_TYPES_H

#include "ast.h"

typedef struct Value Value;

// A declared type alias (name -> TypeExpr).
typedef struct {
    char *name;
    TypeExpr *type_expr;
} TypeAlias;

typedef struct {
    TypeAlias *items;
    size_t count;
    size_t capacity;
} TypeAliasTable;

void type_alias_table_init(TypeAliasTable *table);
void type_alias_table_free(TypeAliasTable *table);
bool type_alias_table_define(TypeAliasTable *table, const char *name, TypeExpr *type_expr);
TypeExpr *type_alias_table_resolve(TypeAliasTable *table, const char *name);

// Convert a runtime Value to its erased DataType for inference / diagnostics.
DataType value_data_type(Value v);

// Check whether a runtime value conforms to a type expression (erased/container level).
// Sets cmltn_error_message on failure and returns false.
bool type_expr_matches(TypeExpr *tex, Value v, TypeAliasTable *aliases, int line);

// Check whether two data types are compatible for assignment (with promotion).
bool data_type_compatible(DataType dst, DataType src);

// Human-readable rendering of a type expression (for diagnostics).
char *type_expr_to_string(TypeExpr *tex, TypeAliasTable *aliases);

// Check a var-declaration initializer against its declared type (advanced syntax).
// Returns false and sets cmltn_error_message on mismatch.
bool check_var_decl_type(TypeExpr *tex, Value init, TypeAliasTable *aliases, int line, const char *name);

#endif
