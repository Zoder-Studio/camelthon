#include "../include/native.h"
#include "../include/interpreter.h"
#include "../runtime/graphics_core.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ args */

static const char *need_string(Value *args, size_t argc, size_t i, int line,
                               const char *what) {
    if (i >= argc || args[i].type != VAL_STRING) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s expects a string argument", what);
        runtime_error(line, msg);
        return "";
    }
    return args[i].string_val;
}

static long long need_int(Value *args, size_t argc, size_t i, int line,
                          const char *what) {
    if (i >= argc || args[i].type != VAL_INT) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s expects an integer argument", what);
        runtime_error(line, msg);
        return 0;
    }
    return args[i].int_val;
}

static double need_num(Value *args, size_t argc, size_t i, int line,
                       const char *what) {
    if (i >= argc) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s expects a number argument", what);
        runtime_error(line, msg);
        return 0;
    }
    if (args[i].type == VAL_INT) return (double)args[i].int_val;
    if (args[i].type == VAL_FLOAT) return args[i].float_val;
    char msg[256];
    snprintf(msg, sizeof(msg), "%s expects a number argument", what);
    runtime_error(line, msg);
    return 0;
}

static int get_vec3(Value *args, size_t argc, size_t idx, float out[3]) {
    if (idx >= argc || args[idx].type != VAL_LIST || args[idx].list_val.count < 3)
        return -1;
    out[0] = (float)need_num(args[idx].list_val.items, args[idx].list_val.count, 0, 0, "");
    out[1] = (float)need_num(args[idx].list_val.items, args[idx].list_val.count, 1, 0, "");
    out[2] = (float)need_num(args[idx].list_val.items, args[idx].list_val.count, 2, 0, "");
    return 0;
}

static Value list2(int64_t a, int64_t b) {
    ValueList vl; vl.count = 2; vl.capacity = 2;
    vl.items = malloc(sizeof(Value) * 2);
    if (!vl.items) return value_create_int(-1);
    vl.items[0] = value_create_int(a);
    vl.items[1] = value_create_int(b);
    return value_create_list(vl);
}

static Value list3(int64_t a, int64_t b, int64_t c) {
    ValueList vl; vl.count = 3; vl.capacity = 3;
    vl.items = malloc(sizeof(Value) * 3);
    if (!vl.items) return value_create_int(-1);
    vl.items[0] = value_create_int(a);
    vl.items[1] = value_create_int(b);
    vl.items[2] = value_create_int(c);
    return value_create_list(vl);
}

/* ------------------------------------------------------------------ core */

static Value n_gfx_version(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_string("camelthon-graphics 0.1.0");
}

static Value n_gfx_ffmpeg_available(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_int(gfx_ffmpeg_available() ? 1 : 0);
}

/* ------------------------------------------------------------------ mesh */

static Value n_gfx_mesh_cube_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_mesh_create_cube((float)need_num(args, argc, 0, line, "mesh_cube_create")));
}

static Value n_gfx_mesh_plane_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_mesh_create_plane((float)need_num(args, argc, 0, line, "mesh_plane_create")));
}

static Value n_gfx_mesh_sphere_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)line;
    return value_create_int(gfx_mesh_create_sphere((float)need_num(args, argc, 0, line, "mesh_sphere_create"),
                                                   (int)need_int(args, argc, 1, line, "mesh_sphere_create")));
}

static Value n_gfx_mesh_custom_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)line;
    if (argc < 2 || args[0].type != VAL_LIST || args[1].type != VAL_LIST) {
        runtime_error(line, "mesh_custom_create expects (vertices, indices)");
        return value_create_int(-1);
    }
    ValueList *vpos = &args[0].list_val;
    ValueList *vidx = &args[1].list_val;
    size_t vc = vpos->count;
    float *pos = malloc(sizeof(float) * vc * 3);
    if (!pos) return value_create_int(-1);
    for (size_t i = 0; i < vc; i++) {
        Value *p = &vpos->items[i];
        if (p->type != VAL_LIST || p->list_val.count < 3) { free(pos); runtime_error(line, "bad vertex"); return value_create_int(-1); }
        pos[i*3+0] = (float)need_num(p->list_val.items, p->list_val.count, 0, line, "vertex");
        pos[i*3+1] = (float)need_num(p->list_val.items, p->list_val.count, 1, line, "vertex");
        pos[i*3+2] = (float)need_num(p->list_val.items, p->list_val.count, 2, line, "vertex");
    }
    size_t tc = vidx->count;
    int *idx = malloc(sizeof(int) * tc * 3);
    if (!idx) { free(pos); return value_create_int(-1); }
    for (size_t i = 0; i < tc; i++) {
        Value *t = &vidx->items[i];
        if (t->type != VAL_LIST || t->list_val.count < 3) { free(pos); free(idx); runtime_error(line, "bad index"); return value_create_int(-1); }
        idx[i*3+0] = (int)need_int(t->list_val.items, t->list_val.count, 0, line, "index");
        idx[i*3+1] = (int)need_int(t->list_val.items, t->list_val.count, 1, line, "index");
        idx[i*3+2] = (int)need_int(t->list_val.items, t->list_val.count, 2, line, "index");
    }
    int h = gfx_mesh_create_custom(pos, NULL, NULL, vc, idx, tc);
    free(pos); free(idx);
    return value_create_int(h);
}

static Value n_gfx_mesh_load_obj(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    const char *path = need_string(args, argc, 0, line, "mesh_load_obj");
    return value_create_int(gfx_mesh_load_obj(path));
}

static Value n_gfx_mesh_load_gltf(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    const char *path = need_string(args, argc, 0, line, "mesh_load_gltf");
    return value_create_int(gfx_mesh_load_gltf(path));
}

static Value n_gfx_mesh_set_position(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_position((int)need_int(args, argc, 0, line, "mesh_set_position"),
                          (float)need_num(args, argc, 1, line, "mesh_set_position"),
                          (float)need_num(args, argc, 2, line, "mesh_set_position"),
                          (float)need_num(args, argc, 3, line, "mesh_set_position"));
    return value_create_null();
}

static Value n_gfx_mesh_set_rotation(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_rotation((int)need_int(args, argc, 0, line, "mesh_set_rotation"),
                          (float)need_num(args, argc, 1, line, "mesh_set_rotation"),
                          (float)need_num(args, argc, 2, line, "mesh_set_rotation"),
                          (float)need_num(args, argc, 3, line, "mesh_set_rotation"));
    return value_create_null();
}

static Value n_gfx_mesh_set_scale(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_scale((int)need_int(args, argc, 0, line, "mesh_set_scale"),
                       (float)need_num(args, argc, 1, line, "mesh_set_scale"),
                       (float)need_num(args, argc, 2, line, "mesh_set_scale"),
                       (float)need_num(args, argc, 3, line, "mesh_set_scale"));
    return value_create_null();
}

static Value n_gfx_mesh_set_material(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_material((int)need_int(args, argc, 0, line, "mesh_set_material"),
                          (int)need_int(args, argc, 1, line, "mesh_set_material"));
    return value_create_null();
}

static Value n_gfx_mesh_set_animation(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_animation((int)need_int(args, argc, 0, line, "mesh_set_animation"),
                           (int)need_int(args, argc, 1, line, "mesh_set_animation"));
    return value_create_null();
}

static Value n_gfx_mesh_set_culling(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_culling((int)need_int(args, argc, 0, line, "mesh_set_culling"),
                         need_int(args, argc, 1, line, "mesh_set_culling") != 0);
    return value_create_null();
}

static Value n_gfx_mesh_set_lighting(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_mesh_set_lighting((int)need_int(args, argc, 0, line, "mesh_set_lighting"),
                          need_int(args, argc, 1, line, "mesh_set_lighting") != 0);
    return value_create_null();
}

static Value n_gfx_mesh_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "mesh_destroy"));
    return value_create_null();
}

static Value n_gfx_mesh_vertex_count(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxMesh *m = gfx_get((int)need_int(args, argc, 0, line, "mesh_vertex_count"), GFX_OBJ_MESH);
    return value_create_int(m ? (int64_t)m->vert_count : 0);
}

static Value n_gfx_mesh_triangle_count(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxMesh *m = gfx_get((int)need_int(args, argc, 0, line, "mesh_triangle_count"), GFX_OBJ_MESH);
    return value_create_int(m ? (int64_t)m->tri_count : 0);
}

/* ------------------------------------------------------------------ camera */

static Value n_gfx_camera_perspective(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_camera_create_perspective((float)need_num(args, argc, 0, line, "camera_perspective"),
                                                          (float)need_num(args, argc, 1, line, "camera_perspective"),
                                                          (float)need_num(args, argc, 2, line, "camera_perspective")));
}

static Value n_gfx_camera_orthographic(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_camera_create_orthographic((float)need_num(args, argc, 0, line, "camera_orthographic"),
                                                           (float)need_num(args, argc, 1, line, "camera_orthographic"),
                                                           (float)need_num(args, argc, 2, line, "camera_orthographic")));
}

static Value n_gfx_camera_set_position(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_camera_set_position((int)need_int(args, argc, 0, line, "camera_set_position"),
                            (float)need_num(args, argc, 1, line, "camera_set_position"),
                            (float)need_num(args, argc, 2, line, "camera_set_position"),
                            (float)need_num(args, argc, 3, line, "camera_set_position"));
    return value_create_null();
}

static Value n_gfx_camera_set_rotation(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_camera_set_rotation((int)need_int(args, argc, 0, line, "camera_set_rotation"),
                            (float)need_num(args, argc, 1, line, "camera_set_rotation"),
                            (float)need_num(args, argc, 2, line, "camera_set_rotation"),
                            (float)need_num(args, argc, 3, line, "camera_set_rotation"));
    return value_create_null();
}

static Value n_gfx_camera_look_at(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_camera_look_at((int)need_int(args, argc, 0, line, "camera_look_at"),
                       (float)need_num(args, argc, 1, line, "camera_look_at"),
                       (float)need_num(args, argc, 2, line, "camera_look_at"),
                       (float)need_num(args, argc, 3, line, "camera_look_at"),
                       (float)need_num(args, argc, 4, line, "camera_look_at"),
                       (float)need_num(args, argc, 5, line, "camera_look_at"),
                       (float)need_num(args, argc, 6, line, "camera_look_at"));
    return value_create_null();
}

static Value n_gfx_camera_set_fov(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_camera_set_fov((int)need_int(args, argc, 0, line, "camera_set_fov"),
                       (float)need_num(args, argc, 1, line, "camera_set_fov"));
    return value_create_null();
}

static Value n_gfx_camera_set_clip(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_camera_set_clip((int)need_int(args, argc, 0, line, "camera_set_clip"),
                        (float)need_num(args, argc, 1, line, "camera_set_clip"),
                        (float)need_num(args, argc, 2, line, "camera_set_clip"));
    return value_create_null();
}

static Value n_gfx_camera_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "camera_destroy"));
    return value_create_null();
}

/* ------------------------------------------------------------------ scene */

static Value n_gfx_scene_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_int(gfx_scene_create());
}

static Value n_gfx_scene_add_mesh(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_scene_add_mesh((int)need_int(args, argc, 0, line, "scene_add_mesh"),
                       (int)need_int(args, argc, 1, line, "scene_add_mesh"));
    return value_create_null();
}

static Value n_gfx_scene_add_camera(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_scene_add_camera((int)need_int(args, argc, 0, line, "scene_add_camera"),
                         (int)need_int(args, argc, 1, line, "scene_add_camera"));
    return value_create_null();
}

static Value n_gfx_scene_add_light(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_scene_add_light((int)need_int(args, argc, 0, line, "scene_add_light"),
                        (int)need_int(args, argc, 1, line, "scene_add_light"));
    return value_create_null();
}

static Value n_gfx_scene_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "scene_destroy"));
    return value_create_null();
}

static Value n_gfx_scene_set_ambient(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    gfx_scene_set_ambient((int)need_int(args, argc, 0, line, "scene_set_ambient"),
                          (float)need_num(args, argc, 1, line, "scene_set_ambient"),
                          (float)need_num(args, argc, 2, line, "scene_set_ambient"),
                          (float)need_num(args, argc, 3, line, "scene_set_ambient"),
                          (float)need_num(args, argc, 4, line, "scene_set_ambient"));
    return value_create_null();
}

/* ------------------------------------------------------------------ material */

static Value n_gfx_material_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_material_create((float)need_num(args, argc, 0, line, "material_create"),
                                                (float)need_num(args, argc, 1, line, "material_create"),
                                                (float)need_num(args, argc, 2, line, "material_create"),
                                                (float)need_num(args, argc, 3, line, "material_create"),
                                                (float)need_num(args, argc, 4, line, "material_create"),
                                                (float)need_num(args, argc, 5, line, "material_create"),
                                                (float)need_num(args, argc, 6, line, "material_create")));
}

static Value n_gfx_material_set_texture(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_material_set_texture((int)need_int(args, argc, 0, line, "material_set_texture"),
                             (int)need_int(args, argc, 1, line, "material_set_texture"));
    return value_create_null();
}

static Value n_gfx_material_set_uv_scale(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_material_set_uv_scale((int)need_int(args, argc, 0, line, "material_set_uv_scale"),
                              (float)need_num(args, argc, 1, line, "material_set_uv_scale"));
    return value_create_null();
}

static Value n_gfx_material_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "material_destroy"));
    return value_create_null();
}

/* ------------------------------------------------------------------ texture */

static Value n_gfx_texture_solid(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_texture_solid((float)need_num(args, argc, 0, line, "texture_solid"),
                                              (float)need_num(args, argc, 1, line, "texture_solid"),
                                              (float)need_num(args, argc, 2, line, "texture_solid")));
}

static Value n_gfx_texture_checker(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_texture_checker((float)need_num(args, argc, 0, line, "texture_checker"),
                                                (float)need_num(args, argc, 1, line, "texture_checker"),
                                                (float)need_num(args, argc, 2, line, "texture_checker"),
                                                (float)need_num(args, argc, 3, line, "texture_checker"),
                                                (float)need_num(args, argc, 4, line, "texture_checker"),
                                                (float)need_num(args, argc, 5, line, "texture_checker"),
                                                (float)need_num(args, argc, 6, line, "texture_checker")));
}

static Value n_gfx_texture_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "texture_destroy"));
    return value_create_null();
}

static Value n_gfx_texture_load_png(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    const char *path = need_string(args, argc, 0, line, "texture_load_png");
    return value_create_int(gfx_texture_load_png(path));
}

static Value n_gfx_texture_load_jpeg(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    const char *path = need_string(args, argc, 0, line, "texture_load_jpeg");
    return value_create_int(gfx_texture_load_jpeg(path));
}

static Value n_gfx_texture_set_filter(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_texture_set_filter((int)need_int(args, argc, 0, line, "texture_set_filter"),
                           need_int(args, argc, 1, line, "texture_set_filter"));
    return value_create_null();
}

static Value n_gfx_texture_set_wrap(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_texture_set_wrap((int)need_int(args, argc, 0, line, "texture_set_wrap"),
                         need_int(args, argc, 1, line, "texture_set_wrap"),
                         need_int(args, argc, 2, line, "texture_set_wrap"));
    return value_create_null();
}

/* ------------------------------------------------------------------ lighting */

static Value n_gfx_light_ambient(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_light_ambient((float)need_num(args, argc, 0, line, "light_ambient"),
                                              (float)need_num(args, argc, 1, line, "light_ambient"),
                                              (float)need_num(args, argc, 2, line, "light_ambient"),
                                              (float)need_num(args, argc, 3, line, "light_ambient")));
}

static Value n_gfx_light_directional(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_light_directional((float)need_num(args, argc, 0, line, "light_directional"),
                                                  (float)need_num(args, argc, 1, line, "light_directional"),
                                                  (float)need_num(args, argc, 2, line, "light_directional"),
                                                  (float)need_num(args, argc, 3, line, "light_directional"),
                                                  (float)need_num(args, argc, 4, line, "light_directional"),
                                                  (float)need_num(args, argc, 5, line, "light_directional"),
                                                  (float)need_num(args, argc, 6, line, "light_directional")));
}

static Value n_gfx_light_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "light_destroy"));
    return value_create_null();
}

static Value n_gfx_light_point(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_light_point((float)need_num(args, argc, 0, line, "light_point"),
                                            (float)need_num(args, argc, 1, line, "light_point"),
                                            (float)need_num(args, argc, 2, line, "light_point"),
                                            (float)need_num(args, argc, 3, line, "light_point"),
                                            (float)need_num(args, argc, 4, line, "light_point"),
                                            (float)need_num(args, argc, 5, line, "light_point"),
                                            (float)need_num(args, argc, 6, line, "light_point")));
}

static Value n_gfx_light_spot(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_light_spot((float)need_num(args, argc, 0, line, "light_spot"),
                                           (float)need_num(args, argc, 1, line, "light_spot"),
                                           (float)need_num(args, argc, 2, line, "light_spot"),
                                           (float)need_num(args, argc, 3, line, "light_spot"),
                                           (float)need_num(args, argc, 4, line, "light_spot"),
                                           (float)need_num(args, argc, 5, line, "light_spot"),
                                           (float)need_num(args, argc, 6, line, "light_spot"),
                                           (float)need_num(args, argc, 7, line, "light_spot"),
                                           (float)need_num(args, argc, 8, line, "light_spot"),
                                           (float)need_num(args, argc, 9, line, "light_spot")));
}

/* ------------------------------------------------------------------ framebuffer */

static Value n_gfx_fb_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_int(gfx_fb_create((int)need_int(args, argc, 0, line, "fb_create"),
                                          (int)need_int(args, argc, 1, line, "fb_create")));
}

static Value n_gfx_fb_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "fb_destroy"));
    return value_create_null();
}

static Value n_gfx_fb_width(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "fb_width"), GFX_OBJ_FRAMEBUFFER);
    return value_create_int(f ? (int64_t)f->width : 0);
}

static Value n_gfx_fb_height(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "fb_height"), GFX_OBJ_FRAMEBUFFER);
    return value_create_int(f ? (int64_t)f->height : 0);
}

static Value n_gfx_fb_checksum(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "fb_checksum"), GFX_OBJ_FRAMEBUFFER);
    return value_create_int(f ? (int64_t)gfx_fb_checksum(f) : 0);
}

static Value n_gfx_fb_non_background(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "fb_non_background"), GFX_OBJ_FRAMEBUFFER);
    if (!f) return value_create_int(0);
    return value_create_int(gfx_fb_non_background(f,
        (unsigned char)need_int(args, argc, 1, line, "fb_non_background"),
        (unsigned char)need_int(args, argc, 2, line, "fb_non_background"),
        (unsigned char)need_int(args, argc, 3, line, "fb_non_background")));
}

static Value n_gfx_fb_get_pixel(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "fb_get_pixel"), GFX_OBJ_FRAMEBUFFER);
    unsigned char px[3] = {0,0,0};
    if (f) gfx_fb_get_pixel(f, (int)need_int(args, argc, 1, line, "fb_get_pixel"),
                            (int)need_int(args, argc, 2, line, "fb_get_pixel"), px);
    return value_create_int((int64_t)((px[0] << 16) | (px[1] << 8) | px[2]));
}

/* ------------------------------------------------------------------ renderer */

static Value n_gfx_render(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxScene *s = gfx_get((int)need_int(args, argc, 0, line, "render"), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)need_int(args, argc, 1, line, "render"), GFX_OBJ_CAMERA);
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 2, line, "render"), GFX_OBJ_FRAMEBUFFER);
    if (!s || !c || !f) return list2(-1, -1);
    int drawn = gfx_render(s, c, f, 0.0f);
    return list2(drawn, 0);
}

static Value n_gfx_render_at(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)line;
    GfxScene *s = gfx_get((int)need_int(args, argc, 0, line, "render_at"), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)need_int(args, argc, 1, line, "render_at"), GFX_OBJ_CAMERA);
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 2, line, "render_at"), GFX_OBJ_FRAMEBUFFER);
    if (!s || !c || !f) return value_create_null();
    int drawn = gfx_render(s, c, f, (float)need_num(args, argc, 3, line, "render_at"));
    return list2(drawn, 0);
}

static Value n_gfx_render_ppm(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    GfxScene *s = gfx_get((int)need_int(args, argc, 0, line, "render_ppm"), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)need_int(args, argc, 1, line, "render_ppm"), GFX_OBJ_CAMERA);
    const char *path = need_string(args, argc, 2, line, "render_ppm");
    int w = (int)need_int(args, argc, 3, line, "render_ppm");
    int h = (int)need_int(args, argc, 4, line, "render_ppm");
    if (!s || !c) return value_create_int(0);
    GfxFramebuffer fb;
    fb.width = w; fb.height = h;
    size_t npix = (size_t)w * (size_t)h;
    fb.rgb = malloc(npix * 3); fb.depth = malloc(sizeof(float) * npix);
    if (!fb.rgb || !fb.depth) { free(fb.rgb); free(fb.depth); return value_create_int(0); }
    gfx_fb_clear(&fb, GFX_BG_R, GFX_BG_G, GFX_BG_B);
    int rc = gfx_render(s, c, &fb, 0.0f);
    int ok = (rc >= 0) ? gfx_image_write_ppm(&fb, path) : -1;
    free(fb.rgb); free(fb.depth);
    return value_create_int(ok >= 0 ? 1 : 0);
}

static Value n_gfx_render_png(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    GfxScene *s = gfx_get((int)need_int(args, argc, 0, line, "render_png"), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)need_int(args, argc, 1, line, "render_png"), GFX_OBJ_CAMERA);
    const char *path = need_string(args, argc, 2, line, "render_png");
    int w = (int)need_int(args, argc, 3, line, "render_png");
    int h = (int)need_int(args, argc, 4, line, "render_png");
    if (!s || !c) return value_create_int(0);
    GfxFramebuffer fb;
    fb.width = w; fb.height = h;
    size_t npix = (size_t)w * (size_t)h;
    fb.rgb = malloc(npix * 3); fb.depth = malloc(sizeof(float) * npix);
    if (!fb.rgb || !fb.depth) { free(fb.rgb); free(fb.depth); return value_create_int(0); }
    gfx_fb_clear(&fb, GFX_BG_R, GFX_BG_G, GFX_BG_B);
    int rc = gfx_render(s, c, &fb, 0.0f);
    int ok = (rc >= 0) ? gfx_image_write_png(&fb, path) : -1;
    free(fb.rgb); free(fb.depth);
    return value_create_int(ok >= 0 ? 1 : 0);
}

/* ------------------------------------------------------------------ animation */

static Value n_gfx_animation_create(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_int(gfx_animation_create());
}

static Value n_gfx_animation_kf_position(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_animation_kf_position((int)need_int(args, argc, 0, line, "animation_kf_position"),
                              (float)need_num(args, argc, 1, line, "animation_kf_position"),
                              (float)need_num(args, argc, 2, line, "animation_kf_position"),
                              (float)need_num(args, argc, 3, line, "animation_kf_position"),
                              (float)need_num(args, argc, 4, line, "animation_kf_position"));
    return value_create_null();
}

static Value n_gfx_animation_kf_rotation(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_animation_kf_rotation((int)need_int(args, argc, 0, line, "animation_kf_rotation"),
                              (float)need_num(args, argc, 1, line, "animation_kf_rotation"),
                              (float)need_num(args, argc, 2, line, "animation_kf_rotation"),
                              (float)need_num(args, argc, 3, line, "animation_kf_rotation"),
                              (float)need_num(args, argc, 4, line, "animation_kf_rotation"));
    return value_create_null();
}

static Value n_gfx_animation_kf_scale(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_animation_kf_scale((int)need_int(args, argc, 0, line, "animation_kf_scale"),
                           (float)need_num(args, argc, 1, line, "animation_kf_scale"),
                           (float)need_num(args, argc, 2, line, "animation_kf_scale"),
                           (float)need_num(args, argc, 3, line, "animation_kf_scale"),
                           (float)need_num(args, argc, 4, line, "animation_kf_scale"));
    return value_create_null();
}

static Value n_gfx_animation_set_interpolation(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_animation_set_interpolation((int)need_int(args, argc, 0, line, "animation_set_interpolation"),
                                    need_int(args, argc, 1, line, "animation_set_interpolation") != 0);
    return value_create_null();
}

static Value n_gfx_animation_duration(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    return value_create_float(gfx_animation_duration((int)need_int(args, argc, 0, line, "animation_duration")));
}

static Value n_gfx_animation_destroy(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    gfx_free_handle((int)need_int(args, argc, 0, line, "animation_destroy"));
    return value_create_null();
}

/* ------------------------------------------------------------------ image */

static Value n_gfx_image_write_ppm(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "image_write_ppm"), GFX_OBJ_FRAMEBUFFER);
    const char *path = need_string(args, argc, 1, line, "image_write_ppm");
    if (!f) return value_create_int(0);
    return value_create_int(gfx_image_write_ppm(f, path) >= 0 ? 1 : 0);
}

static Value n_gfx_image_write_png(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxFramebuffer *f = gfx_get((int)need_int(args, argc, 0, line, "image_write_png"), GFX_OBJ_FRAMEBUFFER);
    const char *path = need_string(args, argc, 1, line, "image_write_png");
    if (!f) return value_create_int(0);
    return value_create_int(gfx_image_write_png(f, path) >= 0 ? 1 : 0);
}

/* ------------------------------------------------------------------ video */

static Value n_gfx_video_export(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)argc; (void)line;
    GfxScene *s = gfx_get((int)need_int(args, argc, 0, line, "video_export"), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)need_int(args, argc, 1, line, "video_export"), GFX_OBJ_CAMERA);
    const char *path = need_string(args, argc, 2, line, "video_export");
    int w = (int)need_int(args, argc, 3, line, "video_export");
    int h = (int)need_int(args, argc, 4, line, "video_export");
    int fps = (int)need_int(args, argc, 5, line, "video_export");
    float duration = (float)need_num(args, argc, 6, line, "video_export");
    if (!s || !c) return value_create_null();
    int rc = gfx_video_export(s, c, path, w, h, fps, duration);
    int frames = (int)(duration * (float)fps + 0.5f);
    if (frames < 1) frames = 1;
    return list3(rc >= 0 ? 1 : 0, frames, rc >= 0 ? (int64_t)rc : 0);
}

/* ------------------------------------------------------------------ misc */

static Value n_gfx_last_error(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_string(gfx_last_error());
}

void graphics_register_natives(Environment *env) {
    env_define_native(env, "__gfx_version", n_gfx_version);
    env_define_native(env, "__gfx_ffmpeg_available", n_gfx_ffmpeg_available);
    env_define_native(env, "__gfx_mesh_cube_create", n_gfx_mesh_cube_create);
    env_define_native(env, "__gfx_mesh_plane_create", n_gfx_mesh_plane_create);
    env_define_native(env, "__gfx_mesh_sphere_create", n_gfx_mesh_sphere_create);
    env_define_native(env, "__gfx_mesh_custom_create", n_gfx_mesh_custom_create);
    env_define_native(env, "__gfx_mesh_load_obj", n_gfx_mesh_load_obj);
    env_define_native(env, "__gfx_mesh_load_gltf", n_gfx_mesh_load_gltf);
    env_define_native(env, "__gfx_mesh_set_position", n_gfx_mesh_set_position);
    env_define_native(env, "__gfx_mesh_set_rotation", n_gfx_mesh_set_rotation);
    env_define_native(env, "__gfx_mesh_set_scale", n_gfx_mesh_set_scale);
    env_define_native(env, "__gfx_mesh_set_material", n_gfx_mesh_set_material);
    env_define_native(env, "__gfx_mesh_set_animation", n_gfx_mesh_set_animation);
    env_define_native(env, "__gfx_mesh_set_culling", n_gfx_mesh_set_culling);
    env_define_native(env, "__gfx_mesh_set_lighting", n_gfx_mesh_set_lighting);
    env_define_native(env, "__gfx_mesh_destroy", n_gfx_mesh_destroy);
    env_define_native(env, "__gfx_mesh_vertex_count", n_gfx_mesh_vertex_count);
    env_define_native(env, "__gfx_mesh_triangle_count", n_gfx_mesh_triangle_count);
    env_define_native(env, "__gfx_camera_perspective", n_gfx_camera_perspective);
    env_define_native(env, "__gfx_camera_orthographic", n_gfx_camera_orthographic);
    env_define_native(env, "__gfx_camera_set_position", n_gfx_camera_set_position);
    env_define_native(env, "__gfx_camera_set_rotation", n_gfx_camera_set_rotation);
    env_define_native(env, "__gfx_camera_look_at", n_gfx_camera_look_at);
    env_define_native(env, "__gfx_camera_set_fov", n_gfx_camera_set_fov);
    env_define_native(env, "__gfx_camera_set_clip", n_gfx_camera_set_clip);
    env_define_native(env, "__gfx_camera_destroy", n_gfx_camera_destroy);
    env_define_native(env, "__gfx_scene_create", n_gfx_scene_create);
    env_define_native(env, "__gfx_scene_add_mesh", n_gfx_scene_add_mesh);
    env_define_native(env, "__gfx_scene_add_camera", n_gfx_scene_add_camera);
    env_define_native(env, "__gfx_scene_add_light", n_gfx_scene_add_light);
    env_define_native(env, "__gfx_scene_destroy", n_gfx_scene_destroy);
    env_define_native(env, "__gfx_scene_set_ambient", n_gfx_scene_set_ambient);
    env_define_native(env, "__gfx_material_create", n_gfx_material_create);
    env_define_native(env, "__gfx_material_set_texture", n_gfx_material_set_texture);
    env_define_native(env, "__gfx_material_set_uv_scale", n_gfx_material_set_uv_scale);
    env_define_native(env, "__gfx_material_destroy", n_gfx_material_destroy);
    env_define_native(env, "__gfx_texture_solid", n_gfx_texture_solid);
    env_define_native(env, "__gfx_texture_checker", n_gfx_texture_checker);
    env_define_native(env, "__gfx_texture_destroy", n_gfx_texture_destroy);
    env_define_native(env, "__gfx_texture_load_png", n_gfx_texture_load_png);
    env_define_native(env, "__gfx_texture_load_jpeg", n_gfx_texture_load_jpeg);
    env_define_native(env, "__gfx_texture_set_filter", n_gfx_texture_set_filter);
    env_define_native(env, "__gfx_texture_set_wrap", n_gfx_texture_set_wrap);
    env_define_native(env, "__gfx_light_ambient", n_gfx_light_ambient);
    env_define_native(env, "__gfx_light_directional", n_gfx_light_directional);
    env_define_native(env, "__gfx_light_point", n_gfx_light_point);
    env_define_native(env, "__gfx_light_spot", n_gfx_light_spot);
    env_define_native(env, "__gfx_light_destroy", n_gfx_light_destroy);
    env_define_native(env, "__gfx_fb_create", n_gfx_fb_create);
    env_define_native(env, "__gfx_fb_destroy", n_gfx_fb_destroy);
    env_define_native(env, "__gfx_fb_width", n_gfx_fb_width);
    env_define_native(env, "__gfx_fb_height", n_gfx_fb_height);
    env_define_native(env, "__gfx_fb_checksum", n_gfx_fb_checksum);
    env_define_native(env, "__gfx_fb_non_background", n_gfx_fb_non_background);
    env_define_native(env, "__gfx_fb_get_pixel", n_gfx_fb_get_pixel);
    env_define_native(env, "__gfx_render", n_gfx_render);
    env_define_native(env, "__gfx_render_at", n_gfx_render_at);
    env_define_native(env, "__gfx_render_ppm", n_gfx_render_ppm);
    env_define_native(env, "__gfx_render_png", n_gfx_render_png);
    env_define_native(env, "__gfx_animation_create", n_gfx_animation_create);
    env_define_native(env, "__gfx_animation_kf_position", n_gfx_animation_kf_position);
    env_define_native(env, "__gfx_animation_kf_rotation", n_gfx_animation_kf_rotation);
    env_define_native(env, "__gfx_animation_kf_scale", n_gfx_animation_kf_scale);
    env_define_native(env, "__gfx_animation_set_interpolation", n_gfx_animation_set_interpolation);
    env_define_native(env, "__gfx_animation_duration", n_gfx_animation_duration);
    env_define_native(env, "__gfx_animation_destroy", n_gfx_animation_destroy);
    env_define_native(env, "__gfx_image_write_ppm", n_gfx_image_write_ppm);
    env_define_native(env, "__gfx_image_write_png", n_gfx_image_write_png);
    env_define_native(env, "__gfx_video_export", n_gfx_video_export);
    env_define_native(env, "__gfx_last_error", n_gfx_last_error);
}
