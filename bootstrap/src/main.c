#include "../include/common.h"
#include "../include/lexer.h"
#include "../include/parser.h"
#include "../include/ast.h"
#include "../include/interpreter.h"
#include "../include/codegen.h"
#include "../include/config_parser.h"
#include "../include/modules.h"
#include "../include/project.h"
#include "../include/permissions.h"
#include "../include/repl.h"
#include "../include/fmt.h"
#include "../include/target.h"
#include "../include/ir.h"
#include "../include/ir_opt.h"
#include "../include/debug.h"
#include "../include/profile.h"
#include "../include/build.h"

#include <sys/stat.h>
#include <libgen.h>
#include <dirent.h>
#include <unistd.h>
#include <stdarg.h>
#include <getopt.h>
#include <getopt.h>

#ifndef CMLTN_VERSION
#define CMLTN_VERSION "0.1.0"
#endif

/* ---------------------------------------------------------------------------
 * Compiler driver context
 * --------------------------------------------------------------------------- */

typedef struct {
    bool verbose;
    bool save_temps;
    const char *target;     /* target triple, or NULL for host */
    int opt_level;          /* optimization level (0 = none, 1 = basic) */
} CmltnDriver;

static CmltnDriver g_driver = { false, false, NULL, 0 };

static void driver_verbose(const char *fmt, ...) {
    if (!g_driver.verbose) return;
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "[camelthon] ");
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
}

/* Parse command-line options before the command.
 * Returns the index of the first non-option argument, or -1 on error. */
static int driver_parse_options(int argc, char **argv) {
    int opt;
    while ((opt = getopt(argc, argv, "vst:O:")) != -1) {
        switch (opt) {
            case 'v': g_driver.verbose = true; break;
            case 's': g_driver.save_temps = true; break;
            case 't': g_driver.target = optarg; break;
            case 'O': g_driver.opt_level = atoi(optarg); break;
            case '?': return -1;
            default: return -1;
        }
    }
    return optind;
}

// ---------------------------------------------------------------------------
// uses() project-root dependency loading
// ---------------------------------------------------------------------------
typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} StrList;

static void sl_init(StrList *l) { l->items=NULL; l->count=0; l->capacity=0; }
static void sl_free(StrList *l) { for (size_t i=0;i<l->count;i++) free(l->items[i]); free(l->items); l->items=NULL; l->count=0; l->capacity=0; }
static int sl_index(StrList *l, const char *s) {
    for (size_t i=0;i<l->count;i++) if (strcmp(l->items[i], s)==0) return (int)i;
    return -1;
}
static void sl_push(StrList *l, const char *s) {
    if (l->count+1 > l->capacity) {
        l->capacity = l->capacity<4?4:l->capacity*2;
        l->items = realloc(l->items, sizeof(char*)*l->capacity);
    }
    l->items[l->count++] = strdup_safe(s);
}

typedef struct {
    char *name;
    ASTNode *node;
    char *file;
} NameReg;

typedef struct {
    char *path;
    char **fn_names;
    ASTNode **fn_nodes;
    size_t fn_count;
} ModuleInfo;

typedef struct {
    char *root;
    StrList stack;    // modules currently being loaded (canonical paths)
    StrList loaded;   // modules already merged (canonical paths)
    ModuleInfo *modules;
    size_t module_count, module_cap;
    NameReg *names;
    size_t name_count, name_cap;
} LoadCtx;

static void ctx_init(LoadCtx *ctx, char *root) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->root = root;
    sl_init(&ctx->stack);
    sl_init(&ctx->loaded);
}

static void ctx_free(LoadCtx *ctx) {
    sl_free(&ctx->stack);
    sl_free(&ctx->loaded);
    for (size_t i = 0; i < ctx->module_count; i++) {
        free(ctx->modules[i].path);
        for (size_t j = 0; j < ctx->modules[i].fn_count; j++) free(ctx->modules[i].fn_names[j]);
        free(ctx->modules[i].fn_names);
        free(ctx->modules[i].fn_nodes);
    }
    free(ctx->modules);
    for (size_t i = 0; i < ctx->name_count; i++) {
        free(ctx->names[i].name);
        free(ctx->names[i].file);
    }
    free(ctx->names);
}

static bool stmt_ends_with(const char *s, const char *suffix) {
    size_t l = strlen(s), m = strlen(suffix);
    return l >= m && strcmp(s + l - m, suffix) == 0;
}

static char *join_path(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    char *out = malloc(la + lb + 2);
    if (!out) fatal_error("Out of memory");
    memcpy(out, a, la);
    size_t pos = la;
    if (pos > 0 && out[pos - 1] != '/') out[pos++] = '/';
    memcpy(out + pos, b, lb + 1);
    return out;
}

static char *canonical_or_copy(const char *path) {
    char buf[4096];
    if (realpath(path, buf)) return strdup_safe(buf);
    return strdup_safe(path);
}

// "/lib/calculator.cmltn" -> "lib.calculator"
static char *module_key_from_import(const char *import_path) {
    const char *p = import_path;
    while (*p == '/') p++;
    char *tmp = strdup_safe(p);
    if (stmt_ends_with(tmp, ".cmltn")) tmp[strlen(tmp) - 6] = '\0';
    for (char *q = tmp; *q; q++) if (*q == '/') *q = '.';
    return tmp;
}

static char *basename_key_from_import(const char *import_path) {
    const char *base = strrchr(import_path, '/');
    base = base ? base + 1 : import_path;
    char *tmp = strdup_safe(base);
    if (stmt_ends_with(tmp, ".cmltn")) tmp[strlen(tmp) - 6] = '\0';
    return tmp;
}

static bool name_register(LoadCtx *ctx, const char *name, ASTNode *node,
                          const char *file, int line, int col) {
    for (size_t i = 0; i < ctx->name_count; i++) {
        if (strcmp(ctx->names[i].name, name) != 0) continue;
        if (ctx->names[i].node == node) return true;
        fprintf(stderr, "%s:%d:%d: error: duplicate declaration '%s' (already declared in %s)\n",
                file, line, col, name, ctx->names[i].file);
        return false;
    }
    if (ctx->name_count + 1 > ctx->name_cap) {
        ctx->name_cap = ctx->name_cap < 8 ? 8 : ctx->name_cap * 2;
        ctx->names = realloc(ctx->names, sizeof(NameReg) * ctx->name_cap);
    }
    ctx->names[ctx->name_count].name = strdup_safe(name);
    ctx->names[ctx->name_count].node = node;
    ctx->names[ctx->name_count].file = strdup_safe(file);
    ctx->name_count++;
    return true;
}

static bool register_decls(LoadCtx *ctx, ASTNode *prog, size_t count,
                           const char *file, bool skip_main) {
    for (size_t i = 0; i < count; i++) {
        ASTNode *s = prog->program.stmts.nodes[i];
        if (s->type == AST_FUNC_DECL) {
            if (skip_main && strcmp(s->func_decl.name, "main") == 0) continue;
            if (!name_register(ctx, s->func_decl.name, s, file, s->line, s->col)) return false;
        } else if (s->type == AST_TYPE_ALIAS) {
            if (!name_register(ctx, s->type_alias.name, s, file, s->line, s->col)) return false;
        }
    }
    return true;
}

static bool apply_names(LoadCtx *ctx, ASTNode *prog, size_t count,
                        const char *import_path, const char *file, bool skip_main) {
    if (!import_path) return true;
    char *modkey = module_key_from_import(import_path);
    char *basekey = basename_key_from_import(import_path);
    for (size_t i = 0; i < count; i++) {
        ASTNode *s = prog->program.stmts.nodes[i];
        if (s->type != AST_FUNC_DECL) continue;
        if (skip_main && strcmp(s->func_decl.name, "main") == 0) continue;
        const char *name = s->func_decl.name;
        const char *prefixes[2];
        size_t nprefix = 0;
        prefixes[nprefix++] = modkey;
        if (strcmp(basekey, modkey) != 0) prefixes[nprefix++] = basekey;
        for (size_t k = 0; k < nprefix; k++) {
            char *full = malloc(strlen(prefixes[k]) + strlen(name) + 2);
            sprintf(full, "%s.%s", prefixes[k], name);
            ast_func_decl_add_name(s, full);
            bool ok = name_register(ctx, full, s, file, s->line, s->col);
            free(full);
            if (!ok) { free(modkey); free(basekey); return false; }
        }
    }
    free(modkey);
    free(basekey);
    return true;
}

static void collect_module(LoadCtx *ctx, const char *path, ASTNode *prog,
                           size_t count, bool skip_main) {
    ModuleInfo mi;
    mi.path = strdup_safe(path);
    mi.fn_names = NULL;
    mi.fn_nodes = NULL;
    mi.fn_count = 0;
    for (size_t i = 0; i < count; i++) {
        ASTNode *s = prog->program.stmts.nodes[i];
        if (s->type != AST_FUNC_DECL) continue;
        if (skip_main && strcmp(s->func_decl.name, "main") == 0) continue;
        mi.fn_names = realloc(mi.fn_names, sizeof(char *) * (mi.fn_count + 1));
        mi.fn_nodes = realloc(mi.fn_nodes, sizeof(ASTNode *) * (mi.fn_count + 1));
        mi.fn_names[mi.fn_count] = strdup_safe(s->func_decl.name);
        mi.fn_nodes[mi.fn_count] = s;
        mi.fn_count++;
    }
    if (ctx->module_count + 1 > ctx->module_cap) {
        ctx->module_cap = ctx->module_cap < 4 ? 4 : ctx->module_cap * 2;
        ctx->modules = realloc(ctx->modules, sizeof(ModuleInfo) * ctx->module_cap);
    }
    ctx->modules[ctx->module_count++] = mi;
}

static int find_module(LoadCtx *ctx, const char *path) {
    for (size_t i = 0; i < ctx->module_count; i++) {
        if (strcmp(ctx->modules[i].path, path) == 0) return (int)i;
    }
    return -1;
}

static bool load_import(LoadCtx *ctx, ASTNode *dest, const char *file,
                        const char *import_path,
                        bool skip_main, const char *origin_file,
                        int line, int col);

static bool merge_file(LoadCtx *ctx, ASTNode *dest, const char *canonical,
                       const char *import_path,
                       bool skip_main, const char *origin_file,
                       int line, int col) {
    int loaded_idx = find_module(ctx, canonical);
    if (loaded_idx >= 0) {
        return true;
    }
    int on_stack = sl_index(&ctx->stack, canonical);
    if (on_stack >= 0) {
        fprintf(stderr, "%s:%d:%d: error: circular dependency detected: ", origin_file, line, col);
        for (size_t i = (size_t)on_stack; i < ctx->stack.count; i++) {
            fprintf(stderr, "%s -> ", ctx->stack.items[i]);
        }
        fprintf(stderr, "%s\n", canonical);
        return false;
    }

    struct stat st;
    if (stat(canonical, &st) != 0 || !S_ISREG(st.st_mode)) {
        fprintf(stderr, "%s:%d:%d: error: import not found: '%s'\n",
                origin_file, line, col, import_path ? import_path : canonical);
        return false;
    }
    char *src = read_file_to_string(canonical);
    if (!src) {
        fprintf(stderr, "%s:%d:%d: error: cannot read imported file '%s'\n",
                origin_file, line, col, canonical);
        return false;
    }

    Parser parser;
    parser_init(&parser, src);
    parser.require_main = false;
    ASTNode *prog = parser_parse(&parser);
    size_t original = prog->program.stmts.count;

    sl_push(&ctx->stack, canonical);
    bool ok = register_decls(ctx, prog, original, canonical, skip_main);
    if (ok) ok = load_import(ctx, prog, canonical, NULL, skip_main,
                             origin_file, line, col);
    if (ok) ok = apply_names(ctx, prog, original, import_path, canonical, skip_main);

    if (ok) {
        collect_module(ctx, canonical, prog, original, skip_main);
        for (size_t i = 0; i < prog->program.stmts.count; i++) {
            ASTNode *node = prog->program.stmts.nodes[i];
            if (skip_main && node->type == AST_FUNC_DECL &&
                strcmp(node->func_decl.name, "main") == 0) {
                ast_free(node);
                continue;
            }
            ast_node_list_append(&dest->program.stmts, node);
        }
        free(prog->program.stmts.nodes);
        free(prog);
        sl_push(&ctx->loaded, canonical);
    } else {
        ast_free(prog);
    }

    free(src);
    free(ctx->stack.items[--ctx->stack.count]);
    return ok;
}

// Forward declaration for process_uses used by merge_file.
static bool process_statement_uses(LoadCtx *ctx, ASTNode *program,
                                   const char *current_file);

static bool load_import(LoadCtx *ctx, ASTNode *dest, const char *file,
                        const char *import_path,
                        bool skip_main, const char *origin_file,
                        int line, int col) {
    // Nested imports: parse the module's uses() statements with project-root
    // semantics. The module's own file is only used for diagnostics.
    if (import_path) {
        char err[1024];
        char *canon = project_resolve_file(ctx->root, import_path, err, sizeof(err));
        if (!canon) {
            fprintf(stderr, "%s:%d:%d: error: %s\n", origin_file, line, col, err);
            return false;
        }
        bool ok = merge_file(ctx, dest, canon, import_path, skip_main,
                             origin_file, line, col);
        free(canon);
        return ok;
    }
    return process_statement_uses(ctx, dest, file);
}

static void sort_names(char **names, size_t count) {
    for (size_t i = 0; i < count; i++) {
        for (size_t j = i + 1; j < count; j++) {
            if (strcmp(names[i], names[j]) > 0) {
                char *t = names[i];
                names[i] = names[j];
                names[j] = t;
            }
        }
    }
}

static bool is_wildcard_path(const char *path) {
    size_t l = strlen(path);
    if (l < 2) return false;
    if (path[l - 1] != '*') return false;
    return path[l - 2] == '/' || path[l - 2] == '.';
}

static char *wildcard_dir_import(const char *path) {
    size_t l = strlen(path);
    char *dir = malloc(l + 1);
    memcpy(dir, path, l + 1);
    if (l >= 2 && dir[l - 2] == '/' && dir[l - 1] == '*') {
        dir[l - 2] = '\0';
    } else if (l >= 3 && dir[l - 2] == '.' && dir[l - 1] == '*') {
        dir[l - 3] = '\0';
    }
    if (dir[0] == '\0') { free(dir); dir = strdup_safe("/"); }
    return dir;
}

static bool expand_wildcard(LoadCtx *ctx, ASTNode *dest, const char *import_path,
                            bool skip_main,
                            const char *origin_file, int line, int col) {
    char *dir_import = wildcard_dir_import(import_path);
    char err[1024];
    char *dir = project_resolve_dir(ctx->root, dir_import, err, sizeof(err));
    if (!dir) {
        fprintf(stderr, "%s:%d:%d: error: %s\n", origin_file, line, col, err);
        free(dir_import);
        return false;
    }
    DIR *d = opendir(dir);
    if (!d) {
        fprintf(stderr, "%s:%d:%d: error: cannot open import directory '%s'\n",
                origin_file, line, col, dir_import);
        free(dir_import);
        free(dir);
        return false;
    }
    char **names = NULL;
    size_t count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!stmt_ends_with(ent->d_name, ".cmltn")) continue;
        char full[8192];
        snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        names = realloc(names, sizeof(char *) * (count + 1));
        names[count++] = strdup_safe(ent->d_name);
    }
    closedir(d);
    sort_names(names, count);

    bool ok = true;
    for (size_t i = 0; i < count && ok; i++) {
        char *child_import;
        if (strcmp(dir_import, "/") == 0) {
            child_import = malloc(strlen(names[i]) + 2);
            sprintf(child_import, "/%s", names[i]);
        } else {
            child_import = join_path(dir_import, names[i]);
        }
        char *canon = project_resolve_file(ctx->root, child_import, err, sizeof(err));
        if (!canon) {
            fprintf(stderr, "%s:%d:%d: error: %s\n", origin_file, line, col, err);
            ok = false;
        } else {
            ok = merge_file(ctx, dest, canon, child_import, skip_main,
                            origin_file, line, col);
            free(canon);
        }
        free(child_import);
    }
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
    free(dir);
    free(dir_import);
    return ok;
}

static bool process_uses_entry(LoadCtx *ctx, ASTNode *program, ASTNode *s,
                               const char *current_file) {
    bool ok = true;
    for (size_t e = 0; e < s->uses.count && ok; e++) {
        const char *path = s->uses.paths[e];
        if (is_wildcard_path(path)) {
            ok = expand_wildcard(ctx, program, path, true,
                                 current_file, s->line, s->col);
        } else {
            ok = load_import(ctx, program, current_file, path, true,
                             current_file, s->line, s->col);
        }
    }
    return ok;
}

static bool process_statement_uses(LoadCtx *ctx, ASTNode *program,
                                   const char *current_file) {
    ASTNodeList kept;
    ast_node_list_init(&kept);
    bool ok = true;
    // The loop bound is live: imports appended to `program` are copied into
    // `kept` as the loop reaches them (they no longer contain uses()).
    for (size_t i = 0; i < program->program.stmts.count; i++) {
        ASTNode *s = program->program.stmts.nodes[i];
        if (s->type == AST_USES) {
            ok = process_uses_entry(ctx, program, s, current_file);
            if (!ok) break;
            ast_free(s);
        } else {
            ast_node_list_append(&kept, s);
        }
    }
    if (!ok) {
        // Replace the statement array with what was processed so the caller's
        // teardown frees the surviving nodes; unprocessed nodes are abandoned.
        free(program->program.stmts.nodes);
        program->program.stmts = kept;
        return false;
    }
    free(program->program.stmts.nodes);
    program->program.stmts = kept;
    return true;
}

static bool load_packages(LoadCtx *ctx, ASTNode *program) {
    StrList modules;
    sl_init(&modules);
    for (size_t i=0;i<program->program.stmts.count;i++) {
        ASTNode *s = program->program.stmts.nodes[i];
        if (s->type == AST_MODDED) {
            for (size_t j=0;j<s->modded.module_count;j++) {
                sl_push(&modules, s->modded.modules[j]);
            }
        }
    }

    bool ok = true;
    for (size_t m=0;m<modules.count && ok;m++) {
        const char *name = modules.items[m];
        char pkgdir[1024];
        snprintf(pkgdir, sizeof(pkgdir), "packages/%s", name);
        struct stat st;
        if (stat(pkgdir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            fprintf(stderr, "Module '%s' declared by modded() is not installed.\n", name);
            fprintf(stderr, "Run 'cln mod add %s' then 'cln mod install'.\n", name);
            ok = false;
            break;
        }
        DIR *dir = opendir(pkgdir);
        if (!dir) { ok = false; break; }
        char **names = NULL;
        size_t count = 0;
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            if (!stmt_ends_with(ent->d_name, ".cmltn")) continue;
            names = realloc(names, sizeof(char *) * (count + 1));
            names[count++] = strdup_safe(ent->d_name);
        }
        closedir(dir);
        sort_names(names, count);
        for (size_t f=0;f<count && ok;f++) {
            char full[1600];
            snprintf(full, sizeof(full), "%s/%s", pkgdir, names[f]);
            char *canon = canonical_or_copy(full);
            ok = merge_file(ctx, program, canon, NULL, true,
                            pkgdir, 1, 1);
            free(canon);
        }
        for (size_t f=0;f<count;f++) free(names[f]);
        free(names);
    }
    sl_free(&modules);
    return ok;
}

static ASTNode *load_program(const char *path) {
    char *src = read_file_to_string(path);
    if (!src) {
        fprintf(stderr, "Error: cannot open source file '%s'\n", path);
        return NULL;
    }

    Parser parser;
    parser_init(&parser, src);
    ASTNode *program = parser_parse(&parser);

    char *root = project_root_for_source(path);
    permissions_reset();
    permissions_load_for_root(root);

    LoadCtx ctx;
    ctx_init(&ctx, root);

    size_t entry_count = program->program.stmts.count;
    bool ok = register_decls(&ctx, program, entry_count, path, false);
    if (ok) ok = process_statement_uses(&ctx, program, path);
    if (ok) ok = load_packages(&ctx, program);

    ctx_free(&ctx);
    free(root);
    free(src);

    if (!ok) {
        ast_free(program);
        return NULL;
    }
    return program;
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------
static const char *host_target(void);
static char *default_output_name(const char *path);

static int cmd_run(const char *path) {
    ASTNode *program = load_program(path);
    if (!program) return 1;
    Interpreter interp;
    interpreter_init(&interp);
    Value result = evaluate_program(&interp, program);
    value_free(result);
    interpreter_cleanup(&interp);
    ast_free(program);
    return 0;
}

static int cmd_check(const char *path) {
    ASTNode *program = load_program(path);
    if (!program) return 1;
    printf("OK: %s is valid Camelthon\n", path);
    ast_free(program);
    return 0;
}

static int cmd_emit_ir(const char *path) {
    ASTNode *program = load_program(path);
    if (!program) return 1;

    IRModule *module = ir_lower_from_ast(program);
    if (!module) {
        fprintf(stderr, "IR: failed to lower AST to IR\n");
        ast_free(program);
        return 1;
    }

    if (ir_module_validate(module) != 0) {
        fprintf(stderr, "IR: validation failed\n");
        ir_module_free(module);
        ast_free(program);
        return 1;
    }

    if (g_driver.opt_level > 0) {
        int applied = ir_optimize(module);
        driver_verbose("IR optimizations applied: %d", applied);
    }

    ir_module_print(module, stdout);
    ir_module_free(module);
    ast_free(program);
    return 0;
}

static int cmd_emit_asm(const char *path, const char *out_override) {
    ASTNode *program = load_program(path);
    if (!program) return 1;

    const char *target = g_driver.target ? g_driver.target : host_target();
    char *out = out_override ? strdup_safe(out_override) : default_output_name(path);
    char *asm_out = malloc(strlen(out) + 3);
    sprintf(asm_out, "%s.s", out);

    driver_verbose("Emitting assembly for %s -> %s (target %s)", path, asm_out, target);

    codegen_set_save_temps(true);
    int rc = codegen_compile_to_native(program, asm_out, target);
    codegen_set_save_temps(false);
    if (rc == 0) {
        printf("Assembly written: %s\n", asm_out);
    }
    free(out);
    free(asm_out);
    ast_free(program);
    return rc;
}

static int cmd_compile(const char *path, const char *out_override) {
    const char *target = g_driver.target ? g_driver.target : host_target();
    char *out = out_override ? strdup_safe(out_override) : default_output_name(path);

    /* Incremental build: skip if output is newer than source */
    if (!g_driver.verbose && !g_driver.save_temps) {
        unsigned long long src_mtime = cmltn_build_file_mtime_ns(path);
        unsigned long long out_mtime = cmltn_build_file_mtime_ns(out);
        if (src_mtime > 0 && out_mtime > 0 && src_mtime <= out_mtime) {
            printf("'%s' is up to date.\n", out);
            free(out);
            return 0;
        }
    }

    driver_verbose("Compiling %s -> %s (target %s, opt=%d)", path, out, target, g_driver.opt_level);

    ASTNode *program = load_program(path);
    if (!program) {
        free(out);
        return 1;
    }

    if (g_driver.opt_level > 0) {
        driver_verbose("Running IR optimization pipeline before codegen");
        IRModule *module = ir_lower_from_ast(program);
        if (module) {
            if (ir_module_validate(module) == 0) {
                int applied = ir_optimize(module);
                driver_verbose("IR optimizations applied: %d", applied);
            }
            ir_module_free(module);
        }
    }

    printf("Compiling %s -> %s (target %s)\n", path, out, target);
    codegen_set_save_temps(g_driver.save_temps);
    int rc = codegen_compile_to_native(program, out, target);
    codegen_set_save_temps(false);
    if (rc == 0) {
        printf("Built native executable: %s\n", out);
    }
    free(out);
    ast_free(program);
    return rc;
}

static const char *host_target(void) {
#if defined(__aarch64__)
    return "aarch64";
#elif defined(__x86_64__)
    return "x86_64";
#else
    return "unknown";
#endif
}

static char *default_output_name(const char *path) {
    char *copy = strdup_safe(path);
    char *base = basename(copy);
    char *dot = strrchr(base, '.');
    if (dot) *dot = '\0';
    char *out = strdup_safe(base);
    free(copy);
    return out;
}

static int cmd_fmt(const char *path) {
    fmt_format_file(path);
    return 0;
}

static int cmd_init(void) {
    struct stat st;
    if (stat(".cmlmod", &st) != 0) {
        FILE *f = fopen(".cmlmod", "w");
        if (f) {
            fprintf(f, "# Camelthon module manifest\n");
            fclose(f);
            printf("Created .cmlmod manifest\n");
        }
    } else {
        printf(".cmlmod already exists, leaving it unchanged\n");
    }

    if (stat(".cmlcfg", &st) != 0) {
        FILE *f = fopen(".cmlcfg", "w");
        if (f) {
            fprintf(f,
                "camelthon:\n"
                "    version: %s\n"
                "\n"
                "compiler:\n"
                "    enabled: true\n"
                "    optimization: 0\n"
                "\n"
                "interpreter:\n"
                "    enabled: true\n"
                "\n"
                "format:\n"
                "    indentation: 4\n"
                "    tab: false\n"
                "\n"
                "runtime:\n"
                "    name: default\n"
                "\n"
                "permissions:\n"
                "    system.command: false\n"
                "    system.command.timeout_ms: 30000\n", CMLTN_VERSION);
            fclose(f);
            printf("Created .cmlcfg configuration\n");
        }
    } else {
        printf(".cmlcfg already exists, leaving it unchanged\n");
    }

    if (stat("hello.cmltn", &st) != 0) {
        FILE *f = fopen("hello.cmltn", "w");
        if (f) {
            fprintf(f, "main () {\n    !print(\"Hello World\"),\n}\n");
            fclose(f);
            printf("Created hello.cmltn\n");
        }
    }
    printf("Camelthon project initialized.\n");
    return 0;
}

static int cmd_config(int argc, char **argv) {
    const char *path = (argc > 0) ? argv[0] : ".cmlcfg";
    char *content = read_file_to_string(path);
    if (!content) {
        printf("No configuration file '%s' found. Showing built-in defaults:\n\n", path);
        printf("camelthon:\n    version: %s\n\n", CMLTN_VERSION);
        printf("compiler:\n    enabled: true\n    optimization: 0\n\n");
        printf("interpreter:\n    enabled: true\n\n");
        printf("format:\n    indentation: 4\n    tab: false\n\n");
        printf("runtime:\n    name: default\n");
        return 0;
    }
    ConfigFile *cfg = config_parse(content);
    free(content);
    if (!cfg) {
        fprintf(stderr, "Invalid configuration file: %s\n", path);
        return 1;
    }
    config_print(cfg);
    config_free(cfg);
    return 0;
}

static int cmd_mod(int argc, char **argv) {
    if (argc == 0) {
        fprintf(stderr, "Usage: cln mod <list|add|remove|install|update|info> [name]\n");
        return 1;
    }
    const char *sub = argv[0];
    if (strcmp(sub, "list") == 0) { mod_list(); return 0; }
    if (strcmp(sub, "add") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln mod add <name>\n"); return 1; }
        mod_add(argv[1]); return 0;
    }
    if (strcmp(sub, "remove") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln mod remove <name>\n"); return 1; }
        mod_remove(argv[1]); return 0;
    }
    if (strcmp(sub, "install") == 0) { mod_install(); return 0; }
    if (strcmp(sub, "update") == 0) { mod_update(); return 0; }
    if (strcmp(sub, "info") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln mod info <name>\n"); return 1; }
        mod_info(argv[1]); return 0;
    }
    fprintf(stderr, "Unknown mod subcommand: %s\n", sub);
    return 1;
}

static void print_help(void) {
    printf(
        "Camelthon CLI (cln) v%s\n\n"
        "Usage: cln <command> [arguments]\n\n"
        "Commands:\n"
        "  run <file.cmltn>       Interpret and execute a Camelthon program\n"
        "  build <file.cmltn>     Compile to a native executable\n"
        "  compile <file.cmltn>   Compile to a native executable (alias of build)\n"
        "  check <file.cmltn>     Parse and validate a program without running\n"
        "  emit-ir <file.cmltn>   Emit intermediate representation to stdout\n"
        "  emit-asm <file.cmltn>  Emit assembly to <file>.s\n"
        "  fmt <file.cmltn>       Format source (normalize indentation/spacing)\n"
        "  repl                   Start an interactive Camelthon session\n"
        "  init                   Initialize a Camelthon project in the current directory\n"
        "  mod <subcommand>       Manage modules (list, add, remove, install, update, info)\n"
        "  config [file]          Show .cmlcfg configuration (or built-in defaults)\n"
        "  version                Print the Camelthon version\n"
        "  help                   Show this help message\n"
        "Options:\n"
        "  -v                     Verbose diagnostic output\n"
        "  -t <triple>            Target triple (e.g. aarch64-linux-gnu)\n"
        "  -O <level>             Optimization level (0=none, 1=basic)\n", CMLTN_VERSION);
}

static void setup_runtime_path(void) {
    if (getenv("CMLTN_RUNTIME_OBJ") != NULL) return;

    char exe[1024];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return;
    exe[n] = '\0';

    char *exe_copy = strdup_safe(exe);
    char *dir = dirname(exe_copy);

    const char *rel[] = {
        "/bootstrap/runtime/cmltn_runtime.o",
        "/runtime/cmltn_runtime.o",
        "/../bootstrap/runtime/cmltn_runtime.o",
    };
    for (size_t i = 0; i < sizeof(rel)/sizeof(rel[0]); i++) {
        char candidate[1200];
        snprintf(candidate, sizeof(candidate), "%s%s", dir, rel[i]);
        if (access(candidate, R_OK) == 0) {
            setenv("CMLTN_RUNTIME_OBJ", candidate, 1);
            break;
        }
    }
    free(exe_copy);
}

int main(int argc, char **argv) {
    setup_runtime_path();

    int optind = driver_parse_options(argc, argv);
    if (optind < 0) {
        fprintf(stderr, "Usage: cln [options] <command> [arguments]\n");
        print_help();
        return 1;
    }
    argc -= optind;
    argv += optind;

    if (argc < 1) {
        print_help();
        return 1;
    }

    const char *cmd = argv[0];
    int rc = 0;

    if (strcmp(cmd, "run") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln run <file.cmltn>\n"); return 1; }
        rc = cmd_run(argv[1]);
    } else if (strcmp(cmd, "build") == 0 || strcmp(cmd, "compile") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln %s <file.cmltn> [output]\n", cmd); return 1; }
        rc = cmd_compile(argv[1], argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "check") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln check <file.cmltn>\n"); return 1; }
        rc = cmd_check(argv[1]);
    } else if (strcmp(cmd, "emit-ir") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln emit-ir <file.cmltn>\n"); return 1; }
        rc = cmd_emit_ir(argv[1]);
    } else if (strcmp(cmd, "emit-asm") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln emit-asm <file.cmltn> [output.s]\n"); return 1; }
        rc = cmd_emit_asm(argv[1], argc >= 3 ? argv[2] : NULL);
    } else if (strcmp(cmd, "fmt") == 0) {
        if (argc < 2) { fprintf(stderr, "Usage: cln fmt <file.cmltn>\n"); return 1; }
        rc = cmd_fmt(argv[1]);
    } else if (strcmp(cmd, "repl") == 0) {
        repl_start();
    } else if (strcmp(cmd, "init") == 0) {
        rc = cmd_init();
    } else if (strcmp(cmd, "mod") == 0) {
        rc = cmd_mod(argc - 1, argv + 1);
    } else if (strcmp(cmd, "config") == 0) {
        rc = cmd_config(argc - 1, argv + 1);
    } else if (strcmp(cmd, "version") == 0) {
        printf("Camelthon v%s\n", CMLTN_VERSION);
    } else if (strcmp(cmd, "help") == 0 || strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0) {
        print_help();
    } else {
        fprintf(stderr, "Unknown command: %s\n\n", cmd);
        print_help();
        rc = 1;
    }

    return rc;
}
