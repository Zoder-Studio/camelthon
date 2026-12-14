#include "../include/types.h"
#include "../include/interpreter.h"
#include "../include/common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void type_alias_table_init(TypeAliasTable *table) {
    table->items = NULL;
    table->count = 0;
    table->capacity = 0;
}

void type_alias_table_free(TypeAliasTable *table) {
    for (size_t i = 0; i < table->count; i++) {
        free(table->items[i].name);
        type_expr_free(table->items[i].type_expr);
    }
    free(table->items);
    table->items = NULL;
    table->count = 0;
    table->capacity = 0;
}

bool type_alias_table_define(TypeAliasTable *table, const char *name, TypeExpr *type_expr) {
    for (size_t i = 0; i < table->count; i++) {
        if (strcmp(table->items[i].name, name) == 0) {
            // Redefinition: replace.
            free(table->items[i].name);
            type_expr_free(table->items[i].type_expr);
            table->items[i].name = strdup_safe(name);
            table->items[i].type_expr = type_expr;
            return true;
        }
    }
    if (table->count + 1 > table->capacity) {
        table->capacity = table->capacity < 8 ? 8 : table->capacity * 2;
        table->items = realloc(table->items, sizeof(TypeAlias) * table->capacity);
        if (!table->items) fatal_error("Out of memory allocating type alias table");
    }
    table->items[table->count].name = strdup_safe(name);
    table->items[table->count].type_expr = type_expr;
    table->count++;
    return true;
}

TypeExpr *type_alias_table_resolve(TypeAliasTable *table, const char *name) {
    for (size_t i = 0; i < table->count; i++) {
        if (strcmp(table->items[i].name, name) == 0) {
            return table->items[i].type_expr;
        }
    }
    return NULL;
}

static ValueType named_type_to_value_type(const char *name) {
    if (strcmp(name, "int") == 0) return VAL_INT;
    if (strcmp(name, "integer") == 0) return VAL_INT;
    if (strcmp(name, "float") == 0) return VAL_FLOAT;
    if (strcmp(name, "real") == 0) return VAL_FLOAT;
    if (strcmp(name, "double") == 0) return VAL_FLOAT;
    if (strcmp(name, "string") == 0) return VAL_STRING;
    if (strcmp(name, "str") == 0) return VAL_STRING;
    if (strcmp(name, "bool") == 0) return VAL_BOOL;
    if (strcmp(name, "boolean") == 0) return VAL_BOOL;
    if (strcmp(name, "list") == 0) return VAL_LIST;
    if (strcmp(name, "array") == 0) return VAL_LIST;
    if (strcmp(name, "null") == 0) return VAL_NULL;
    if (strcmp(name, "any") == 0 || strcmp(name, "dynamic") == 0 || strcmp(name, "unknown") == 0) {
        return (ValueType)-1; // sentinel: matches anything
    }
    return (ValueType)-2; // unknown user type: permissive at runtime
}

DataType value_data_type(Value v) {
    switch (v.type) {
        case VAL_NULL: return DATA_TYPE_NULL;
        case VAL_INT: return DATA_TYPE_INT;
        case VAL_FLOAT: return DATA_TYPE_FLOAT;
        case VAL_BOOL: return DATA_TYPE_BOOL;
        case VAL_STRING: return DATA_TYPE_STRING;
        case VAL_LIST: return DATA_TYPE_LIST;
        default: return DATA_TYPE_ANY;
    }
}

bool data_type_compatible(DataType dst, DataType src) {
    if (dst == DATA_TYPE_ANY || src == DATA_TYPE_ANY) return true;
    if (dst == src) return true;
    if (dst == DATA_TYPE_FLOAT && src == DATA_TYPE_INT) return true; // widening
    if (src == DATA_TYPE_NULL && dst == DATA_TYPE_NULL) return true;
    return false;
}

static bool type_expr_matches_inner(TypeExpr *tex, Value v, TypeAliasTable *aliases, int line) {
    if (!tex) return true;

    switch (tex->kind) {
        case TYPE_NAMED: {
            ValueType vt = named_type_to_value_type(tex->name);
            if (vt == (ValueType)-1) return true; // any
            if (vt == (ValueType)-2) {
                // Unknown/user type: resolve through the alias table if possible.
                if (aliases && tex->name) {
                    TypeExpr *resolved = type_alias_table_resolve(aliases, tex->name);
                    if (resolved) return type_expr_matches_inner(resolved, v, aliases, line);
                }
                return true; // permissive
            }
            return v.type == vt;
        }
        case TYPE_OPTIONAL: {
            if (v.type == VAL_NULL) return true;
            if (tex->arg_count == 1) {
                return type_expr_matches_inner(tex->args[0], v, aliases, line);
            }
            return true;
        }
        case TYPE_UNION: {
            for (size_t i = 0; i < tex->arg_count; i++) {
                if (type_expr_matches_inner(tex->args[i], v, aliases, line)) return true;
            }
            return false;
        }
        case TYPE_GENERIC: {
            // Container-level check at runtime; element args are compile-time.
            if (strcmp(tex->name, "List") == 0 || strcmp(tex->name, "list") == 0) {
                return v.type == VAL_LIST;
            }
            if (strcmp(tex->name, "Map") == 0 || strcmp(tex->name, "map") == 0) {
                return v.type == VAL_LIST; // lists used as maps until a map type exists
            }
            return true;
        }
        case TYPE_ALIAS_REF: {
            TypeExpr *resolved = type_alias_table_resolve(aliases, tex->name);
            if (resolved) {
                return type_expr_matches_inner(resolved, v, aliases, line);
            }
            // Fall back to named lookup.
            ValueType vt = named_type_to_value_type(tex->name);
            if (vt == (ValueType)-1) return true;
            if (vt == (ValueType)-2) return true;
            return v.type == vt;
        }
        default:
            return true;
    }
}

bool type_expr_matches(TypeExpr *tex, Value v, TypeAliasTable *aliases, int line) {
    bool ok = type_expr_matches_inner(tex, v, aliases, line);
    if (!ok) {
        char *rendered = type_expr_to_string(tex, aliases);
        snprintf(cmltn_error_message, sizeof(cmltn_error_message),
                 "Type mismatch: expected %s but got %s", rendered,
                 value_data_type(v) == DATA_TYPE_INT ? "int" :
                 value_data_type(v) == DATA_TYPE_FLOAT ? "float" :
                 value_data_type(v) == DATA_TYPE_STRING ? "string" :
                 value_data_type(v) == DATA_TYPE_BOOL ? "bool" :
                 value_data_type(v) == DATA_TYPE_LIST ? "list" : "null");
        free(rendered);
    }
    return ok;
}

static void render_type_expr(TypeExpr *tex, TypeAliasTable *aliases, char *out, size_t *pos, size_t cap) {
    if (*pos + 1 >= cap) return;
    switch (tex->kind) {
        case TYPE_NAMED:
        case TYPE_ALIAS_REF: {
            const char *n = tex->name ? tex->name : "?";
            size_t len = strlen(n);
            if (*pos + len < cap) { memcpy(out + *pos, n, len); *pos += len; }
            break;
        }
        case TYPE_OPTIONAL: {
            const char *prefix = tex->arg_count == 1 ? "" : "optional(";
            size_t plen = strlen(prefix);
            if (*pos + plen < cap) { memcpy(out + *pos, prefix, plen); *pos += plen; }
            if (tex->arg_count == 1) {
                render_type_expr(tex->args[0], aliases, out, pos, cap);
                if (*pos + 1 < cap) out[(*pos)++] = '?';
            } else {
                for (size_t i = 0; i < tex->arg_count; i++) {
                    if (i) { if (*pos + 1 < cap) out[(*pos)++] = ','; }
                    render_type_expr(tex->args[i], aliases, out, pos, cap);
                }
                if (*pos + 1 < cap) out[(*pos)++] = ')';
            }
            break;
        }
        case TYPE_UNION: {
            for (size_t i = 0; i < tex->arg_count; i++) {
                if (i) { if (*pos + 3 < cap) { memcpy(out + *pos, " | ", 3); *pos += 3; } }
                render_type_expr(tex->args[i], aliases, out, pos, cap);
            }
            break;
        }
        case TYPE_GENERIC: {
            const char *n = tex->name ? tex->name : "Generic";
            size_t len = strlen(n);
            if (*pos + len < cap) { memcpy(out + *pos, n, len); *pos += len; }
            if (tex->arg_count > 0) {
                if (*pos + 1 < cap) out[(*pos)++] = '<';
                for (size_t i = 0; i < tex->arg_count; i++) {
                    if (i) { if (*pos + 1 < cap) out[(*pos)++] = ','; }
                    render_type_expr(tex->args[i], aliases, out, pos, cap);
                }
                if (*pos + 1 < cap) out[(*pos)++] = '>';
            }
            break;
        }
        default:
            break;
    }
}

char *type_expr_to_string(TypeExpr *tex, TypeAliasTable *aliases) {
    if (!tex) {
        char *s = malloc(5);
        if (s) { strcpy(s, "any"); }
        return s;
    }
    char *buf = malloc(1024);
    if (!buf) return NULL;
    buf[0] = '\0';
    size_t pos = 0;
    render_type_expr(tex, aliases, buf, &pos, 1024);
    buf[pos] = '\0';
    return buf;
}

bool check_var_decl_type(TypeExpr *tex, Value init, TypeAliasTable *aliases, int line, const char *name) {
    if (!tex) return true;
    if (type_expr_matches_inner(tex, init, aliases, line)) return true;
    char *rendered = type_expr_to_string(tex, aliases);
    const char *got = value_data_type(init) == DATA_TYPE_INT ? "int" :
                      value_data_type(init) == DATA_TYPE_FLOAT ? "float" :
                      value_data_type(init) == DATA_TYPE_STRING ? "string" :
                      value_data_type(init) == DATA_TYPE_BOOL ? "bool" :
                      value_data_type(init) == DATA_TYPE_LIST ? "list" : "null";
    snprintf(cmltn_error_message, sizeof(cmltn_error_message),
             "Type mismatch for '%s': expected %s but got %s", name, rendered ? rendered : "?", got);
    free(rendered);
    return false;
}
