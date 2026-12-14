#include "../include/ast.h"

void ast_node_list_init(ASTNodeList *list) {
    list->nodes = NULL;
    list->count = 0;
    list->capacity = 0;
}

void ast_node_list_append(ASTNodeList *list, ASTNode *node) {
    if (list->count + 1 > list->capacity) {
        list->capacity = list->capacity < 8 ? 8 : list->capacity * 2;
        list->nodes = realloc(list->nodes, sizeof(ASTNode*) * list->capacity);
    }
    list->nodes[list->count++] = node;
}

ASTNode *ast_alloc_node(ASTNodeType type, int line, int col) {
    ASTNode *node = calloc(1, sizeof(ASTNode));
    if (!node) fatal_error("Out of memory allocating AST node");
    node->type = type;
    node->line = line;
    node->col = col;
    return node;
}

ASTNode *ast_create_program(void) {
    ASTNode *node = ast_alloc_node(AST_PROGRAM, 1, 1);
    ast_node_list_init(&node->program.stmts);
    return node;
}

ASTNode *ast_create_func_decl(const char *name, char **params, size_t param_count, ASTNodeList body, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_FUNC_DECL, line, col);
    node->func_decl.name = strdup_safe(name);
    node->func_decl.params = params;
    node->func_decl.param_count = param_count;
    node->func_decl.body = body;
    node->func_decl.extra_names = NULL;
    node->func_decl.extra_name_count = 0;
    return node;
}

ASTNode *ast_create_var_decl(bool is_mutable, const char *name, DataType type_ann, ASTNode *initializer, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_VAR_DECL, line, col);
    node->var_decl.is_mutable = is_mutable;
    node->var_decl.name = strdup_safe(name);
    node->var_decl.type_annotation = type_ann;
    node->var_decl.initializer = initializer;
    return node;
}

ASTNode *ast_create_assign(const char *name, ASTNode *value, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_ASSIGN, line, col);
    node->assign.name = strdup_safe(name);
    node->assign.value = value;
    return node;
}

ASTNode *ast_create_return(ASTNode *value, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_RETURN, line, col);
    node->return_stmt.value = value;
    return node;
}

ASTNode *ast_create_binary(TokenType op, ASTNode *left, ASTNode *right, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_BINARY, line, col);
    node->binary.op = op;
    node->binary.left = left;
    node->binary.right = right;
    return node;
}

ASTNode *ast_create_unary(TokenType op, ASTNode *operand, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_UNARY, line, col);
    node->unary.op = op;
    node->unary.operand = operand;
    return node;
}

ASTNode *ast_create_call(const char *name, ASTNodeList args, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_CALL, line, col);
    node->call.name = strdup_safe(name);
    node->call.args = args;
    return node;
}

ASTNode *ast_create_print(ASTNode *arg, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_BUILTIN_PRINT, line, col);
    node->print_stmt.arg = arg;
    return node;
}

ASTNode *ast_create_printml(ASTNode *arg, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_BUILTIN_PRINTML, line, col);
    node->printml_stmt.arg = arg;
    return node;
}

ASTNode *ast_create_input(ASTNode *prompt, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_BUILTIN_INPUT, line, col);
    node->input_expr.prompt = prompt;
    return node;
}

ASTNode *ast_create_literal_int(int64_t val, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_LITERAL_INT, line, col);
    node->int_val = val;
    return node;
}

ASTNode *ast_create_literal_float(double val, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_LITERAL_FLOAT, line, col);
    node->float_val = val;
    return node;
}

ASTNode *ast_create_literal_string(const char *val, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_LITERAL_STRING, line, col);
    node->string_val = strdup_safe(val);
    return node;
}

ASTNode *ast_create_literal_bool(bool val, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_LITERAL_BOOL, line, col);
    node->bool_val = val;
    return node;
}

ASTNode *ast_create_literal_null(int line, int col) {
    return ast_alloc_node(AST_LITERAL_NULL, line, col);
}

ASTNode *ast_create_literal_list(ASTNodeList elements, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_LITERAL_LIST, line, col);
    node->list_val.elements = elements;
    return node;
}

ASTNode *ast_create_variable(const char *name, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_VARIABLE, line, col);
    node->var_name = strdup_safe(name);
    return node;
}

ASTNode *ast_create_uses(char **paths, size_t count, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_USES, line, col);
    node->uses.paths = paths;
    node->uses.count = count;
    return node;
}

ASTNode *ast_create_command(ASTNode *command, ASTNode *timeout_ms, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_BUILTIN_COMMAND, line, col);
    node->command.command = command;
    node->command.timeout_ms = timeout_ms;
    return node;
}

void ast_func_decl_add_name(ASTNode *node, const char *name) {
    if (!node || node->type != AST_FUNC_DECL || !name || name[0] == '\0') return;
    for (size_t i = 0; i < node->func_decl.extra_name_count; i++) {
        if (strcmp(node->func_decl.extra_names[i], name) == 0) return;
    }
    node->func_decl.extra_names =
        realloc(node->func_decl.extra_names,
                sizeof(char *) * (node->func_decl.extra_name_count + 1));
    node->func_decl.extra_names[node->func_decl.extra_name_count++] = strdup_safe(name);
}

ASTNode *ast_create_modded(char **modules, size_t count, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_MODDED, line, col);
    node->modded.modules = modules;
    node->modded.module_count = count;
    return node;
}

ASTNode *ast_create_type_alias(const char *name, TypeExpr *type_expr, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_TYPE_ALIAS, line, col);
    node->type_alias.name = strdup_safe(name);
    node->type_alias.type_expr = type_expr;
    return node;
}

ASTNode *ast_create_index(ASTNode *object, ASTNode *index, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_INDEX, line, col);
    node->index_expr.object = object;
    node->index_expr.index = index;
    return node;
}

ASTNode *ast_create_var_decl_typed(bool is_mutable, const char *name, DataType type_ann,
                                   TypeExpr *type_expr, ASTNode *initializer, int line, int col) {
    ASTNode *node = ast_alloc_node(AST_VAR_DECL, line, col);
    node->var_decl.is_mutable = is_mutable;
    node->var_decl.name = strdup_safe(name);
    node->var_decl.type_annotation = type_ann;
    node->var_decl.type_expr = type_expr;
    node->var_decl.initializer = initializer;
    return node;
}

TypeExpr *type_expr_create(TypeKind kind, const char *name, TypeExpr **args, size_t arg_count, int line, int col) {
    TypeExpr *tex = calloc(1, sizeof(TypeExpr));
    if (!tex) fatal_error("Out of memory allocating type expression");
    tex->kind = kind;
    tex->name = name ? strdup_safe(name) : NULL;
    tex->args = args;
    tex->arg_count = arg_count;
    tex->line = line;
    tex->col = col;
    return tex;
}

void type_expr_free(TypeExpr *tex) {
    if (!tex) return;
    free(tex->name);
    for (size_t i = 0; i < tex->arg_count; i++) {
        type_expr_free(tex->args[i]);
    }
    free(tex->args);
    free(tex);
}

void ast_free(ASTNode *node) {
    if (!node) return;
    switch (node->type) {
        case AST_PROGRAM:
            for (size_t i = 0; i < node->program.stmts.count; i++) {
                ast_free(node->program.stmts.nodes[i]);
            }
            free(node->program.stmts.nodes);
            break;
        case AST_FUNC_DECL:
            free(node->func_decl.name);
            for (size_t i = 0; i < node->func_decl.param_count; i++) {
                free(node->func_decl.params[i]);
            }
            free(node->func_decl.params);
            for (size_t i = 0; i < node->func_decl.body.count; i++) {
                ast_free(node->func_decl.body.nodes[i]);
            }
            free(node->func_decl.body.nodes);
            for (size_t i = 0; i < node->func_decl.extra_name_count; i++) {
                free(node->func_decl.extra_names[i]);
            }
            free(node->func_decl.extra_names);
            break;
        case AST_VAR_DECL:
            free(node->var_decl.name);
            type_expr_free(node->var_decl.type_expr);
            ast_free(node->var_decl.initializer);
            break;
        case AST_ASSIGN:
            free(node->assign.name);
            ast_free(node->assign.value);
            break;
        case AST_RETURN:
            ast_free(node->return_stmt.value);
            break;
        case AST_IF:
            ast_free(node->if_stmt.condition);
            for (size_t i = 0; i < node->if_stmt.then_body.count; i++) {
                ast_free(node->if_stmt.then_body.nodes[i]);
            }
            free(node->if_stmt.then_body.nodes);
            for (size_t i = 0; i < node->if_stmt.ifelse_count; i++) {
                ast_free(node->if_stmt.ifelse_conditions[i]);
                for (size_t j = 0; j < node->if_stmt.ifelse_bodies[i].count; j++) {
                    ast_free(node->if_stmt.ifelse_bodies[i].nodes[j]);
                }
                free(node->if_stmt.ifelse_bodies[i].nodes);
            }
            free(node->if_stmt.ifelse_conditions);
            free(node->if_stmt.ifelse_bodies);
            for (size_t i = 0; i < node->if_stmt.else_body.count; i++) {
                ast_free(node->if_stmt.else_body.nodes[i]);
            }
            free(node->if_stmt.else_body.nodes);
            break;
        case AST_WHILE:
            ast_free(node->while_stmt.condition);
            for (size_t i = 0; i < node->while_stmt.body.count; i++) {
                ast_free(node->while_stmt.body.nodes[i]);
            }
            free(node->while_stmt.body.nodes);
            break;
        case AST_LOOP:
            ast_free(node->loop_stmt.count_expr);
            for (size_t i = 0; i < node->loop_stmt.body.count; i++) {
                ast_free(node->loop_stmt.body.nodes[i]);
            }
            free(node->loop_stmt.body.nodes);
            break;
        case AST_TRY_CATCH:
            for (size_t i = 0; i < node->try_catch.try_body.count; i++) {
                ast_free(node->try_catch.try_body.nodes[i]);
            }
            free(node->try_catch.try_body.nodes);
            free(node->try_catch.catch_var);
            for (size_t i = 0; i < node->try_catch.catch_body.count; i++) {
                ast_free(node->try_catch.catch_body.nodes[i]);
            }
            free(node->try_catch.catch_body.nodes);
            break;
        case AST_EXPR_STMT:
            ast_free(node->expr_stmt.expr);
            break;
        case AST_BINARY:
            ast_free(node->binary.left);
            ast_free(node->binary.right);
            break;
        case AST_UNARY:
            ast_free(node->unary.operand);
            break;
        case AST_CALL:
            free(node->call.name);
            for (size_t i = 0; i < node->call.args.count; i++) {
                ast_free(node->call.args.nodes[i]);
            }
            free(node->call.args.nodes);
            break;
        case AST_BUILTIN_PRINT:
            ast_free(node->print_stmt.arg);
            break;
        case AST_BUILTIN_PRINTML:
            ast_free(node->printml_stmt.arg);
            break;
        case AST_BUILTIN_INPUT:
            ast_free(node->input_expr.prompt);
            break;
        case AST_LITERAL_STRING:
            free(node->string_val);
            break;
        case AST_LITERAL_LIST:
            for (size_t i = 0; i < node->list_val.elements.count; i++) {
                ast_free(node->list_val.elements.nodes[i]);
            }
            free(node->list_val.elements.nodes);
            break;
        case AST_VARIABLE:
            free(node->var_name);
            break;
        case AST_USES:
            for (size_t i = 0; i < node->uses.count; i++) {
                free(node->uses.paths[i]);
            }
            free(node->uses.paths);
            free(node->uses.aliases);
            break;
        case AST_BUILTIN_COMMAND:
            ast_free(node->command.command);
            ast_free(node->command.timeout_ms);
            break;
        case AST_MODDED:
            for (size_t i = 0; i < node->modded.module_count; i++) {
                free(node->modded.modules[i]);
            }
            free(node->modded.modules);
            break;
        case AST_TYPE_ALIAS:
            free(node->type_alias.name);
            type_expr_free(node->type_alias.type_expr);
            break;
        case AST_INDEX:
            ast_free(node->index_expr.object);
            ast_free(node->index_expr.index);
            break;
        default:
            break;
    }
    free(node);
}
