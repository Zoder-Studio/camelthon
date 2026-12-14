#include "../include/repl.h"
#include "../include/parser.h"
#include "../include/interpreter.h"

#define REPL_MAX_INPUT (64 * 1024)

static void execute_repl_program(Interpreter *interp, ASTNode *program) {
    for (size_t i = 0; i < program->program.stmts.count; i++) {
        ASTNode *stmt = program->program.stmts.nodes[i];
        if (stmt->type == AST_FUNC_DECL) {
            Value fn_val;
            fn_val.type = VAL_FUNC;
            fn_val.func_val.decl = stmt;
            fn_val.func_val.closure = interp->global_env;
            env_define(interp->global_env, stmt->func_decl.name, fn_val, false, DATA_TYPE_ANY);
        } else if (stmt->type == AST_EXPR_STMT) {
            // Only auto-print bare expressions (not builtin print/printml which already output)
            ASTNode *inner = stmt->expr_stmt.expr;
            if (inner->type == AST_BUILTIN_PRINT || inner->type == AST_BUILTIN_PRINTML) {
                Value v = evaluate_node(interp, inner, interp->global_env);
                value_free(v);
            } else {
                Value v = evaluate_node(interp, inner, interp->global_env);
                if (v.type != VAL_NULL) {
                    char *s = value_to_string(v);
                    printf("%s\n", s);
                    free(s);
                }
                value_free(v);
            }
        } else if (stmt->type == AST_CALL) {
            Value v = evaluate_node(interp, stmt, interp->global_env);
            if (v.type != VAL_NULL) {
                char *s = value_to_string(v);
                printf("%s\n", s);
                free(s);
            }
            value_free(v);
        } else {
            Value v = evaluate_node(interp, stmt, interp->global_env);
            value_free(v);
        }
    }
}

void repl_start(void) {
    Interpreter interp;
    interpreter_init(&interp);

    printf("Camelthon REPL v0.1.0 (type 'exit' or Ctrl-D to quit)\n");

    char *buffer = malloc(REPL_MAX_INPUT);
    char line[4096];

    for (;;) {
        printf("cmltn> ");
        fflush(stdout);

        buffer[0] = '\0';
        size_t total = 0;
        bool got_input = false;

        while (fgets(line, sizeof(line), stdin)) {
            got_input = true;
            size_t llen = strlen(line);
            if (total + llen + 1 >= REPL_MAX_INPUT) break;
            strcpy(buffer + total, line);
            total += llen;

            if (strcmp(line, "exit\n") == 0 || strcmp(line, "exit") == 0) {
                printf("Bye.\n");
                free(buffer);
                interpreter_cleanup(&interp);
                return;
            }

            if (parser_is_complete(buffer)) break;

            printf("     > ");
            fflush(stdout);
        }

        if (!got_input) {
            printf("\n");
            break;
        }

        // Skip empty / whitespace-only input
        bool all_space = true;
        for (size_t i = 0; buffer[i]; i++) {
            if (!isspace((unsigned char)buffer[i])) { all_space = false; break; }
        }
        if (all_space) continue;

        Parser parser;
        parser_init(&parser, buffer);
        ASTNode *program = parser_parse_repl(&parser);
        execute_repl_program(&interp, program);

        // Function declarations must persist across chunks (their AST is
        // referenced by stored function values), so retain them; free the rest.
        for (size_t i = 0; i < program->program.stmts.count; i++) {
            ASTNode *s = program->program.stmts.nodes[i];
            if (s->type != AST_FUNC_DECL) {
                ast_free(s);
            }
        }
        free(program->program.stmts.nodes);
        free(program);
    }

    free(buffer);
    interpreter_cleanup(&interp);
}
