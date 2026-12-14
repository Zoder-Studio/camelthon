#include "../include/interpreter.h"
#include "../include/permissions.h"
#include "../runtime/command_core.h"
#include "../include/native.h"

Environment *env_create(Environment *parent) {
    Environment *env = calloc(1, sizeof(Environment));
    env->parent = parent;
    return env;
}

void env_free(Environment *env) {
    if (!env) return;
    for (size_t i = 0; i < env->count; i++) {
        free(env->symbols[i].name);
        value_free(env->symbols[i].value);
        type_expr_free(env->symbols[i].type_expr);
    }
    free(env->symbols);
    free(env);
}

Value value_create_null(void) {
    Value v;
    v.type = VAL_NULL;
    return v;
}

Value value_create_int(int64_t val) {
    Value v;
    v.type = VAL_INT;
    v.int_val = val;
    return v;
}

Value value_create_float(double val) {
    Value v;
    v.type = VAL_FLOAT;
    v.float_val = val;
    return v;
}

Value value_create_bool(bool val) {
    Value v;
    v.type = VAL_BOOL;
    v.bool_val = val;
    return v;
}

Value value_create_string(const char *val) {
    Value v;
    v.type = VAL_STRING;
    v.string_val = strdup_safe(val ? val : "");
    return v;
}

Value value_create_list(ValueList items) {
    Value v;
    v.type = VAL_LIST;
    v.list_val = items;
    return v;
}

Value value_dup(Value v) {
    Value ret = v;
    if (v.type == VAL_STRING) {
        ret.string_val = strdup_safe(v.string_val);
    } else if (v.type == VAL_LIST) {
        ValueList new_list;
        new_list.count = v.list_val.count;
        new_list.capacity = v.list_val.count;
        new_list.items = malloc(sizeof(Value) * new_list.capacity);
        for (size_t i = 0; i < v.list_val.count; i++) {
            new_list.items[i] = value_dup(v.list_val.items[i]);
        }
        ret.list_val = new_list;
    } else if (v.type == VAL_RETURN_SIGNAL || v.type == VAL_ERROR_SIGNAL) {
        ret.inner_val = malloc(sizeof(Value));
        *ret.inner_val = value_dup(*v.inner_val);
    }
    return ret;
}

void value_free(Value v) {
    if (v.type == VAL_STRING) {
        free(v.string_val);
    } else if (v.type == VAL_LIST) {
        for (size_t i = 0; i < v.list_val.count; i++) {
            value_free(v.list_val.items[i]);
        }
        free(v.list_val.items);
    } else if (v.type == VAL_RETURN_SIGNAL || v.type == VAL_ERROR_SIGNAL) {
        if (v.inner_val) {
            value_free(*v.inner_val);
            free(v.inner_val);
        }
    }
}

char *value_to_string(Value v) {
    char buf[128];
    switch (v.type) {
        case VAL_NULL:
            return strdup_safe("null");
        case VAL_INT:
            snprintf(buf, sizeof(buf), "%ld", (long)v.int_val);
            return strdup_safe(buf);
        case VAL_FLOAT:
            snprintf(buf, sizeof(buf), "%g", v.float_val);
            return strdup_safe(buf);
        case VAL_BOOL:
            return strdup_safe(v.bool_val ? "true" : "false");
        case VAL_STRING:
            return strdup_safe(v.string_val);
        case VAL_LIST: {
            size_t cap = 256;
            size_t len = 0;
            char *res = malloc(cap);
            res[len++] = '[';
            for (size_t i = 0; i < v.list_val.count; i++) {
                if (i > 0) {
                    if (len + 3 >= cap) { cap *= 2; res = realloc(res, cap); }
                    res[len++] = ','; res[len++] = ' ';
                }
                char *s = value_to_string(v.list_val.items[i]);
                size_t slen = strlen(s);
                if (len + slen + 2 >= cap) { cap = cap * 2 + slen; res = realloc(res, cap); }
                strcpy(res + len, s);
                len += slen;
                free(s);
            }
            res[len++] = ']';
            res[len] = '\0';
            return res;
        }
        case VAL_FUNC:
            return strdup_safe("<function>");
        default:
            return strdup_safe("<value>");
    }
}

static int value_compare(Value a, Value b, bool *ok) {
    *ok = true;
    if (a.type == VAL_INT && b.type == VAL_INT) return (a.int_val < b.int_val) ? -1 : (a.int_val > b.int_val ? 1 : 0);
    if (a.type == VAL_INT && b.type == VAL_FLOAT) { double x = (double)a.int_val, y = b.float_val; return (x<y)?-1:(x>y?1:0); }
    if (a.type == VAL_FLOAT && b.type == VAL_INT) { double x = a.float_val, y = (double)b.int_val; return (x<y)?-1:(x>y?1:0); }
    if (a.type == VAL_FLOAT && b.type == VAL_FLOAT) return (a.float_val < b.float_val) ? -1 : (a.float_val > b.float_val ? 1 : 0);
    if (a.type == VAL_STRING && b.type == VAL_STRING) return strcmp(a.string_val, b.string_val);
    *ok = false;
    return 0;
}

bool value_is_equal(Value a, Value b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case VAL_NULL: return true;
        case VAL_INT: return a.int_val == b.int_val;
        case VAL_FLOAT: return a.float_val == b.float_val;
        case VAL_BOOL: return a.bool_val == b.bool_val;
        case VAL_STRING: return strcmp(a.string_val, b.string_val) == 0;
        default: return false;
    }
}

bool env_define_full(Environment *env, const char *name, Value val, bool is_mutable, DataType ann, TypeExpr *type_expr) {
    // Check if basic type annotation is violated
    if (ann != DATA_TYPE_ANY) {
        if (ann == DATA_TYPE_STRING && val.type != VAL_STRING) type_error(0, "Type mismatch in variable declaration (expected string)");
        if (ann == DATA_TYPE_INT && val.type != VAL_INT) type_error(0, "Type mismatch in variable declaration (expected int)");
        if (ann == DATA_TYPE_FLOAT && val.type != VAL_FLOAT) type_error(0, "Type mismatch in variable declaration (expected float)");
        if (ann == DATA_TYPE_BOOL && val.type != VAL_BOOL) type_error(0, "Type mismatch in variable declaration (expected bool)");
        if (ann == DATA_TYPE_LIST && val.type != VAL_LIST) type_error(0, "Type mismatch in variable declaration (expected list)");
    }

    for (size_t i = 0; i < env->count; i++) {
        if (strcmp(env->symbols[i].name, name) == 0) {
            value_free(env->symbols[i].value);
            type_expr_free(env->symbols[i].type_expr);
            env->symbols[i].value = value_dup(val);
            env->symbols[i].is_mutable = is_mutable;
            env->symbols[i].type_annotation = ann;
            env->symbols[i].type_expr = type_expr; // takes ownership
            return true;
        }
    }
    if (env->count + 1 > env->capacity) {
        env->capacity = env->capacity < 8 ? 8 : env->capacity * 2;
        env->symbols = realloc(env->symbols, sizeof(Symbol) * env->capacity);
    }
    env->symbols[env->count].name = strdup_safe(name);
    env->symbols[env->count].value = value_dup(val);
    env->symbols[env->count].is_mutable = is_mutable;
    env->symbols[env->count].type_annotation = ann;
    env->symbols[env->count].type_expr = type_expr; // takes ownership
    env->count++;
    return true;
}

bool env_define(Environment *env, const char *name, Value val, bool is_mutable, DataType ann) {
    return env_define_full(env, name, val, is_mutable, ann, NULL);
}

bool env_define_native(Environment *env, const char *name, NativeFn fn) {
    Value v;
    v.type = VAL_NATIVE_FUNC;
    v.native_fn = fn;
    return env_define_full(env, name, v, false, DATA_TYPE_ANY, NULL);
}

bool env_assign(Environment *env, const char *name, Value val, int line) {
    for (size_t i = 0; i < env->count; i++) {
        if (strcmp(env->symbols[i].name, name) == 0) {
            if (!env->symbols[i].is_mutable) {
                runtime_error(line, "Cannot reassign immutable variable 'val'");
            }
            value_free(env->symbols[i].value);
            env->symbols[i].value = value_dup(val);
            return true;
        }
    }
    if (env->parent) {
        return env_assign(env->parent, name, val, line);
    }
    runtime_error(line, "Undefined variable in assignment");
    return false;
}

bool env_get(Environment *env, const char *name, Value *out_val) {
    for (size_t i = 0; i < env->count; i++) {
        if (strcmp(env->symbols[i].name, name) == 0) {
            *out_val = value_dup(env->symbols[i].value);
            return true;
        }
    }
    if (env->parent) {
        return env_get(env->parent, name, out_val);
    }
    return false;
}

TypeExpr *env_symbol_type_expr(Environment *env, const char *name) {
    for (size_t i = 0; i < env->count; i++) {
        if (strcmp(env->symbols[i].name, name) == 0) {
            return env->symbols[i].type_expr;
        }
    }
    if (env->parent) {
        return env_symbol_type_expr(env->parent, name);
    }
    return NULL;
}

void interpreter_init(Interpreter *interp) {
    interp->global_env = env_create(NULL);
    interp->had_runtime_error = false;
    type_alias_table_init(&interp->type_aliases);
    native_register_builtins(interp->global_env);
}

void interpreter_cleanup(Interpreter *interp) {
    env_free(interp->global_env);
    type_alias_table_free(&interp->type_aliases);
}

static char *process_printml(const char *raw) {
    // Process printml multiline formatting:
    // Strip leading indentation based on the first non-empty line or baseline
    // Preserve internal space structure & blank lines
    if (!raw) return strdup_safe("");

    // Find min indentation of non-empty lines after line 0 if applicable
    size_t len = strlen(raw);
    char *copy = strdup_safe(raw);
    
    // Split into lines
    size_t line_count = 0;
    char **lines = NULL;
    size_t cap = 8;
    lines = malloc(sizeof(char*) * cap);

    char *start = copy;
    for (size_t i = 0; i <= len; i++) {
        if (copy[i] == '\n' || copy[i] == '\0') {
            char old = copy[i];
            copy[i] = '\0';
            if (line_count + 1 > cap) {
                cap *= 2;
                lines = realloc(lines, sizeof(char*) * cap);
            }
            lines[line_count++] = start;
            start = copy + i + 1;
            if (old == '\0') break;
        }
    }

    // Drop a leading empty line (immediately after the opening quote).
    size_t start_idx = 0;
    if (line_count > 1 && lines[0][0] == '\0') start_idx = 1;

    // Drop trailing whitespace-only lines (e.g. the closing-quote indentation),
    // while preserving intentional internal blank lines.
    size_t end_idx = line_count;
    while (end_idx > start_idx + 1) {
        char *l = lines[end_idx - 1];
        bool blank = true;
        for (char *p = l; *p; p++) {
            if (*p != ' ' && *p != '\t' && *p != '\r') { blank = false; break; }
        }
        if (blank) end_idx--; else break;
    }

    // Determine baseline indentation to strip
    int min_indent = -1;
    for (size_t i = start_idx + 1; i < end_idx; i++) {
        char *l = lines[i];
        int spaces = 0;
        while (l[spaces] == ' ') spaces++;
        if (l[spaces] != '\0') { // non-blank line
            if (min_indent == -1 || spaces < min_indent) {
                min_indent = spaces;
            }
        }
    }
    if (min_indent == -1) min_indent = 0;

    size_t out_cap = len + 1;
    char *out = malloc(out_cap);
    out[0] = '\0';
    size_t out_len = 0;

    for (size_t i = start_idx; i < end_idx; i++) {
        char *l = lines[i];
        if (i > start_idx) {
            int spaces = 0;
            while (l[spaces] == ' ' && spaces < min_indent) spaces++;
            l += spaces;
        }
        size_t llen = strlen(l);
        if (out_len + llen + 2 >= out_cap) {
            out_cap = out_cap * 2 + llen + 2;
            out = realloc(out, out_cap);
        }
        strcpy(out + out_len, l);
        out_len += llen;
        if (i + 1 < end_idx) {
            out[out_len++] = '\n';
            out[out_len] = '\0';
        }
    }

    free(lines);
    free(copy);
    return out;
}

Value evaluate_node(Interpreter *interp, ASTNode *node, Environment *env) {
    if (!node) return value_create_null();

    switch (node->type) {
        case AST_LITERAL_INT: return value_create_int(node->int_val);
        case AST_LITERAL_FLOAT: return value_create_float(node->float_val);
        case AST_LITERAL_STRING: return value_create_string(node->string_val);
        case AST_LITERAL_BOOL: return value_create_bool(node->bool_val);
        case AST_LITERAL_NULL: return value_create_null();

        case AST_LITERAL_LIST: {
            ValueList items;
            items.count = node->list_val.elements.count;
            items.capacity = items.count;
            items.items = malloc(sizeof(Value) * items.count);
            for (size_t i = 0; i < items.count; i++) {
                items.items[i] = evaluate_node(interp, node->list_val.elements.nodes[i], env);
            }
            return value_create_list(items);
        }

        case AST_VARIABLE: {
            Value val;
            if (!env_get(env, node->var_name, &val)) {
                runtime_error(node->line, "Undefined variable name");
            }
            return val;
        }

        case AST_VAR_DECL: {
            Value init_val = evaluate_node(interp, node->var_decl.initializer, env);
            if (node->var_decl.type_expr) {
                if (!check_var_decl_type(node->var_decl.type_expr, init_val, &interp->type_aliases, node->line, node->var_decl.name)) {
                    type_error(node->line, cmltn_error_message);
                    value_free(init_val);
                    return value_create_null();
                }
            }
            env_define_full(env, node->var_decl.name, init_val, node->var_decl.is_mutable,
                            node->var_decl.type_annotation, node->var_decl.type_expr);
            node->var_decl.type_expr = NULL; // ownership transferred to environment
            value_free(init_val);
            return value_create_null();
        }

        case AST_ASSIGN: {
            Value val = evaluate_node(interp, node->assign.value, env);
            TypeExpr *tex = env_symbol_type_expr(env, node->assign.name);
            if (tex && !type_expr_matches(tex, val, &interp->type_aliases, node->line)) {
                type_error(node->line, cmltn_error_message);
                value_free(val);
                return value_create_null();
            }
            env_assign(env, node->assign.name, val, node->line);
            value_free(val);
            return value_create_null();
        }

        case AST_TYPE_ALIAS: {
            type_alias_table_define(&interp->type_aliases, node->type_alias.name, node->type_alias.type_expr);
            node->type_alias.type_expr = NULL; // ownership transferred to alias table
            return value_create_null();
        }

        case AST_RETURN: {
            Value val = node->return_stmt.value ? evaluate_node(interp, node->return_stmt.value, env) : value_create_null();
            Value ret_sig;
            ret_sig.type = VAL_RETURN_SIGNAL;
            ret_sig.inner_val = malloc(sizeof(Value));
            *ret_sig.inner_val = val;
            return ret_sig;
        }

        case AST_UNARY: {
            Value operand = evaluate_node(interp, node->unary.operand, env);
            Value res = value_create_null();
            if (node->unary.op == TOKEN_MINUS) {
                if (operand.type == VAL_INT) res = value_create_int(-operand.int_val);
                else if (operand.type == VAL_FLOAT) res = value_create_float(-operand.float_val);
                else runtime_error(node->line, "Invalid operand type for unary '-'");
            } else if (node->unary.op == TOKEN_PLUS) {
                res = operand;
            } else if (node->unary.op == TOKEN_NOT) {
                if (operand.type == VAL_BOOL) res = value_create_bool(!operand.bool_val);
                else runtime_error(node->line, "Invalid operand type for unary 'not'");
            }
            value_free(operand);
            return res;
        }

        case AST_BINARY: {
            Value left = evaluate_node(interp, node->binary.left, env);
            Value right = evaluate_node(interp, node->binary.right, env);
            Value res = value_create_null();

            if (node->binary.op == TOKEN_PLUS) {
                if (left.type == VAL_INT && right.type == VAL_INT) {
                    res = value_create_int(left.int_val + right.int_val);
                } else if (left.type == VAL_FLOAT || right.type == VAL_FLOAT) {
                    double l = left.type == VAL_INT ? (double)left.int_val : left.float_val;
                    double r = right.type == VAL_INT ? (double)right.int_val : right.float_val;
                    res = value_create_float(l + r);
                } else if (left.type == VAL_STRING || right.type == VAL_STRING) {
                    char *ls = value_to_string(left);
                    char *rs = value_to_string(right);
                    char *concat = malloc(strlen(ls) + strlen(rs) + 1);
                    strcpy(concat, ls);
                    strcat(concat, rs);
                    res = value_create_string(concat);
                    free(ls); free(rs); free(concat);
                } else {
                    runtime_error(node->line, "Unsupported types for binary '+'");
                }
            } else if (node->binary.op == TOKEN_MINUS) {
                if (left.type == VAL_INT && right.type == VAL_INT) res = value_create_int(left.int_val - right.int_val);
                else if (left.type == VAL_FLOAT || right.type == VAL_FLOAT) {
                    double l = left.type == VAL_INT ? (double)left.int_val : left.float_val;
                    double r = right.type == VAL_INT ? (double)right.int_val : right.float_val;
                    res = value_create_float(l - r);
                } else runtime_error(node->line, "Unsupported types for binary '-'");
            } else if (node->binary.op == TOKEN_STAR) {
                if (left.type == VAL_INT && right.type == VAL_INT) res = value_create_int(left.int_val * right.int_val);
                else if (left.type == VAL_FLOAT || right.type == VAL_FLOAT) {
                    double l = left.type == VAL_INT ? (double)left.int_val : left.float_val;
                    double r = right.type == VAL_INT ? (double)right.int_val : right.float_val;
                    res = value_create_float(l * r);
                } else runtime_error(node->line, "Unsupported types for binary '*'");
            } else if (node->binary.op == TOKEN_SLASH) {
                if (left.type == VAL_INT && right.type == VAL_INT) {
                    if (right.int_val == 0) runtime_error(node->line, "Division by zero");
                    res = value_create_int(left.int_val / right.int_val);
                } else if (left.type == VAL_FLOAT || right.type == VAL_FLOAT) {
                    double l = left.type == VAL_INT ? (double)left.int_val : left.float_val;
                    double r = right.type == VAL_INT ? (double)right.int_val : right.float_val;
                    if (r == 0.0) runtime_error(node->line, "Division by zero");
                    res = value_create_float(l / r);
                } else runtime_error(node->line, "Unsupported types for binary '/'");
            } else if (node->binary.op == TOKEN_PERCENT) {
                if (left.type == VAL_INT && right.type == VAL_INT) {
                    res = value_create_int(left.int_val % right.int_val);
                } else runtime_error(node->line, "Unsupported types for binary '%'");
            } else if (node->binary.op == TOKEN_EQ) {
                res = value_create_bool(value_is_equal(left, right));
            } else if (node->binary.op == TOKEN_NE) {
                res = value_create_bool(!value_is_equal(left, right));
            } else if (node->binary.op == TOKEN_LT || node->binary.op == TOKEN_LE ||
                       node->binary.op == TOKEN_GT || node->binary.op == TOKEN_GE) {
                bool ok = false;
                int cmp = value_compare(left, right, &ok);
                if (!ok) runtime_error(node->line, "Incompatible types for comparison");
                bool r;
                switch (node->binary.op) {
                    case TOKEN_LT: r = cmp < 0; break;
                    case TOKEN_LE: r = cmp <= 0; break;
                    case TOKEN_GT: r = cmp > 0; break;
                    default: r = cmp >= 0; break;
                }
                res = value_create_bool(r);
            } else if (node->binary.op == TOKEN_AND) {
                bool l = left.type == VAL_BOOL ? left.bool_val : (left.type != VAL_NULL);
                bool r = right.type == VAL_BOOL ? right.bool_val : (right.type != VAL_NULL);
                res = value_create_bool(l && r);
            } else if (node->binary.op == TOKEN_OR) {
                bool l = left.type == VAL_BOOL ? left.bool_val : (left.type != VAL_NULL);
                bool r = right.type == VAL_BOOL ? right.bool_val : (right.type != VAL_NULL);
                res = value_create_bool(l || r);
            }

            value_free(left); value_free(right);
            return res;
        }

        case AST_BUILTIN_PRINT: {
            Value arg = evaluate_node(interp, node->print_stmt.arg, env);
            char *str = value_to_string(arg);
            printf("%s\n", str);
            free(str);
            value_free(arg);
            return value_create_null();
        }

        case AST_BUILTIN_PRINTML: {
            Value arg = evaluate_node(interp, node->printml_stmt.arg, env);
            if (arg.type != VAL_STRING) {
                runtime_error(node->line, "!printml requires string argument");
            }
            char *processed = process_printml(arg.string_val);
            printf("%s\n", processed);
            free(processed);
            value_free(arg);
            return value_create_null();
        }

        case AST_BUILTIN_INPUT: {
            Value prompt_val = evaluate_node(interp, node->input_expr.prompt, env);
            char *prompt_str = value_to_string(prompt_val);
            printf("%s", prompt_str);
            fflush(stdout);
            free(prompt_str);
            value_free(prompt_val);

            char buf[1024];
            if (fgets(buf, sizeof(buf), stdin) == NULL) {
                buf[0] = '\0';
            }
            size_t len = strlen(buf);
            if (len > 0 && buf[len - 1] == '\n') {
                buf[len - 1] = '\0';
            }
            return value_create_string(buf);
        }

        case AST_BUILTIN_COMMAND: {
            Value cmd_val = evaluate_node(interp, node->command.command, env);
            if (cmd_val.type != VAL_STRING) {
                value_free(cmd_val);
                runtime_error(node->line, "!command requires a string command");
            }
            int timeout_ms = permissions_command_timeout();
            if (node->command.timeout_ms) {
                Value t = evaluate_node(interp, node->command.timeout_ms, env);
                if (t.type != VAL_INT) {
                    value_free(t);
                    value_free(cmd_val);
                    runtime_error(node->line, "!command timeout_ms must be an int");
                }
                timeout_ms = (int)t.int_val;
                value_free(t);
            }
            if (timeout_ms <= 0) timeout_ms = CMLTN_COMMAND_DEFAULT_TIMEOUT_MS;

            ValueList items;
            items.items = malloc(sizeof(Value) * 4);
            items.count = 0;
            items.capacity = 4;

            if (!permission_is_granted(CMLTN_PERM_SYSTEM_COMMAND)) {
                const char *msg =
                    "Permission denied: permission 'system.command' is required for !command";
                fprintf(stderr, "%s\n", msg);
                items.items[items.count++] = value_create_int(-1);
                items.items[items.count++] = value_create_string("");
                items.items[items.count++] = value_create_string(msg);
                items.items[items.count++] = value_create_bool(false);
                value_free(cmd_val);
                return value_create_list(items);
            }

            CmdResult r;
            cmd_result_init(&r);
            if (cmd_run_shell(cmd_val.string_val, timeout_ms, &r) != 0) {
                const char *err = r.err ? r.err : "failed to launch command";
                items.items[items.count++] = value_create_int(-1);
                items.items[items.count++] = value_create_string("");
                items.items[items.count++] = value_create_string(err);
                items.items[items.count++] = value_create_bool(false);
            } else {
                items.items[items.count++] = value_create_int(r.exit_status);
                items.items[items.count++] = value_create_string(r.out ? r.out : "");
                items.items[items.count++] = value_create_string(r.err ? r.err : "");
                items.items[items.count++] = value_create_bool(r.timed_out != 0);
            }
            cmd_result_free(&r);
            value_free(cmd_val);
            return value_create_list(items);
        }

        case AST_CALL: {
            Value fn_val;
            if (!env_get(env, node->call.name, &fn_val)) {
                runtime_error(node->line, "Undefined function");
            }
            if (fn_val.type == VAL_NATIVE_FUNC) {
                size_t argc = node->call.args.count;
                Value *args = argc ? malloc(sizeof(Value) * argc) : NULL;
                for (size_t i = 0; i < argc; i++) {
                    args[i] = evaluate_node(interp, node->call.args.nodes[i], env);
                }
                Value result = fn_val.native_fn(interp, args, argc, node->line);
                for (size_t i = 0; i < argc; i++) value_free(args[i]);
                free(args);
                value_free(fn_val);
                return result;
            }
            if (fn_val.type != VAL_FUNC) {
                runtime_error(node->line, "Attempted to call a non-function value");
            }

            ASTNode *decl = fn_val.func_val.decl;
            Environment *call_env = env_create(fn_val.func_val.closure);

            for (size_t i = 0; i < decl->func_decl.param_count; i++) {
                Value arg_val = i < node->call.args.count ? evaluate_node(interp, node->call.args.nodes[i], env) : value_create_null();
                env_define(call_env, decl->func_decl.params[i], arg_val, true, DATA_TYPE_ANY);
                value_free(arg_val);
            }

            Value res = value_create_null();
            for (size_t i = 0; i < decl->func_decl.body.count; i++) {
                res = evaluate_node(interp, decl->func_decl.body.nodes[i], call_env);
                if (res.type == VAL_RETURN_SIGNAL) {
                    Value ret = value_dup(*res.inner_val);
                    value_free(res);
                    env_free(call_env);
                    value_free(fn_val);
                    return ret;
                }
            }
            env_free(call_env);
            value_free(fn_val);
            return value_create_null();
        }

        case AST_IF: {
            Value cond_val = evaluate_node(interp, node->if_stmt.condition, env);
            bool is_true = (cond_val.type == VAL_BOOL && cond_val.bool_val) || (cond_val.type == VAL_INT && cond_val.int_val != 0);
            value_free(cond_val);

            if (is_true) {
                for (size_t i = 0; i < node->if_stmt.then_body.count; i++) {
                    Value res = evaluate_node(interp, node->if_stmt.then_body.nodes[i], env);
                    if (res.type == VAL_RETURN_SIGNAL) return res;
                }
                return value_create_null();
            }

            for (size_t i = 0; i < node->if_stmt.ifelse_count; i++) {
                Value ie_cond = evaluate_node(interp, node->if_stmt.ifelse_conditions[i], env);
                bool ie_true = (ie_cond.type == VAL_BOOL && ie_cond.bool_val) || (ie_cond.type == VAL_INT && ie_cond.int_val != 0);
                value_free(ie_cond);
                if (ie_true) {
                    for (size_t j = 0; j < node->if_stmt.ifelse_bodies[i].count; j++) {
                        Value res = evaluate_node(interp, node->if_stmt.ifelse_bodies[i].nodes[j], env);
                        if (res.type == VAL_RETURN_SIGNAL) return res;
                    }
                    return value_create_null();
                }
            }

            if (node->if_stmt.has_else) {
                for (size_t i = 0; i < node->if_stmt.else_body.count; i++) {
                    Value res = evaluate_node(interp, node->if_stmt.else_body.nodes[i], env);
                    if (res.type == VAL_RETURN_SIGNAL) return res;
                }
            }
            return value_create_null();
        }

        case AST_LOOP: {
            Value count_val = evaluate_node(interp, node->loop_stmt.count_expr, env);
            if (count_val.type != VAL_INT) runtime_error(node->line, "loop() requires an integer count");
            int64_t count = count_val.int_val;
            value_free(count_val);

            for (int64_t i = 0; i < count; i++) {
                for (size_t j = 0; j < node->loop_stmt.body.count; j++) {
                    Value res = evaluate_node(interp, node->loop_stmt.body.nodes[j], env);
                    if (res.type == VAL_RETURN_SIGNAL) return res;
                }
            }
            return value_create_null();
        }

        case AST_WHILE: {
            while (1) {
                Value cond_val = evaluate_node(interp, node->while_stmt.condition, env);
                bool is_true = (cond_val.type == VAL_BOOL && cond_val.bool_val) || (cond_val.type == VAL_INT && cond_val.int_val != 0);
                value_free(cond_val);
                if (!is_true) break;

                for (size_t j = 0; j < node->while_stmt.body.count; j++) {
                    Value res = evaluate_node(interp, node->while_stmt.body.nodes[j], env);
                    if (res.type == VAL_RETURN_SIGNAL) return res;
                }
            }
            return value_create_null();
        }

        case AST_TRY_CATCH: {
            jmp_buf buf;
            jmp_buf *prev = cmltn_error_jmp;
            cmltn_error_jmp = &buf;
            if (setjmp(buf) == 0) {
                Value res = value_create_null();
                for (size_t i = 0; i < node->try_catch.try_body.count; i++) {
                    res = evaluate_node(interp, node->try_catch.try_body.nodes[i], env);
                    if (res.type == VAL_RETURN_SIGNAL) {
                        cmltn_error_jmp = prev;
                        return res;
                    }
                    value_free(res);
                }
                cmltn_error_jmp = prev;
                return value_create_null();
            } else {
                cmltn_error_jmp = prev;
                Environment *catch_env = env_create(env);
                Value err = value_create_string(cmltn_error_message);
                env_define(catch_env, node->try_catch.catch_var, err, false, DATA_TYPE_ANY);
                value_free(err);
                Value res = value_create_null();
                for (size_t i = 0; i < node->try_catch.catch_body.count; i++) {
                    res = evaluate_node(interp, node->try_catch.catch_body.nodes[i], catch_env);
                    if (res.type == VAL_RETURN_SIGNAL) {
                        env_free(catch_env);
                        return res;
                    }
                    value_free(res);
                }
                env_free(catch_env);
                return value_create_null();
            }
        }

        case AST_INDEX: {
            Value obj = evaluate_node(interp, node->index_expr.object, env);
            Value idx = evaluate_node(interp, node->index_expr.index, env);
            Value res = value_create_null();
            if (obj.type == VAL_LIST) {
                if (idx.type != VAL_INT) runtime_error(node->line, "List index must be an integer");
                int64_t i = idx.int_val;
                if (i < 0 || i >= (int64_t)obj.list_val.count) runtime_error(node->line, "List index out of range");
                res = value_dup(obj.list_val.items[i]);
            } else if (obj.type == VAL_STRING) {
                if (idx.type != VAL_INT) runtime_error(node->line, "String index must be an integer");
                int64_t i = idx.int_val;
                int64_t len = (int64_t)strlen(obj.string_val);
                if (i < 0 || i >= len) runtime_error(node->line, "String index out of range");
                char ch[2] = { obj.string_val[i], '\0' };
                res = value_create_string(ch);
            } else {
                runtime_error(node->line, "Cannot index a non-list/non-string value");
            }
            value_free(obj);
            value_free(idx);
            return res;
        }

        case AST_EXPR_STMT: {
            Value v = evaluate_node(interp, node->expr_stmt.expr, env);
            value_free(v);
            return value_create_null();
        }

        default:
            return value_create_null();
    }
}

Value evaluate_program(Interpreter *interp, ASTNode *program_node) {
    if (program_node->type != AST_PROGRAM) return value_create_null();

    // First pass: register function declarations and top-level variables
    ASTNode *main_func = NULL;

    for (size_t i = 0; i < program_node->program.stmts.count; i++) {
        ASTNode *stmt = program_node->program.stmts.nodes[i];
        if (stmt->type == AST_FUNC_DECL) {
            Value fn_val;
            fn_val.type = VAL_FUNC;
            fn_val.func_val.decl = stmt;
            fn_val.func_val.closure = interp->global_env;
            env_define(interp->global_env, stmt->func_decl.name, fn_val, false, DATA_TYPE_ANY);
            for (size_t k = 0; k < stmt->func_decl.extra_name_count; k++) {
                env_define(interp->global_env, stmt->func_decl.extra_names[k],
                           fn_val, false, DATA_TYPE_ANY);
            }
            if (strcmp(stmt->func_decl.name, "main") == 0) {
                main_func = stmt;
            }
        } else if (stmt->type == AST_TYPE_ALIAS) {
            type_alias_table_define(&interp->type_aliases, stmt->type_alias.name, stmt->type_alias.type_expr);
            stmt->type_alias.type_expr = NULL; // ownership transferred to alias table
        }
    }

    if (!main_func) {
        runtime_error(1, "No main() entry point found");
    }

    // Execute main function
    Environment *main_env = env_create(interp->global_env);
    Value res = value_create_null();
    for (size_t i = 0; i < main_func->func_decl.body.count; i++) {
        res = evaluate_node(interp, main_func->func_decl.body.nodes[i], main_env);
        if (res.type == VAL_RETURN_SIGNAL) {
            Value ret = value_dup(*res.inner_val);
            value_free(res);
            env_free(main_env);
            return ret;
        }
    }
    env_free(main_env);
    return value_create_null();
}
