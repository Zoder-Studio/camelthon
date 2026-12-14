#include "../include/codegen.h"
#include "../include/assembler.h"
#include "../include/linker.h"
#include "../include/debug.h"
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../include/permissions.h"
#include "../runtime/command_core.h"
// ---------------------------------------------------------------------------
// Camelthon native code generator (bootstrap backend)
// Targets AArch64 (ARM64) Linux/Android. Emits GNU assembler syntax and uses
// the system assembler/linker ONLY to assemble and link our generated code
// against the Camelthon runtime object. All code here is our own generator.
// ---------------------------------------------------------------------------

typedef struct {
    char *name;
    int offset;
    bool mutable;
} Var;

/* When true, intermediate .s and .o files are preserved. */
static bool g_codegen_save_temps = false;

void codegen_set_save_temps(bool save) {
    g_codegen_save_temps = save;
}

typedef struct {
    Var *vars;
    size_t count;
    size_t capacity;
} VarTable;

static void vt_init(VarTable *vt) { vt->vars = NULL; vt->count = 0; vt->capacity = 0; }
static void vt_free(VarTable *vt) { for (size_t i=0;i<vt->count;i++) free(vt->vars[i].name); free(vt->vars); }

static int vt_find(VarTable *vt, const char *name) {
    for (size_t i=0;i<vt->count;i++) if (strcmp(vt->vars[i].name, name)==0) return (int)i;
    return -1;
}

static int vt_add(VarTable *vt, const char *name, bool mut) {
    int existing = vt_find(vt, name);
    if (existing >= 0) return existing;
    if (vt->count+1 > vt->capacity) {
        vt->capacity = vt->capacity<8?8:vt->capacity*2;
        vt->vars = realloc(vt->vars, sizeof(Var)*vt->capacity);
    }
    vt->vars[vt->count].name = strdup_safe(name);
    vt->vars[vt->count].mutable = mut;
    vt->vars[vt->count].offset = -8 * (int)(vt->count + 1);
    vt->count++;
    return (int)(vt->count - 1);
}

// Collect variables from a statement list (recursively) so we can allocate slots
static void collect_vars(ASTNodeList *body, VarTable *vt) {
    for (size_t i=0;i<body->count;i++) {
        ASTNode *s = body->nodes[i];
        switch (s->type) {
            case AST_VAR_DECL:
                vt_add(vt, s->var_decl.name, s->var_decl.is_mutable);
                break;
            case AST_IF:
                collect_vars(&s->if_stmt.then_body, vt);
                for (size_t j=0;j<s->if_stmt.ifelse_count;j++) collect_vars(&s->if_stmt.ifelse_bodies[j], vt);
                if (s->if_stmt.has_else) collect_vars(&s->if_stmt.else_body, vt);
                break;
            case AST_WHILE:
                collect_vars(&s->while_stmt.body, vt);
                break;
            case AST_LOOP:
                collect_vars(&s->loop_stmt.body, vt);
                break;
            case AST_TRY_CATCH:
                collect_vars(&s->try_catch.try_body, vt);
                collect_vars(&s->try_catch.catch_body, vt);
                break;
            default: break;
        }
    }
}

typedef struct {
    FILE *out;
    int label_counter;
    int string_counter;
    int float_counter;
    bool failed;
    const char *error_msg;
    VarTable *vt;
    const char *func_name;
    CmltnDebug debug;
} Codegen;

static int fresh_label(Codegen *cg) { return cg->label_counter++; }

static void emit(Codegen *cg, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vfprintf(cg->out, fmt, args);
    va_end(args);
    fprintf(cg->out, "\n");
}

static void fail(Codegen *cg, const char *msg) {
    if (!cg->failed) { cg->failed = true; cg->error_msg = msg; }
}

static void emit_int_const(Codegen *cg, int64_t v) {
    emit(cg, "    ldr x0, =%lld", (long long)v);
    emit(cg, "    bl rt_int");
}

static void emit_string_const(Codegen *cg, const char *s) {
    int id = cg->string_counter++;
    emit(cg, "    .section .rodata");
    emit(cg, ".Lstr%d:", id);
    size_t len = strlen(s);
    // Emit bytes safely, one directive per line (robust for any content)
    for (size_t i=0;i<len;i++) {
        fprintf(cg->out, "    .byte 0x%02x\n", (unsigned char)s[i]);
    }
    fprintf(cg->out, "    .byte 0x00\n");
    emit(cg, "    .text");
    emit(cg, "    adrp x0, .Lstr%d", id);
    emit(cg, "    add x0, x0, :lo12:.Lstr%d", id);
    emit(cg, "    bl rt_string");
}

static void emit_float_const(Codegen *cg, double d) {
    int id = cg->float_counter++;
    uint64_t bits;
    memcpy(&bits, &d, sizeof(bits));
    emit(cg, "    .section .rodata");
    emit(cg, "    .align 3");
    emit(cg, ".Lflt%d:", id);
    emit(cg, "    .quad 0x%llx", (unsigned long long)bits);
    emit(cg, "    .text");
    emit(cg, "    adrp x0, .Lflt%d", id);
    emit(cg, "    add x0, x0, :lo12:.Lflt%d", id);
    emit(cg, "    ldr d0, [x0]");
    emit(cg, "    bl rt_float");
}

static void sanitize_ident(char *dst, size_t n, const char *src) {
    size_t j = 0;
    bool start = true;
    for (size_t i = 0; src[i] && j + 1 < n; i++) {
        char c = src[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '_';
        if (!ok) c = '_';
        if (start && c >= '0' && c <= '9') c = '_';
        dst[j++] = c;
        start = false;
    }
    dst[j] = '\0';
}

static const char *map_func_label(char *buf, size_t n, const char *name) {
    if (strcmp(name, "main") == 0) {
        snprintf(buf, n, "cmltn_main");
    } else {
        char safe[512];
        sanitize_ident(safe, sizeof(safe), name);
        snprintf(buf, n, "cmltn_fn_%s", safe);
    }
    return buf;
}

// Emit expression; result pointer left in x0
static void emit_expr(Codegen *cg, ASTNode *node);

// Map a Camelthon native primitive name to its native-runtime symbol and arity.
// Returns NULL if the name is not a native primitive supported by the native
// backend. The arity is the exact number of arguments the runtime symbol takes;
// public Camelthon wrappers in std/*.cmltn always call primitives with it.
typedef struct { const char *name; const char *sym; int arity; } NativeMap;

static const NativeMap NATIVE_MAP[] = {
    {"__os", "rt_platform_os", 0},
    {"__arch", "rt_platform_arch", 0},
    {"__now_ms", "rt_now_ms", 0},
    {"__unix_time", "rt_unix_time", 0},
    {"__env_get", "rt_env_get", 1},
    {"__fs_read", "rt_fs_read", 1},
    {"__fs_write", "rt_fs_write", 2},
    {"__fs_append", "rt_fs_append", 2},
    {"__fs_exists", "rt_fs_exists", 1},
    {"__tcp_connect", "rt_tcp_connect", 2},
    {"__tcp_connect_timeout", "rt_tcp_connect_timeout", 3},
    {"__tcp_send", "rt_tcp_send", 2},
    {"__tcp_recv", "rt_tcp_recv", 2},
    {"__tcp_close", "rt_tcp_close", 1},
    {"__dns_lookup", "rt_dns_lookup", 1},
    {"__url_encode", "rt_url_encode", 1},
    {"__http_get", "rt_http_get", 1},
    {"__http_get_timeout", "rt_http_get_timeout", 3},
    {"__http_request", "rt_http_request", 4},
    {"__http_request_timeout", "rt_http_request_timeout", 6},
    {"__http_open", "rt_http_open", 6},
    {"__http_status", "rt_http_status", 1},
    {"__http_headers", "rt_http_headers", 1},
    {"__http_read", "rt_http_read", 2},
    {"__http_close", "rt_http_close", 1},
    {"__json_parse", "rt_json_parse", 1},
    {"__json_encode", "rt_json_encode", 1},
    {"__json_get", "rt_json_get", 2},
    /* graphics primitives */
    {"__gfx_version", "rt_gfx_version", 0},
    {"__gfx_ffmpeg_available", "rt_gfx_ffmpeg_available", 0},
    {"__gfx_mesh_cube_create", "rt_gfx_mesh_cube_create", 1},
    {"__gfx_mesh_plane_create", "rt_gfx_mesh_plane_create", 1},
    {"__gfx_mesh_sphere_create", "rt_gfx_mesh_sphere_create", 2},
    {"__gfx_mesh_custom_create", "rt_gfx_mesh_custom_create", 2},
    {"__gfx_mesh_load_obj", "rt_gfx_mesh_load_obj", 1},
    {"__gfx_mesh_load_gltf", "rt_gfx_mesh_load_gltf", 1},
    {"__gfx_mesh_set_position", "rt_gfx_mesh_set_position", 4},
    {"__gfx_mesh_set_rotation", "rt_gfx_mesh_set_rotation", 4},
    {"__gfx_mesh_set_scale", "rt_gfx_mesh_set_scale", 4},
    {"__gfx_mesh_set_material", "rt_gfx_mesh_set_material", 2},
    {"__gfx_mesh_set_animation", "rt_gfx_mesh_set_animation", 2},
    {"__gfx_mesh_set_culling", "rt_gfx_mesh_set_culling", 2},
    {"__gfx_mesh_set_lighting", "rt_gfx_mesh_set_lighting", 2},
    {"__gfx_mesh_destroy", "rt_gfx_mesh_destroy", 1},
    {"__gfx_mesh_vertex_count", "rt_gfx_mesh_vertex_count", 1},
    {"__gfx_mesh_triangle_count", "rt_gfx_mesh_triangle_count", 1},
    {"__gfx_camera_perspective", "rt_gfx_camera_perspective", 3},
    {"__gfx_camera_orthographic", "rt_gfx_camera_orthographic", 3},
    {"__gfx_camera_set_position", "rt_gfx_camera_set_position", 4},
    {"__gfx_camera_set_rotation", "rt_gfx_camera_set_rotation", 4},
    {"__gfx_camera_look_at", "rt_gfx_camera_look_at", 7},
    {"__gfx_camera_set_fov", "rt_gfx_camera_set_fov", 2},
    {"__gfx_camera_set_clip", "rt_gfx_camera_set_clip", 3},
    {"__gfx_camera_destroy", "rt_gfx_camera_destroy", 1},
    {"__gfx_scene_create", "rt_gfx_scene_create", 0},
    {"__gfx_scene_add_mesh", "rt_gfx_scene_add_mesh", 2},
    {"__gfx_scene_add_camera", "rt_gfx_scene_add_camera", 2},
    {"__gfx_scene_add_light", "rt_gfx_scene_add_light", 2},
    {"__gfx_scene_destroy", "rt_gfx_scene_destroy", 1},
    {"__gfx_scene_set_ambient", "rt_gfx_scene_set_ambient", 5},
    {"__gfx_material_create", "rt_gfx_material_create", 7},
    {"__gfx_material_set_texture", "rt_gfx_material_set_texture", 2},
    {"__gfx_material_set_uv_scale", "rt_gfx_material_set_uv_scale", 2},
    {"__gfx_material_destroy", "rt_gfx_material_destroy", 1},
    {"__gfx_texture_solid", "rt_gfx_texture_solid", 3},
    {"__gfx_texture_checker", "rt_gfx_texture_checker", 7},
    {"__gfx_texture_destroy", "rt_gfx_texture_destroy", 1},
    {"__gfx_texture_load_png", "rt_gfx_texture_load_png", 1},
    {"__gfx_texture_load_jpeg", "rt_gfx_texture_load_jpeg", 1},
    {"__gfx_texture_set_filter", "rt_gfx_texture_set_filter", 2},
    {"__gfx_texture_set_wrap", "rt_gfx_texture_set_wrap", 3},
    {"__gfx_light_ambient", "rt_gfx_light_ambient", 4},
    {"__gfx_light_directional", "rt_gfx_light_directional", 7},
    {"__gfx_light_point", "rt_gfx_light_point", 7},
    {"__gfx_light_spot", "rt_gfx_light_spot", 10},
    {"__gfx_light_destroy", "rt_gfx_light_destroy", 1},
    {"__gfx_fb_create", "rt_gfx_fb_create", 2},
    {"__gfx_fb_destroy", "rt_gfx_fb_destroy", 1},
    {"__gfx_fb_width", "rt_gfx_fb_width", 1},
    {"__gfx_fb_height", "rt_gfx_fb_height", 1},
    {"__gfx_fb_checksum", "rt_gfx_fb_checksum", 1},
    {"__gfx_fb_non_background", "rt_gfx_fb_non_background", 4},
    {"__gfx_fb_get_pixel", "rt_gfx_fb_get_pixel", 3},
    {"__gfx_render", "rt_gfx_render", 3},
    {"__gfx_render_at", "rt_gfx_render_at", 4},
    {"__gfx_render_ppm", "rt_gfx_render_ppm", 5},
    {"__gfx_render_png", "rt_gfx_render_png", 5},
    {"__gfx_animation_create", "rt_gfx_animation_create", 0},
    {"__gfx_animation_kf_position", "rt_gfx_animation_kf_position", 5},
    {"__gfx_animation_kf_rotation", "rt_gfx_animation_kf_rotation", 5},
    {"__gfx_animation_kf_scale", "rt_gfx_animation_kf_scale", 5},
    {"__gfx_animation_set_interpolation", "rt_gfx_animation_set_interpolation", 2},
    {"__gfx_animation_duration", "rt_gfx_animation_duration", 1},
    {"__gfx_animation_destroy", "rt_gfx_animation_destroy", 1},
    {"__gfx_image_write_ppm", "rt_gfx_image_write_ppm", 2},
    {"__gfx_image_write_png", "rt_gfx_image_write_png", 2},
    {"__gfx_video_export", "rt_gfx_video_export", 7},
    {"__gfx_last_error", "rt_gfx_last_error", 0},
};

static const NativeMap *native_lookup(const char *name) {
    for (size_t i = 0; i < sizeof(NATIVE_MAP)/sizeof(NATIVE_MAP[0]); i++) {
        if (strcmp(name, NATIVE_MAP[i].name) == 0) return &NATIVE_MAP[i];
    }
    return NULL;
}

static void emit_call_args(Codegen *cg, ASTNodeList *args) {
    size_t n = args->count;
    if (n > 8) { fail(cg, "Native backend supports at most 8 arguments per call"); return; }
    for (size_t i=0;i<n;i++) {
        emit_expr(cg, args->nodes[i]);
        emit(cg, "    str x0, [sp, #-16]!");
    }
    // Pop into registers: last arg -> highest register
    for (int i=(int)n-1;i>=0;i--) {
        emit(cg, "    ldr x%d, [sp], #16", i);
    }
}

static void emit_expr(Codegen *cg, ASTNode *node) {
    if (!node) { emit(cg, "    bl rt_null"); return; }
    switch (node->type) {
        case AST_LITERAL_INT: emit_int_const(cg, node->int_val); break;
        case AST_LITERAL_FLOAT: emit_float_const(cg, node->float_val); break;
        case AST_LITERAL_STRING: emit_string_const(cg, node->string_val); break;
        case AST_LITERAL_BOOL:
            emit(cg, "    mov x0, #%d", node->bool_val ? 1 : 0);
            emit(cg, "    bl rt_bool");
            break;
        case AST_LITERAL_NULL: emit(cg, "    bl rt_null"); break;
        case AST_LITERAL_LIST: {
            size_t n = node->list_val.elements.count;
            size_t bytes = ((n*8 + 15)/16)*16;
            if (bytes == 0) bytes = 16;
            emit(cg, "    sub sp, sp, #%zu", bytes);
            for (size_t i=0;i<n;i++) {
                emit_expr(cg, node->list_val.elements.nodes[i]);
                emit(cg, "    str x0, [sp, #%zu]", i*8);
            }
            emit(cg, "    mov x0, sp");
            emit(cg, "    mov x1, #%zu", n);
            emit(cg, "    bl rt_list_from");
            emit(cg, "    add sp, sp, #%zu", bytes);
            break;
        }
        case AST_VARIABLE: {
            int idx = vt_find(cg->vt, node->var_name);
            if (idx < 0) { fail(cg, "Unknown variable in native codegen"); return; }
            emit(cg, "    ldr x0, [x29, #%d]", cg->vt->vars[idx].offset);
            break;
        }
        case AST_BUILTIN_PRINT:
            emit_expr(cg, node->print_stmt.arg);
            emit(cg, "    bl rt_print");
            break;
        case AST_BUILTIN_PRINTML:
            emit_expr(cg, node->printml_stmt.arg);
            emit(cg, "    bl rt_printml");
            break;
        case AST_BUILTIN_INPUT:
            emit_expr(cg, node->input_expr.prompt);
            emit(cg, "    bl rt_input");
            break;
        case AST_BUILTIN_COMMAND: {
            emit_expr(cg, node->command.command);
            emit(cg, "    str x0, [sp, #-16]!");
            if (node->command.timeout_ms) {
                emit_expr(cg, node->command.timeout_ms);
            } else {
                emit(cg, "    mov x0, #%d", permissions_command_timeout());
            }
            emit(cg, "    mov x1, x0");
            emit(cg, "    ldr x0, [sp], #16");
            emit(cg, "    bl rt_command");
            break;
        }

        case AST_CALL: {
            const NativeMap *nm = native_lookup(node->call.name);
            if (nm) {
                if ((int)node->call.args.count != nm->arity) {
                    fail(cg, "native primitive arity mismatch: use the public std/ wrappers");
                    break;
                }
                emit_call_args(cg, &node->call.args);
                emit(cg, "    bl %s", nm->sym);
                break;
            }
            if (strncmp(node->call.name, "__", 2) == 0) {
                fail(cg, "unknown native primitive (reserved '__' prefix)");
                break;
            }
            emit_call_args(cg, &node->call.args);
            char lbl[512];
            map_func_label(lbl, sizeof(lbl), node->call.name);
            emit(cg, "    bl %s", lbl);
            break;
        }
        case AST_INDEX: {
            emit_expr(cg, node->index_expr.object);
            emit(cg, "    str x0, [sp, #-16]!");
            emit_expr(cg, node->index_expr.index);
            emit(cg, "    mov x1, x0");
            emit(cg, "    ldr x0, [sp], #16");
            emit(cg, "    bl rt_index");
            break;
        }
        case AST_UNARY:
            emit_expr(cg, node->unary.operand);
            if (node->unary.op == TOKEN_MINUS) emit(cg, "    bl rt_neg");
            else if (node->unary.op == TOKEN_NOT) emit(cg, "    bl rt_not");
            // unary plus: no-op
            break;
        case AST_BINARY: {
            emit_expr(cg, node->binary.left);
            emit(cg, "    str x0, [sp, #-16]!");
            emit_expr(cg, node->binary.right);
            emit(cg, "    mov x1, x0");
            emit(cg, "    ldr x0, [sp], #16");
            const char *fn = NULL;
            switch (node->binary.op) {
                case TOKEN_PLUS: fn = "rt_add"; break;
                case TOKEN_MINUS: fn = "rt_sub"; break;
                case TOKEN_STAR: fn = "rt_mul"; break;
                case TOKEN_SLASH: fn = "rt_div"; break;
                case TOKEN_PERCENT: fn = "rt_mod"; break;
                case TOKEN_EQ: fn = "rt_eq"; break;
                case TOKEN_NE: fn = "rt_ne"; break;
                case TOKEN_LT: fn = "rt_lt"; break;
                case TOKEN_LE: fn = "rt_le"; break;
                case TOKEN_GT: fn = "rt_gt"; break;
                case TOKEN_GE: fn = "rt_ge"; break;
                case TOKEN_AND: fn = "rt_and"; break;
                case TOKEN_OR: fn = "rt_or"; break;
                default: fail(cg, "Unsupported binary operator in native codegen"); return;
            }
            emit(cg, "    bl %s", fn);
            break;
        }
        case AST_EXPR_STMT:
            emit_expr(cg, node->expr_stmt.expr);
            break;
        default:
            fail(cg, "Unsupported expression in native codegen");
            break;
    }
}

static void emit_block(Codegen *cg, ASTNodeList *body);

static void emit_stmt(Codegen *cg, ASTNode *s) {
    switch (s->type) {
        case AST_VAR_DECL: {
            emit_expr(cg, s->var_decl.initializer);
            int idx = vt_find(cg->vt, s->var_decl.name);
            if (idx < 0) { fail(cg, "Internal: variable slot missing"); return; }
            emit(cg, "    str x0, [x29, #%d]", cg->vt->vars[idx].offset);
            break;
        }
        case AST_ASSIGN: {
            int idx = vt_find(cg->vt, s->assign.name);
            if (idx < 0) { fail(cg, "Assignment to undeclared variable in native codegen"); return; }
            if (!cg->vt->vars[idx].mutable) { fail(cg, "Cannot reassign immutable variable (val) in native codegen"); return; }
            emit_expr(cg, s->assign.value);
            emit(cg, "    str x0, [x29, #%d]", cg->vt->vars[idx].offset);
            break;
        }
        case AST_RETURN: {
            if (s->return_stmt.value) emit_expr(cg, s->return_stmt.value);
            else emit(cg, "    bl rt_null");
            emit(cg, "    b .Lret_%s", cg->func_name);
            break;
        }
        case AST_BUILTIN_PRINT:
        case AST_BUILTIN_PRINTML:
            emit_expr(cg, s);
            break;
        case AST_CALL:
            emit_expr(cg, s);
            break;
        case AST_EXPR_STMT:
            emit_expr(cg, s->expr_stmt.expr);
            break;
        case AST_IF: {
            int id = fresh_label(cg);
            emit_expr(cg, s->if_stmt.condition);
            emit(cg, "    bl rt_truthy");
            emit(cg, "    cbz w0, .Lif_else_%d", id);
            emit_block(cg, &s->if_stmt.then_body);
            emit(cg, "    b .Lif_end_%d", id);
            emit(cg, ".Lif_else_%d:", id);
            for (size_t i=0;i<s->if_stmt.ifelse_count;i++) {
                emit_expr(cg, s->if_stmt.ifelse_conditions[i]);
                emit(cg, "    bl rt_truthy");
                emit(cg, "    cbz w0, .Lif_next_%d_%zu", id, i);
                emit_block(cg, &s->if_stmt.ifelse_bodies[i]);
                emit(cg, "    b .Lif_end_%d", id);
                emit(cg, ".Lif_next_%d_%zu:", id, i);
            }
            if (s->if_stmt.has_else) emit_block(cg, &s->if_stmt.else_body);
            emit(cg, ".Lif_end_%d:", id);
            break;
        }
        case AST_WHILE: {
            int id = fresh_label(cg);
            emit(cg, ".Lwhile_start_%d:", id);
            emit_expr(cg, s->while_stmt.condition);
            emit(cg, "    bl rt_truthy");
            emit(cg, "    cbz w0, .Lwhile_end_%d", id);
            emit_block(cg, &s->while_stmt.body);
            emit(cg, "    b .Lwhile_start_%d", id);
            emit(cg, ".Lwhile_end_%d:", id);
            break;
        }
        case AST_LOOP: {
            int id = fresh_label(cg);
            emit_expr(cg, s->loop_stmt.count_expr);
            emit(cg, "    bl rt_as_int");
            emit(cg, "    str x0, [sp, #-16]!");
            emit(cg, "    str x0, [sp, #8]");
            emit(cg, "    mov x1, #0");
            emit(cg, "    str x1, [sp, #0]");
            emit(cg, ".Lloop_start_%d:", id);
            emit(cg, "    ldr x1, [sp, #0]");
            emit(cg, "    ldr x0, [sp, #8]");
            emit(cg, "    cmp x1, x0");
            emit(cg, "    b.ge .Lloop_end_%d", id);
            emit_block(cg, &s->loop_stmt.body);
            emit(cg, "    ldr x1, [sp, #0]");
            emit(cg, "    add x1, x1, #1");
            emit(cg, "    str x1, [sp, #0]");
            emit(cg, "    b .Lloop_start_%d", id);
            emit(cg, ".Lloop_end_%d:", id);
            emit(cg, "    add sp, sp, #16");
            break;
        }
        case AST_TRY_CATCH:
            fail(cg, "try/catch is not yet supported by the native backend; run with 'cln run'");
            break;
        default:
            fail(cg, "Unsupported statement in native codegen");
            break;
    }
}

static void emit_block(Codegen *cg, ASTNodeList *body) {
    for (size_t i=0;i<body->count;i++) emit_stmt(cg, body->nodes[i]);
}

static void emit_function(Codegen *cg, ASTNode *fn) {
    VarTable vt;
    vt_init(&vt);
    for (size_t i=0;i<fn->func_decl.param_count;i++) {
        if (i >= 8) { fail(cg, "Native backend supports at most 8 parameters"); vt_free(&vt); return; }
        vt_add(&vt, fn->func_decl.params[i], true);
    }
    collect_vars(&fn->func_decl.body, &vt);

    size_t n = vt.count;
    size_t frame = ((n*8 + 15)/16)*16;
    if (frame == 0) frame = 16;

    cg->vt = &vt;
    cg->func_name = fn->func_decl.name;

    char label[512];
    map_func_label(label, sizeof(label), fn->func_decl.name);

    emit(cg, "    .global %s", label);
    emit(cg, "%s:", label);
    emit(cg, "    stp x29, x30, [sp, #-16]!");
    emit(cg, "    mov x29, sp");
    emit(cg, "    sub sp, sp, #%zu", frame);

    for (size_t i=0;i<fn->func_decl.param_count && i<8;i++) {
        int idx = vt_find(&vt, fn->func_decl.params[i]);
        emit(cg, "    str x%zu, [x29, #%d]", i, vt.vars[idx].offset);
    }

    emit_block(cg, &fn->func_decl.body);

    emit(cg, "    bl rt_null");
    emit(cg, ".Lret_%s:", fn->func_decl.name);
    emit(cg, "    mov sp, x29");
    emit(cg, "    ldp x29, x30, [sp], #16");
    emit(cg, "    ret");

    vt_free(&vt);
    cg->vt = NULL;
    cg->func_name = NULL;

    // Emit alias stubs so qualified/imported names resolve to the primary function.
    char primary[512];
    map_func_label(primary, sizeof(primary), fn->func_decl.name);
    for (size_t k = 0; k < fn->func_decl.extra_name_count; k++) {
        char extra[512];
        map_func_label(extra, sizeof(extra), fn->func_decl.extra_names[k]);
        emit(cg, "    .global %s", extra);
        emit(cg, "%s:", extra);
        emit(cg, "    b %s", primary);
    }
}

static const char *find_runtime_obj(char *buf, size_t n) {
    const char *env = getenv("CMLTN_RUNTIME_OBJ");
    if (env && access(env, R_OK) == 0) { snprintf(buf, n, "%s", env); return buf; }
    const char *candidates[] = {
        "bootstrap/runtime/cmltn_runtime.o",
        "../bootstrap/runtime/cmltn_runtime.o",
        "runtime/cmltn_runtime.o",
    };
    for (size_t i=0;i<sizeof(candidates)/sizeof(candidates[0]);i++) {
        if (access(candidates[i], R_OK) == 0) { snprintf(buf, n, "%s", candidates[i]); return buf; }
    }
    return NULL;
}

int codegen_compile_to_native(ASTNode *program, const char *output_filename, const char *target_arch) {
    if (target_arch && strcmp(target_arch, "aarch64") != 0 && strcmp(target_arch, "arm64") != 0) {
        fprintf(stderr, "Native backend: target '%s' is not yet supported by this build (only aarch64).\n", target_arch);
        return 1;
    }

    char asm_path[1024];
    snprintf(asm_path, sizeof(asm_path), "%s.s", output_filename);
    FILE *out = fopen(asm_path, "w");
    if (!out) { fprintf(stderr, "Cannot create assembly output: %s\n", asm_path); return 1; }

    Codegen cg;
    memset(&cg, 0, sizeof(cg));
    cg.out = out;
    cmltn_debug_init(&cg.debug, CMLTN_DEBUG_LINE_NUMBERS);

    /* Emit source file directive for debug info */
    cmltn_debug_emit_file(out, cg.debug.file_id, output_filename);

    emit(&cg, "    .text");
    emit(&cg, "    .global main");
    emit(&cg, ".data");
    emit(&cg, ".globl cmltn_perm_system_command");
    emit(&cg, "cmltn_perm_system_command:");
    emit(&cg, "    .quad %d", permission_is_granted(CMLTN_PERM_SYSTEM_COMMAND) ? 1 : 0);
    emit(&cg, ".text");
    emit(&cg, "main:");
    emit(&cg, "    stp x29, x30, [sp, #-16]!");
    emit(&cg, "    mov x29, sp");
    emit(&cg, "    bl cmltn_main");
    emit(&cg, "    mov w0, #0");
    emit(&cg, "    ldp x29, x30, [sp], #16");
    emit(&cg, "    ret");

    bool found_main = false;
    for (size_t i=0;i<program->program.stmts.count;i++) {
        ASTNode *s = program->program.stmts.nodes[i];
        if (s->type == AST_FUNC_DECL) {
            if (strcmp(s->func_decl.name, "main") == 0) found_main = true;
            emit_function(&cg, s);
        }
    }

    emit(&cg, "    .section .note.GNU-stack,\"\",%%progbits");

    /* Emit DWARF debug info section */
    if (cg.debug.kind == CMLTN_DEBUG_DWARF) {
        const char *func_names[] = { "main" };
        int func_lines[] = { 1 };
        cmltn_debug_emit_dwarf(out, output_filename,
                               NULL, 0,
                               func_names, 1,
                               func_lines);
    }

    fclose(out);

    if (!found_main) {
        fprintf(stderr, "Native backend: no main() found.\n");
        remove(asm_path);
        return 1;
    }
    if (cg.failed) {
        fprintf(stderr, "Native backend error: %s\n", cg.error_msg ? cg.error_msg : "unknown");
        // Keep .s for inspection? Remove to avoid confusion.
        remove(asm_path);
        return 1;
    }

    char runtime_obj[1024];
    const char *rt = find_runtime_obj(runtime_obj, sizeof(runtime_obj));
    if (!rt) {
        fprintf(stderr, "Native backend: Camelthon runtime object 'cmltn_runtime.o' not found.\n");
        fprintf(stderr, "Build the project (make) so bootstrap/runtime/cmltn_runtime.o exists, or set CMLTN_RUNTIME_OBJ.\n");
        remove(asm_path);
        return 1;
    }

    const CmltnAsmTool *asm_tool = cmltn_as_detect_tool(target_arch, NULL);
    if (!asm_tool) {
        fprintf(stderr, "Native backend: no assembler found for target '%s'\n",
                target_arch);
        if (!g_codegen_save_temps) remove(asm_path);
        return 1;
    }

    char obj_path[1024];
    snprintf(obj_path, sizeof(obj_path), "%s.o", output_filename);

    CmltnAsmResult asm_res;
    int rc = cmltn_as_assemble(asm_tool, target_arch, asm_path, obj_path, &asm_res);
    if (rc != 0) {
        fprintf(stderr, "Native backend: assembler failed (exit %d)\n",
                asm_res.exit_code);
        if (asm_res.stderr_data)
            fprintf(stderr, "%s", asm_res.stderr_data);
        cmltn_as_result_free(&asm_res);
        if (!g_codegen_save_temps) {
            remove(asm_path);
            remove(obj_path);
        }
        return 1;
    }
    cmltn_as_result_free(&asm_res);

    if (!cmltn_as_validate_object(obj_path)) {
        fprintf(stderr, "Native backend: invalid object file produced\n");
        if (!g_codegen_save_temps) {
            remove(asm_path);
            remove(obj_path);
        }
        return 1;
    }

    const CmltnLdTool *ld_tool = cmltn_ld_detect_tool(target_arch, NULL);
    if (!ld_tool) {
        fprintf(stderr, "Native backend: no linker found for target '%s'\n",
                target_arch);
        if (!g_codegen_save_temps) {
            remove(asm_path);
            remove(obj_path);
        }
        return 1;
    }

    const char *libs[] = { "m", "png", "jpeg", "z" };
    CmltnLdResult ld_res;
    const char *inputs[] = { obj_path, rt };
    rc = cmltn_ld_link(ld_tool, inputs, 2, output_filename, true,
                       libs, 4, &ld_res);
    if (rc != 0) {
        fprintf(stderr, "Native backend: linker failed (exit %d)\n",
                ld_res.exit_code);
        if (ld_res.stderr_data)
            fprintf(stderr, "%s", ld_res.stderr_data);
        cmltn_ld_result_free(&ld_res);
        if (!g_codegen_save_temps) {
            remove(asm_path);
            remove(obj_path);
        }
        return 1;
    }
    cmltn_ld_result_free(&ld_res);

    if (!cmltn_ld_validate_output(output_filename)) {
        fprintf(stderr, "Native backend: invalid output file produced\n");
        if (!g_codegen_save_temps) {
            remove(asm_path);
            remove(obj_path);
            remove(output_filename);
        }
        return 1;
    }

    if (!g_codegen_save_temps) {
        remove(asm_path);
        remove(obj_path);
    }
    return 0;
}
