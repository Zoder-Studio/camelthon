#define _GNU_SOURCE
#include "graphics_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <dirent.h>
#include <png.h>
#include <jpeglib.h>
#include "json_core.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define GFX_DEFAULT_NEAR 0.1f
#define GFX_DEFAULT_FAR 100.0f
#define GFX_BG_R 16u
#define GFX_BG_G 20u
#define GFX_BG_B 24u

/* --------------------------------------------------------------- errors */

static char gfx_err_msg[512] = "";

const char *gfx_last_error(void) {
    return gfx_err_msg[0] ? gfx_err_msg : "";
}

static void gfx_set_err(const char *msg) {
    snprintf(gfx_err_msg, sizeof(gfx_err_msg), "%s", msg);
}

/* --------------------------------------------------------------- handles */

typedef struct {
    GfxObjType type;
    void *ptr;
    int alive;
} GfxSlot;

static GfxSlot *g_slots = NULL;
static size_t g_count = 0;
static size_t g_cap = 0;

static int slot_grow(void) {
    if (g_count + 1 > g_cap) {
        size_t nc = g_cap ? g_cap * 2 : 64;
        GfxSlot *ns = realloc(g_slots, sizeof(GfxSlot) * nc);
        if (!ns) return -1;
        g_slots = ns;
        g_cap = nc;
    }
    return 0;
}

int gfx_alloc(GfxObjType type, void *ptr) {
    if (!ptr) return -1;
    if (slot_grow() != 0) return -1;
    size_t i = g_count++;
    g_slots[i].type = type;
    g_slots[i].ptr = ptr;
    g_slots[i].alive = 1;
    return (int)(i + 1);
}

void *gfx_get(int handle, GfxObjType type) {
    if (handle < 1 || (size_t)(handle - 1) >= g_count) return NULL;
    GfxSlot *s = &g_slots[handle - 1];
    if (!s->alive || s->type != type) return NULL;
    return s->ptr;
}

void gfx_free_handle(int handle) {
    if (handle < 1 || (size_t)(handle - 1) >= g_count) return;
    GfxSlot *s = &g_slots[handle - 1];
    if (!s->alive) return;
    s->alive = 0;
    free(s->ptr);
    s->ptr = NULL;
}

static void free_all_handles(void) {
    for (size_t i = 0; i < g_count; i++) {
        if (g_slots[i].alive) free(g_slots[i].ptr);
    }
    free(g_slots);
    g_slots = NULL;
    g_count = 0;
    g_cap = 0;
}

/* --------------------------------------------------------------- math */

void gfx_vec3_set(GfxVec3 *v, float x, float y, float z) {
    v->x = x; v->y = y; v->z = z;
}

void gfx_vec3_add(GfxVec3 *dst, const GfxVec3 *a, const GfxVec3 *b) {
    dst->x = a->x + b->x; dst->y = a->y + b->y; dst->z = a->z + b->z;
}

void gfx_vec3_sub(GfxVec3 *dst, const GfxVec3 *a, const GfxVec3 *b) {
    dst->x = a->x - b->x; dst->y = a->y - b->y; dst->z = a->z - b->z;
}

float gfx_vec3_dot(const GfxVec3 *a, const GfxVec3 *b) {
    return a->x * b->x + a->y * b->y + a->z * b->z;
}

void gfx_vec3_cross(GfxVec3 *dst, const GfxVec3 *a, const GfxVec3 *b) {
    dst->x = a->y * b->z - a->z * b->y;
    dst->y = a->z * b->x - a->x * b->z;
    dst->z = a->x * b->y - a->y * b->x;
}

float gfx_vec3_len(const GfxVec3 *v) {
    return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
}

void gfx_vec3_norm(GfxVec3 *dst, const GfxVec3 *v) {
    float l = gfx_vec3_len(v);
    if (l > 0.0f) { dst->x = v->x / l; dst->y = v->y / l; dst->z = v->z / l; }
    else { dst->x = 0.0f; dst->y = 0.0f; dst->z = 1.0f; }
}

void gfx_mat4_identity(GfxMat4 *m) {
    memset(m->m, 0, sizeof(m->m));
    m->m[0] = 1.0f; m->m[5] = 1.0f; m->m[10] = 1.0f; m->m[15] = 1.0f;
}

void gfx_mat4_translate(GfxMat4 *m, float x, float y, float z) {
    GfxMat4 t; gfx_mat4_identity(&t);
    t.m[12] = x; t.m[13] = y; t.m[14] = z;
    gfx_mat4_mul(m, m, &t);
}

void gfx_mat4_rotate_x(GfxMat4 *m, float deg) {
    float r = deg * (float)M_PI / 180.0f;
    float c = cosf(r), s = sinf(r);
    GfxMat4 t; gfx_mat4_identity(&t);
    t.m[5] = c; t.m[6] = -s; t.m[9] = s; t.m[10] = c;
    gfx_mat4_mul(m, m, &t);
}

void gfx_mat4_rotate_y(GfxMat4 *m, float deg) {
    float r = deg * (float)M_PI / 180.0f;
    float c = cosf(r), s = sinf(r);
    GfxMat4 t; gfx_mat4_identity(&t);
    t.m[0] = c; t.m[2] = s; t.m[8] = -s; t.m[10] = c;
    gfx_mat4_mul(m, m, &t);
}

void gfx_mat4_rotate_z(GfxMat4 *m, float deg) {
    float r = deg * (float)M_PI / 180.0f;
    float c = cosf(r), s = sinf(r);
    GfxMat4 t; gfx_mat4_identity(&t);
    t.m[0] = c; t.m[1] = -s; t.m[4] = s; t.m[5] = c;
    gfx_mat4_mul(m, m, &t);
}

void gfx_mat4_scale(GfxMat4 *m, float x, float y, float z) {
    GfxMat4 t; gfx_mat4_identity(&t);
    t.m[0] = x; t.m[5] = y; t.m[10] = z;
    gfx_mat4_mul(m, m, &t);
}

void gfx_mat4_mul(GfxMat4 *dst, const GfxMat4 *a, const GfxMat4 *b) {
    GfxMat4 r;
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            float s = 0.0f;
            for (int k = 0; k < 4; k++)
                s += a->m[row * 4 + k] * b->m[k * 4 + col];
            r.m[row * 4 + col] = s;
        }
    }
    *dst = r;
}

void gfx_mat4_transform_vec3(GfxVec3 *dst, const GfxMat4 *m, const GfxVec3 *v) {
    float x = m->m[0] * v->x + m->m[4] * v->y + m->m[8] * v->z + m->m[12];
    float y = m->m[1] * v->x + m->m[5] * v->y + m->m[9] * v->z + m->m[13];
    float z = m->m[2] * v->x + m->m[6] * v->y + m->m[10] * v->z + m->m[14];
    float w = m->m[3] * v->x + m->m[7] * v->y + m->m[11] * v->z + m->m[15];
    if (w != 0.0f) { w = 1.0f / w; x *= w; y *= w; z *= w; }
    dst->x = x; dst->y = y; dst->z = z;
}

void gfx_mat4_transform_vec3_no_translation(GfxVec3 *dst,
                                            const GfxMat4 *m,
                                            const GfxVec3 *v) {
    float x = m->m[0] * v->x + m->m[4] * v->y + m->m[8] * v->z;
    float y = m->m[1] * v->x + m->m[5] * v->y + m->m[9] * v->z;
    float z = m->m[2] * v->x + m->m[6] * v->y + m->m[10] * v->z;
    dst->x = x; dst->y = y; dst->z = z;
}

int gfx_mat4_inverse3(const GfxMat4 *m, GfxMat4 *inv) {
    /* Invert upper-left 3x3 via cofactors. */
    float a = m->m[0], b = m->m[1], c = m->m[2];
    float d = m->m[4], e = m->m[5], f = m->m[6];
    float g = m->m[8],  h = m->m[9],  i = m->m[10];
    float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (fabsf(det) < 1e-6f) return -1;
    float id = 1.0f / det;
    GfxMat4 r;
    r.m[0] = (e * i - f * h) * id;
    r.m[1] = (c * h - b * i) * id;
    r.m[2] = (b * f - c * e) * id;
    r.m[4] = (f * g - d * i) * id;
    r.m[5] = (a * i - c * g) * id;
    r.m[6] = (c * d - a * f) * id;
    r.m[8] = (d * h - e * g) * id;
    r.m[9] = (b * g - a * h) * id;
    r.m[10] = (a * e - b * d) * id;
    /* clear translation column for the 3x3 inverse block */
    r.m[12] = 0.0f; r.m[13] = 0.0f; r.m[14] = 0.0f; r.m[15] = 1.0f;
    r.m[3] = 0.0f; r.m[7] = 0.0f; r.m[11] = 0.0f;
    *inv = r;
    return 0;
}

void gfx_mat4_perspective(GfxMat4 *m, float fov_deg, float aspect,
                          float near, float far) {
    if (near <= 0.0f || far <= near || aspect <= 0.0f) {
        gfx_mat4_identity(m);
        return;
    }
    float f = 1.0f / tanf(fov_deg * 0.5f * (float)M_PI / 180.0f);
    memset(m->m, 0, sizeof(m->m));
    m->m[0] = f / aspect;
    m->m[5] = f;
    m->m[10] = (far + near) / (near - far);
    m->m[11] = -1.0f;
    m->m[14] = (2.0f * far * near) / (near - far);
}

void gfx_mat4_orthographic(GfxMat4 *m, float size, float aspect,
                           float near, float far) {
    if (near >= far || size <= 0.0f || aspect <= 0.0f) {
        gfx_mat4_identity(m);
        return;
    }
    float half = size * 0.5f;
    float left = -half * aspect, right = half * aspect;
    float top = half, bottom = -half;
    memset(m->m, 0, sizeof(m->m));
    m->m[0] = 2.0f / (right - left);
    m->m[5] = 2.0f / (top - bottom);
    m->m[10] = -2.0f / (far - near);
    m->m[12] = -(right + left) / (right - left);
    m->m[13] = -(top + bottom) / (top - bottom);
    m->m[14] = -(far + near) / (far - near);
    m->m[15] = 1.0f;
}

void gfx_mat4_look_at(GfxMat4 *m,
                      const GfxVec3 *eye, const GfxVec3 *center,
                      const GfxVec3 *up) {
    GfxVec3 f; gfx_vec3_sub(&f, center, eye);
    gfx_vec3_norm(&f, &f);
    GfxVec3 u; gfx_vec3_norm(&u, up);
    GfxVec3 s; gfx_vec3_cross(&s, &f, &u);
    gfx_vec3_norm(&s, &s);
    gfx_vec3_cross(&u, &s, &f);
    GfxMat4 r; gfx_mat4_identity(&r);
    r.m[0] = s.x; r.m[4] = u.x; r.m[8] = -f.x;
    r.m[1] = s.y; r.m[5] = u.y; r.m[9] = -f.y;
    r.m[2] = s.z; r.m[6] = u.z; r.m[10] = -f.z;
    GfxMat4 t; gfx_mat4_identity(&t);
    gfx_mat4_translate(&t, -eye->x, -eye->y, -eye->z);
    gfx_mat4_mul(m, &r, &t);
}

/* --------------------------------------------------------------- mesh */

static void mesh_compute_face_normal(const GfxVertex *a, const GfxVertex *b,
                                     const GfxVertex *c, GfxVec3 *out) {
    GfxVec3 ab, ac, n;
    gfx_vec3_sub(&ab, &(GfxVec3){b->x, b->y, b->z},
                 &(GfxVec3){a->x, a->y, a->z});
    gfx_vec3_sub(&ac, &(GfxVec3){c->x, c->y, c->z},
                 &(GfxVec3){a->x, a->y, a->z});
    gfx_vec3_cross(&n, &ab, &ac);
    gfx_vec3_norm(out, &n);
}

static int mesh_cmp_vert(const void *pa, const void *pb) {
    const GfxVertex *a = pa, *b = pb;
    if (a->x != b->x) return a->x < b->x ? -1 : 1;
    if (a->y != b->y) return a->y < b->y ? -1 : 1;
    if (a->z != b->z) return a->z < b->z ? -1 : 1;
    if (a->u != b->u) return a->u < b->u ? -1 : 1;
    if (a->v != b->v) return a->v < b->v ? -1 : 1;
    return 0;
}

void gfx_mesh_free(GfxMesh *m) {
    if (!m) return;
    free(m->verts);
    free(m->tris);
    free(m);
}

int gfx_mesh_create_cube(float size) {
    if (size <= 0.0f) size = 1.0f;
    float h = size * 0.5f;
    /* 24 vertices (4 per face) with normals and UVs */
    GfxVertex v[24];
    int idx = 0;
    /* front */
    v[idx++] = (GfxVertex){-h, -h,  h, 0,0,1, 0,1};
    v[idx++] = (GfxVertex){ h, -h,  h, 0,0,1, 1,1};
    v[idx++] = (GfxVertex){ h,  h,  h, 0,0,1, 1,0};
    v[idx++] = (GfxVertex){-h,  h,  h, 0,0,1, 0,0};
    /* back */
    v[idx++] = (GfxVertex){ h, -h, -h, 0,0,-1, 1,1};
    v[idx++] = (GfxVertex){-h, -h, -h, 0,0,-1, 0,1};
    v[idx++] = (GfxVertex){-h,  h, -h, 0,0,-1, 0,0};
    v[idx++] = (GfxVertex){ h,  h, -h, 0,0,-1, 1,0};
    /* left */
    v[idx++] = (GfxVertex){-h, -h, -h, -1,0,0, 1,1};
    v[idx++] = (GfxVertex){-h, -h,  h, -1,0,0, 0,1};
    v[idx++] = (GfxVertex){-h,  h,  h, -1,0,0, 0,0};
    v[idx++] = (GfxVertex){-h,  h, -h, -1,0,0, 1,0};
    /* right */
    v[idx++] = (GfxVertex){ h, -h,  h, 1,0,0, 0,1};
    v[idx++] = (GfxVertex){ h, -h, -h, 1,0,0, 1,1};
    v[idx++] = (GfxVertex){ h,  h, -h, 1,0,0, 1,0};
    v[idx++] = (GfxVertex){ h,  h,  h, 1,0,0, 0,0};
    /* bottom */
    v[idx++] = (GfxVertex){-h, -h, -h, 0,-1,0, 0,1};
    v[idx++] = (GfxVertex){ h, -h, -h, 0,-1,0, 1,1};
    v[idx++] = (GfxVertex){ h, -h,  h, 0,-1,0, 1,0};
    v[idx++] = (GfxVertex){-h, -h,  h, 0,-1,0, 0,0};
    /* top */
    v[idx++] = (GfxVertex){-h,  h,  h, 0,1,0, 0,0};
    v[idx++] = (GfxVertex){ h,  h,  h, 0,1,0, 1,0};
    v[idx++] = (GfxVertex){ h,  h, -h, 0,1,0, 1,1};
    v[idx++] = (GfxVertex){-h,  h, -h, 0,1,0, 0,1};

    GfxTriangle t[12] = {
        {0,1,2},{2,3,0},{4,5,6},{6,7,4},{8,9,10},{10,11,8},
        {12,13,14},{14,15,12},{16,17,18},{18,19,16},{20,21,22},{22,23,20}
    };
    GfxMesh *m = calloc(1, sizeof(GfxMesh));
    if (!m) return -1;
    m->verts = malloc(sizeof(GfxVertex) * 24);
    m->tris = malloc(sizeof(GfxTriangle) * 12);
    if (!m->verts || !m->tris) { gfx_mesh_free(m); return -1; }
    memcpy(m->verts, v, sizeof(v));
    memcpy(m->tris, t, sizeof(t));
    m->vert_count = 24; m->tri_count = 12;
    gfx_vec3_set(&m->scale, 1,1,1);
    m->culling = 1; m->lighting = 1;
    return gfx_alloc(GFX_OBJ_MESH, m);
}

int gfx_mesh_create_plane(float size) {
    if (size <= 0.0f) size = 1.0f;
    float h = size * 0.5f;
    GfxVertex v[4] = {
        {-h, 0, -h, 0,1,0, 0,1},
        { h, 0, -h, 0,1,0, 1,1},
        { h, 0,  h, 0,1,0, 1,0},
        {-h, 0,  h, 0,1,0, 0,0}
    };
    GfxTriangle t[2] = {{0,1,2},{2,3,0}};
    GfxMesh *m = calloc(1, sizeof(GfxMesh));
    if (!m) return -1;
    m->verts = malloc(sizeof(GfxVertex) * 4);
    m->tris = malloc(sizeof(GfxTriangle) * 2);
    if (!m->verts || !m->tris) { gfx_mesh_free(m); return -1; }
    memcpy(m->verts, v, sizeof(v));
    memcpy(m->tris, t, sizeof(t));
    m->vert_count = 4; m->tri_count = 2;
    gfx_vec3_set(&m->scale, 1,1,1);
    m->culling = 1; m->lighting = 1;
    return gfx_alloc(GFX_OBJ_MESH, m);
}

int gfx_mesh_create_sphere(float radius, int segments) {
    if (radius <= 0.0f) radius = 1.0f;
    if (segments < 3) segments = 3;
    if (segments > 64) segments = 64;
    /* latitude-longitude sphere */
    int rings = segments;
    int cols = segments * 2;
    size_t vcount = (size_t)(rings + 1) * (size_t)cols;
    size_t tcount = (size_t)rings * (size_t)cols * 2;
    GfxVertex *verts = calloc(vcount, sizeof(GfxVertex));
    GfxTriangle *tris = calloc(tcount, sizeof(GfxTriangle));
    if (!verts || !tris) { free(verts); free(tris); return -1; }
    size_t vi = 0;
    for (int r = 0; r <= rings; r++) {
        float phi = (float)r / (float)rings * (float)M_PI;
        for (int c = 0; c < cols; c++) {
            float theta = (float)c / (float)cols * 2.0f * (float)M_PI;
            float x = sinf(phi) * cosf(theta);
            float y = cosf(phi);
            float z = sinf(phi) * sinf(theta);
            verts[vi].x = x * radius; verts[vi].y = y * radius; verts[vi].z = z * radius;
            verts[vi].nx = x; verts[vi].ny = y; verts[vi].nz = z;
            verts[vi].u = (float)c / (float)cols;
            verts[vi].v = (float)r / (float)rings;
            vi++;
        }
    }
    size_t ti = 0;
    for (int r = 0; r < rings; r++) {
        for (int c = 0; c < cols; c++) {
            int v00 = r * cols + c;
            int v01 = r * cols + (c + 1) % cols;
            int v10 = (r + 1) * cols + c;
            int v11 = (r + 1) * cols + (c + 1) % cols;
            tris[ti++] = (GfxTriangle){v00, v10, v01};
            tris[ti++] = (GfxTriangle){v01, v10, v11};
        }
    }
    GfxMesh *m = calloc(1, sizeof(GfxMesh));
    if (!m) { free(verts); free(tris); return -1; }
    m->verts = verts; m->tris = tris;
    m->vert_count = vcount; m->tri_count = tcount;
    gfx_vec3_set(&m->scale, 1,1,1);
    m->culling = 1; m->lighting = 1;
    return gfx_alloc(GFX_OBJ_MESH, m);
}

int gfx_mesh_create_custom(const float *positions, const float *normals,
                           const float *uvs, size_t vert_count,
                           const int *indices, size_t tri_count) {
    if (!positions || vert_count == 0 || !indices || tri_count == 0)
        return -1;
    GfxVertex *verts = calloc(vert_count, sizeof(GfxVertex));
    if (!verts) return -1;
    for (size_t i = 0; i < vert_count; i++) {
        verts[i].x = positions[i * 3 + 0];
        verts[i].y = positions[i * 3 + 1];
        verts[i].z = positions[i * 3 + 2];
        if (normals) {
            verts[i].nx = normals[i * 3 + 0];
            verts[i].ny = normals[i * 3 + 1];
            verts[i].nz = normals[i * 3 + 2];
        } else {
            verts[i].nx = 0; verts[i].ny = 1; verts[i].nz = 0;
        }
        if (uvs) {
            verts[i].u = uvs[i * 2 + 0];
            verts[i].v = uvs[i * 2 + 1];
        } else {
            /* generate planar UV from x,z */
            verts[i].u = positions[i * 3 + 0];
            verts[i].v = positions[i * 3 + 2];
        }
    }
    /* accumulate smooth normals if none provided */
    if (!normals) {
        float *nx = calloc(vert_count, sizeof(float));
        float *ny = calloc(vert_count, sizeof(float));
        float *nz = calloc(vert_count, sizeof(float));
        if (nx && ny && nz) {
            for (size_t i = 0; i < tri_count; i++) {
                int a = indices[i * 3 + 0];
                int b = indices[i * 3 + 1];
                int c = indices[i * 3 + 2];
                GfxVec3 n; mesh_compute_face_normal(&verts[a], &verts[b], &verts[c], &n);
                nx[a] += n.x; ny[a] += n.y; nz[a] += n.z;
                nx[b] += n.x; ny[b] += n.y; nz[b] += n.z;
                nx[c] += n.x; ny[c] += n.y; nz[c] += n.z;
            }
            for (size_t i = 0; i < vert_count; i++) {
                GfxVec3 n; gfx_vec3_set(&n, nx[i], ny[i], nz[i]);
                gfx_vec3_norm(&n, &n);
                verts[i].nx = n.x; verts[i].ny = n.y; verts[i].nz = n.z;
            }
        }
        free(nx); free(ny); free(nz);
    }
    GfxMesh *m = calloc(1, sizeof(GfxMesh));
    if (!m) { free(verts); return -1; }
    m->verts = verts; m->tris = calloc(tri_count, sizeof(GfxTriangle));
    if (!m->tris) { gfx_mesh_free(m); return -1; }
    for (size_t i = 0; i < tri_count; i++) {
        m->tris[i].a = indices[i * 3 + 0];
        m->tris[i].b = indices[i * 3 + 1];
        m->tris[i].c = indices[i * 3 + 2];
    }
    m->vert_count = vert_count; m->tri_count = tri_count;
    gfx_vec3_set(&m->scale, 1,1,1);
    m->culling = 1; m->lighting = 1;
    return gfx_alloc(GFX_OBJ_MESH, m);
}

typedef struct {
    float *v;   /* positions: count*3 */
    float *vt;  /* texcoords: count*2 */
    float *vn;  /* normals: count*3 */
    size_t v_count, v_cap;
    size_t vt_count, vt_cap;
    size_t vn_count, vn_cap;
    int *f_v, *f_vt, *f_vn;
    size_t tri_count;
} GfxObjData;

static void obj_data_free(GfxObjData *d) {
    if (!d) return;
    free(d->v); free(d->vt); free(d->vn);
    free(d->f_v); free(d->f_vt); free(d->f_vn);
    free(d);
}

static size_t obj_append_float(float **arr, size_t *count, size_t *cap,
                               float a, float b, float c) {
    if (*count + 1 > *cap) {
        size_t nc = *cap ? *cap * 2 : 16;
        float *na = realloc(*arr, sizeof(float) * nc * 3);
        if (!na) return *count;
        *arr = na; *cap = nc;
    }
    size_t i = (*count) * 3;
    (*arr)[i+0] = a; (*arr)[i+1] = b; (*arr)[i+2] = c;
    (*count)++;
    return *count;
}

static int obj_append_triangle(GfxObjData *d,
                               int v0, int vt0, int vn0,
                               int v1, int vt1, int vn1,
                               int v2, int vt2, int vn2) {
    size_t nc = d->tri_count + 1;
    size_t cap = d->tri_count ? d->tri_count : 0;
    if (nc > cap) {
        cap = cap ? cap * 2 : 16;
        int *fv = realloc(d->f_v, sizeof(int) * cap * 3);
        int *fvt = realloc(d->f_vt, sizeof(int) * cap * 3);
        int *fvn = realloc(d->f_vn, sizeof(int) * cap * 3);
        if (!fv || !fvt || !fvn) {
            if (fv != d->f_v) free(fv);
            if (fvt != d->f_vt) free(fvt);
            if (fvn != d->f_vn) free(fvn);
            return -1;
        }
        d->f_v = fv; d->f_vt = fvt; d->f_vn = fvn;
    }
    size_t i = d->tri_count * 3;
    d->f_v[i+0] = v0; d->f_v[i+1] = v1; d->f_v[i+2] = v2;
    d->f_vt[i+0] = vt0; d->f_vt[i+1] = vt1; d->f_vt[i+2] = vt2;
    d->f_vn[i+0] = vn0; d->f_vn[i+1] = vn1; d->f_vn[i+2] = vn2;
    d->tri_count++;
    return 0;
}

static int obj_parse_face_ref(const char *s, int *v, int *vt, int *vn) {
    *v = -1; *vt = -1; *vn = -1;
    char *end = NULL;
    long vi = strtol(s, &end, 10);
    if (end == s) return -1;
    *v = (int)vi - 1;
    if (*end == '/') {
        const char *p = end + 1;
        if (*p != '/') {
            long vti = strtol(p, &end, 10);
            if (end != p) *vt = (int)vti - 1;
        }
        if (*end == '/') {
            long vni = strtol(end + 1, &end, 10);
            if (*(end + 1) == '\0') *vn = (int)vni - 1;
        }
    } else if (*end != '\0') {
        return -1;
    }
    return 0;
}

int gfx_mesh_load_obj(const char *path) {
    if (!path) return -1;
    FILE *f = fopen(path, "r");
    if (!f) return -1;

    GfxObjData *obj = calloc(1, sizeof(GfxObjData));
    if (!obj) { fclose(f); return -1; }

    char line[4096];
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '\n' || *p == '#') continue;

        if (line[0] == 'v' && line[1] == ' ') {
            float x, y, z;
            if (sscanf(line + 2, "%f %f %f", &x, &y, &z) == 3)
                obj_append_float(&obj->v, &obj->v_count, &obj->v_cap, x, y, z);
        }
        else if (line[0] == 'v' && line[1] == 't') {
            float u, v;
            if (sscanf(line + 2, "%f %f", &u, &v) >= 2)
                obj_append_float(&obj->vt, &obj->vt_count, &obj->vt_cap, u, v, 0.0f);
        }
        else if (line[0] == 'v' && line[1] == 'n') {
            float x, y, z;
            if (sscanf(line + 2, "%f %f %f", &x, &y, &z) == 3)
                obj_append_float(&obj->vn, &obj->vn_count, &obj->vn_cap, x, y, z);
        }
        else if (line[0] == 'f') {
            char *tok = strtok(line + 2, " \t\r\n");
            int refs_v[32], refs_vt[32], refs_vn[32];
            int ref_count = 0;
            while (tok && ref_count < 32) {
                int vv, vvt, vvn;
                if (obj_parse_face_ref(tok, &vv, &vvt, &vvn) != 0) {
                    tok = strtok(NULL, " \t\r\n");
                    continue;
                }
                refs_v[ref_count] = vv;
                refs_vt[ref_count] = vvt;
                refs_vn[ref_count] = vvn;
                ref_count++;
                tok = strtok(NULL, " \t\r\n");
            }
            if (ref_count >= 3) {
                for (int i = 1; i + 1 < ref_count; i++) {
                    /* Flip winding order so OBJ faces face the camera */
                    if (obj_append_triangle(obj,
                                            refs_v[0], refs_vt[0], refs_vn[0],
                                            refs_v[i+1], refs_vt[i+1], refs_vn[i+1],
                                            refs_v[i], refs_vt[i], refs_vn[i]) != 0) {
                        break;
                    }
                }
            }
        }
    }
    fclose(f);

    if (obj->v_count == 0 || obj->tri_count == 0) {
        obj_data_free(obj);
        return -1;
    }

    size_t vert_count = obj->tri_count * 3;
    GfxVertex *verts = calloc(vert_count, sizeof(GfxVertex));
    GfxTriangle *tris = calloc(obj->tri_count, sizeof(GfxTriangle));
    if (!verts || !tris) { free(verts); free(tris); obj_data_free(obj); return -1; }

    size_t vi = 0;
    for (size_t t = 0; t < obj->tri_count; t++) {
        tris[t].a = (int)(vi + 0);
        tris[t].b = (int)(vi + 1);
        tris[t].c = (int)(vi + 2);
        for (int k = 0; k < 3; k++) {
            int vidx = obj->f_v[t * 3 + k];
            int vtidx = obj->f_vt[t * 3 + k];
            int vnidx = obj->f_vn[t * 3 + k];
            GfxVertex *vt = &verts[vi + k];
            if (vidx >= 0 && (size_t)vidx < obj->v_count) {
                vt->x = obj->v[vidx * 3 + 0];
                vt->y = obj->v[vidx * 3 + 1];
                vt->z = obj->v[vidx * 3 + 2];
            }
            if (vtidx >= 0 && (size_t)vtidx < obj->vt_count) {
                vt->u = obj->vt[vtidx * 2 + 0];
                vt->v = obj->vt[vtidx * 2 + 1];
            } else {
                vt->u = 0.0f; vt->v = 0.0f;
            }
            if (vnidx >= 0 && (size_t)vnidx < obj->vn_count) {
                vt->nx = obj->vn[vnidx * 3 + 0];
                vt->ny = obj->vn[vnidx * 3 + 1];
                vt->nz = obj->vn[vnidx * 3 + 2];
            } else {
                vt->nx = 0.0f; vt->ny = 1.0f; vt->nz = 0.0f;
            }
        }
        vi += 3;
    }

    GfxMesh *m = calloc(1, sizeof(GfxMesh));
    if (!m) { free(verts); free(tris); obj_data_free(obj); return -1; }
    m->verts = verts;
    m->tris = tris;
    m->vert_count = vert_count;
    m->tri_count = obj->tri_count;
    gfx_vec3_set(&m->scale, 1, 1, 1);
    m->culling = 1;
    m->lighting = 1;

    int handle = gfx_alloc(GFX_OBJ_MESH, m);
    obj_data_free(obj);
    return handle;
}

/* --------------------------------------------------------------- glTF loader */

/* ---- JSON navigation helpers for JValue ---- */

static JValue *gltf_json_get(const JValue *obj, const char *key) {
    if (!obj || obj->kind != JV_OBJECT) return NULL;
    for (size_t i = 0; i < obj->as.object.count; i++) {
        if (obj->as.object.keys[i] && strcmp(obj->as.object.keys[i], key) == 0)
            return obj->as.object.values[i];
    }
    return NULL;
}

static JValue *gltf_json_arr_get(const JValue *arr, size_t idx) {
    if (!arr || arr->kind != JV_ARRAY) return NULL;
    if (idx >= arr->as.array.count) return NULL;
    return arr->as.array.items[idx];
}

static double gltf_json_as_num(const JValue *v) {
    if (!v) return 0;
    if (v->kind == JV_INT) return (double)v->as.integer;
    if (v->kind == JV_DOUBLE) return v->as.number;
    return 0;
}

static const char *gltf_json_as_str(const JValue *v) {
    if (!v || v->kind != JV_STRING) return NULL;
    return v->as.string;
}

static int gltf_json_as_int(const JValue *v) {
    if (!v) return 0;
    if (v->kind == JV_INT) return (int)v->as.integer;
    if (v->kind == JV_DOUBLE) return (int)v->as.number;
    return 0;
}

/* Component type size in bytes */
static int gltf_component_size(int comp_type) {
    switch (comp_type) {
        case 5120: case 5121: return 1;  /* BYTE, UNSIGNED_BYTE */
        case 5122: case 5123: return 2;  /* SHORT, UNSIGNED_SHORT */
        case 5125: return 4;             /* UNSIGNED_INT */
        case 5126: return 4;             /* FLOAT */
        default: return 4;
    }
}

/* Accessor type component count */
static int gltf_type_components(const char *type) {
    if (!type) return 1;
    if (strcmp(type, "SCALAR") == 0) return 1;
    if (strcmp(type, "VEC2") == 0) return 2;
    if (strcmp(type, "VEC3") == 0) return 3;
    if (strcmp(type, "VEC4") == 0) return 4;
    return 1;
}

static size_t bin_sizes_global = 0;
static unsigned char *bin_data_global = NULL;

/* Read a VEC3 accessor into a flat float array (x,y,z,x,y,z,...). */
static const JValue *resolve_accessor(const JValue *gltf,
                                        const JValue *accessors,
                                        const JValue *idx_val) {
    if (!idx_val || !accessors || accessors->kind != JV_ARRAY) return NULL;
    int idx = gltf_json_as_int(idx_val);
    if (idx < 0 || idx >= (int)accessors->as.array.count) return NULL;
    return accessors->as.array.items[idx];
}

static float *gltf_read_accessor_vec3(const JValue *gltf,
                                      const JValue *accessor,
                                      unsigned char *bin_data,
                                      size_t *out_count) {
    if (!accessor || !out_count) return NULL;
    *out_count = 0;

    int comp_type = gltf_json_as_int(gltf_json_get(accessor, "componentType"));
    int comp_size = gltf_component_size(comp_type);
    const char *atype = gltf_json_as_str(gltf_json_get(accessor, "type"));
    int comp_count = gltf_type_components(atype);
    long long count = gltf_json_as_int(gltf_json_get(accessor, "count"));
    long long byte_offset = gltf_json_as_int(gltf_json_get(accessor, "byteOffset"));

    const JValue *bv = gltf_json_get(accessor, "bufferView");
    if (!bv || !gltf) return NULL;
    long long bv_idx = gltf_json_as_int(bv);

    const JValue *bvs = gltf_json_get(gltf, "bufferViews");
    if (!bvs || bvs->kind != JV_ARRAY) return NULL;
    if (bv_idx < 0 || bv_idx >= (long long)bvs->as.array.count) return NULL;
    const JValue *bview = bvs->as.array.items[bv_idx];
    long long bv_byte_offset = gltf_json_as_int(gltf_json_get(bview, "byteOffset"));

    long long data_offset = bv_byte_offset + byte_offset;
    size_t vertex_count = (size_t)count;
    float *out = malloc(sizeof(float) * vertex_count * 3);
    if (!out) return NULL;

    for (size_t i = 0; i < vertex_count; i++) {
        long long offset = data_offset + (long long)i * comp_size * comp_count;
        if (offset + (long long)comp_size * 3 > (long long)bin_sizes_global) break;
        for (int c = 0; c < 3 && c < comp_count; c++) {
            long long voff = offset + (long long)c * comp_size;
            if (comp_type == 5126) { /* FLOAT */
                float val;
                memcpy(&val, bin_data + voff, 4);
                out[i * 3 + c] = val;
            } else if (comp_type == 5123) { /* UNSIGNED_SHORT */
                unsigned short val;
                memcpy(&val, bin_data + voff, 2);
                out[i * 3 + c] = (float)val;
            } else {
                out[i * 3 + c] = 0.0f;
            }
        }
        for (int c = comp_count; c < 3; c++) {
            out[i * 3 + c] = 0.0f;
        }
    }

    *out_count = vertex_count;
    return out;
}

/* Read index accessor into flat int array. */
static int *gltf_read_accessor_indices(const JValue *gltf,
                                       const JValue *accessor,
                                       unsigned char *bin_data,
                                       size_t *out_count) {
    if (!accessor || !out_count) return NULL;
    *out_count = 0;

    int comp_type = gltf_json_as_int(gltf_json_get(accessor, "componentType"));
    int comp_size = gltf_component_size(comp_type);
    long long count = gltf_json_as_int(gltf_json_get(accessor, "count"));
    long long byte_offset = gltf_json_as_int(gltf_json_get(accessor, "byteOffset"));

    const JValue *bv = gltf_json_get(accessor, "bufferView");
    if (!bv || !gltf) return NULL;
    long long bv_idx = gltf_json_as_int(bv);

    const JValue *bvs = gltf_json_get(gltf, "bufferViews");
    if (!bvs || bvs->kind != JV_ARRAY) return NULL;
    if (bv_idx < 0 || bv_idx >= (long long)bvs->as.array.count) return NULL;
    const JValue *bview = bvs->as.array.items[bv_idx];
    long long bv_byte_offset = gltf_json_as_int(gltf_json_get(bview, "byteOffset"));

    long long data_offset = bv_byte_offset + byte_offset;
    int *out = malloc(sizeof(int) * (size_t)count * 3);
    if (!out) return NULL;

    size_t tri_count = 0;
    for (long long i = 0; i < count; i++) {
        long long offset = data_offset + i * comp_size;
        if (offset + comp_size > (long long)bin_sizes_global) break;
        int val = 0;
        if (comp_type == 5125) { /* UNSIGNED_INT */
            unsigned int v;
            memcpy(&v, bin_data + offset, 4);
            val = (int)v;
        } else if (comp_type == 5123) { /* UNSIGNED_SHORT */
            unsigned short v;
            memcpy(&v, bin_data + offset, 2);
            val = (int)v;
        }
        out[tri_count * 3 + (size_t)(i % 3)] = val;
        if (i % 3 == 2) tri_count++;
    }

    *out_count = tri_count;
    return out;
}

int gfx_mesh_load_gltf(const char *path) {
    if (!path) return -1;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *file_content = malloc(file_size + 1);
    if (!file_content) { fclose(f); return -1; }
    size_t got = fread(file_content, 1, file_size, f);
    file_content[got] = '\0';
    fclose(f);

    char err[256] = "";
    JValue *gltf = jv_parse(file_content, err, sizeof(err));
    free(file_content);
    if (!gltf) return -1;

    const JValue *buffers = gltf_json_get(gltf, "buffers");
    if (!buffers || buffers->kind != JV_ARRAY) {
        jv_free(gltf);
        return -1;
    }

    size_t buf_count = buffers->as.array.count;
    bin_data_global = NULL;
    bin_sizes_global = 0;
    if (buf_count > 0) {
        const JValue *buffer = buffers->as.array.items[0];
        const char *uri = gltf_json_as_str(gltf_json_get(buffer, "uri"));
        if (uri) {
            char bin_path[4096];
            snprintf(bin_path, sizeof(bin_path), "%s", uri);
            FILE *bf = fopen(bin_path, "rb");
            if (bf) {
                fseek(bf, 0, SEEK_END);
                long bin_size = ftell(bf);
                fseek(bf, 0, SEEK_SET);
                bin_data_global = malloc(bin_size);
                if (bin_data_global && fread(bin_data_global, 1, bin_size, bf) == (size_t)bin_size) {
                    bin_sizes_global = (size_t)bin_size;
                } else {
                    free(bin_data_global);
                    bin_data_global = NULL;
                    bin_sizes_global = 0;
                }
                fclose(bf);
            }
        }
    }

    const JValue *meshes = gltf_json_get(gltf, "meshes");
    if (!meshes || meshes->kind != JV_ARRAY) {
        free(bin_data_global);
        jv_free(gltf);
        return -1;
    }

    int first_mesh_handle = -1;
    for (size_t m = 0; m < meshes->as.array.count; m++) {
        const JValue *mesh = meshes->as.array.items[m];
        const JValue *prims = gltf_json_get(mesh, "primitives");
        if (!prims || prims->kind != JV_ARRAY) continue;

        for (size_t p = 0; p < prims->as.array.count; p++) {
            const JValue *prim = prims->as.array.items[p];
            const JValue *attrs = gltf_json_get(prim, "attributes");
            if (!attrs || attrs->kind != JV_OBJECT) continue;

            /* glTF stores accessor indices in attributes/indices; resolve them */
            const JValue *pos_idx = gltf_json_get(attrs, "POSITION");
            const JValue *nrm_idx = gltf_json_get(attrs, "NORMAL");
            const JValue *uv_idx = gltf_json_get(attrs, "TEXCOORD_0");
            const JValue *idx_idx = gltf_json_get(prim, "indices");
            const JValue *accessors = gltf_json_get(gltf, "accessors");
            const JValue *pos_acc = resolve_accessor(gltf, accessors, pos_idx);
            const JValue *nrm_acc = resolve_accessor(gltf, accessors, nrm_idx);
            const JValue *uv_acc = resolve_accessor(gltf, accessors, uv_idx);
            const JValue *idx_acc = resolve_accessor(gltf, accessors, idx_idx);
            if (!pos_acc) continue;

            size_t pos_count = 0;
            float *positions = gltf_read_accessor_vec3(gltf, pos_acc,
                                                        bin_data_global,
                                                        &pos_count);
            if (!positions || pos_count == 0) { free(positions); continue; }

            float *normals = NULL;
            if (nrm_acc) {
                size_t nrm_count = 0;
                normals = gltf_read_accessor_vec3(gltf, nrm_acc,
                                                   bin_data_global, &nrm_count);
            }

            float *uvs = NULL;
            if (uv_acc) {
                size_t uv_count = 0;
                uvs = gltf_read_accessor_vec3(gltf, uv_acc,
                                               bin_data_global, &uv_count);
                if (uvs) {
                    float *uv2 = malloc(sizeof(float) * uv_count * 2);
                    if (uv2) {
                        for (size_t i = 0; i < uv_count; i++) {
                            uv2[i * 2 + 0] = uvs[i * 3 + 0];
                            uv2[i * 2 + 1] = uvs[i * 3 + 1];
                        }
                        free(uvs);
                        uvs = uv2;
                    }
                }
            }

            int *indices = NULL;
            size_t tri_count = 0;
            if (idx_acc) {
                indices = gltf_read_accessor_indices(gltf, idx_acc,
                                                      bin_data_global, &tri_count);
            } else {
                tri_count = pos_count / 3;
                indices = malloc(sizeof(int) * tri_count * 3);
                if (indices) {
                    for (size_t i = 0; i < tri_count * 3; i++)
                        indices[i] = (int)i;
                }
            }

            /* Flip winding order (swap v1/v2) so faces are not backface-culled
             * by the renderer's screen-space convention (Y-down). */
            if (indices) {
                for (size_t t = 0; t < tri_count; t++) {
                    size_t base = t * 3;
                    int tmp = indices[base + 1];
                    indices[base + 1] = indices[base + 2];
                    indices[base + 2] = tmp;
                }
            }

            int handle = gfx_mesh_create_custom(positions, normals, uvs,
                                                 pos_count, indices, tri_count);
            if (first_mesh_handle < 0) first_mesh_handle = handle;

            free(positions); free(normals); free(uvs); free(indices);
        }
    }

    free(bin_data_global);
    jv_free(gltf);
    return first_mesh_handle;
}

void gfx_mesh_set_position(int mesh, float x, float y, float z) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) gfx_vec3_set(&m->position, x, y, z);
}

void gfx_mesh_set_rotation(int mesh, float x, float y, float z) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) gfx_vec3_set(&m->rotation, x, y, z);
}

void gfx_mesh_set_scale(int mesh, float x, float y, float z) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) gfx_vec3_set(&m->scale, x, y, z);
}

void gfx_mesh_set_material(int mesh, int material) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) m->material = material;
}

void gfx_mesh_set_animation(int mesh, int animation) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) m->animation = animation;
}

void gfx_mesh_set_culling(int mesh, int on) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) m->culling = on ? 1 : 0;
}

void gfx_mesh_set_lighting(int mesh, int on) {
    GfxMesh *m = gfx_get(mesh, GFX_OBJ_MESH);
    if (m) m->lighting = on ? 1 : 0;
}

/* --------------------------------------------------------------- material */

int gfx_material_create(float r, float g, float b,
                        float ambient, float diffuse,
                        float specular, float shininess) {
    GfxMaterial *mat = calloc(1, sizeof(GfxMaterial));
    if (!mat) return -1;
    gfx_vec3_set(&mat->base, r, g, b);
    mat->ambient = ambient; mat->diffuse = diffuse;
    mat->specular = specular; mat->shininess = shininess;
    mat->texture = -1; mat->uv_scale = 1.0f;
    return gfx_alloc(GFX_OBJ_MATERIAL, mat);
}

void gfx_material_free(GfxMaterial *mat) { free(mat); }

void gfx_material_set_texture(int material, int texture) {
    GfxMaterial *mat = gfx_get(material, GFX_OBJ_MATERIAL);
    if (mat) mat->texture = texture;
}

void gfx_material_set_uv_scale(int material, float scale) {
    GfxMaterial *mat = gfx_get(material, GFX_OBJ_MATERIAL);
    if (mat) mat->uv_scale = scale > 0 ? scale : 1.0f;
}

/* --------------------------------------------------------------- texture */

int gfx_texture_solid(float r, float g, float b) {
    GfxTexture *t = calloc(1, sizeof(GfxTexture));
    if (!t) return -1;
    t->type = GFX_TEX_SOLID;
    gfx_vec3_set(&t->color_a, r, g, b);
    gfx_vec3_set(&t->color_b, r, g, b);
    t->scale = 1.0f;
    t->width = 0; t->height = 0; t->pixels = NULL; t->has_image = 0;
    t->filter = GFX_FILTER_NEAREST;
    t->wrap_s = GFX_WRAP_REPEAT; t->wrap_t = GFX_WRAP_REPEAT;
    return gfx_alloc(GFX_OBJ_TEXTURE, t);
}

int gfx_texture_checker(float r1, float g1, float b1,
                        float r2, float g2, float b2,
                        float scale) {
    GfxTexture *t = calloc(1, sizeof(GfxTexture));
    if (!t) return -1;
    t->type = GFX_TEX_CHECKER;
    gfx_vec3_set(&t->color_a, r1, g1, b1);
    gfx_vec3_set(&t->color_b, r2, g2, b2);
    t->scale = scale > 0 ? scale : 1.0f;
    t->width = 0; t->height = 0; t->pixels = NULL; t->has_image = 0;
    t->filter = GFX_FILTER_NEAREST;
    t->wrap_s = GFX_WRAP_REPEAT; t->wrap_t = GFX_WRAP_REPEAT;
    return gfx_alloc(GFX_OBJ_TEXTURE, t);
}

/* ---- PNG loading ---- */

static void png_error_handler(png_structp png, png_const_charp msg) {
    (void)png; (void)msg;
}

static void png_warning_handler(png_structp png, png_const_charp msg) {
    (void)png; (void)msg;
}

int gfx_texture_load_png(const char *path) {
    if (!path) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    unsigned char sig[8];
    if (fread(sig, 1, 8, f) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        fclose(f);
        return -1;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL,
                                             png_error_handler,
                                             png_warning_handler);
    if (!png) { fclose(f); return -1; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); fclose(f); return -1; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(f);
        return -1;
    }

    png_init_io(png, f);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);

    int width = png_get_image_width(png, info);
    int height = png_get_image_height(png, info);
    int color_type = png_get_color_type(png, info);
    int bit_depth = png_get_bit_depth(png, info);

    /* normalize to 8-bit RGB */
    if (bit_depth == 16) png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
        png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_RGB ||
        color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_add_alpha(png, 0xFF, PNG_FILLER_AFTER);
    if (color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    png_read_update_info(png, info);

    color_type = png_get_color_type(png, info);
    int channels = png_get_channels(png, info);
    if (channels < 3) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(f);
        return -1;
    }

    png_bytep *rows = malloc(sizeof(png_bytep) * height);
    if (!rows) { png_destroy_read_struct(&png, &info, NULL); fclose(f); return -1; }
    for (int y = 0; y < height; y++) {
        rows[y] = malloc(png_get_rowbytes(png, info));
        if (!rows[y]) {
            for (int yy = 0; yy < y; yy++) free(rows[yy]);
            free(rows);
            png_destroy_read_struct(&png, &info, NULL);
            fclose(f);
            return -1;
        }
    }
    png_read_image(png, rows);

    unsigned char *pixels = malloc((size_t)width * (size_t)height * 3);
    if (!pixels) {
        for (int y = 0; y < height; y++) free(rows[y]);
        free(rows);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(f);
        return -1;
    }

    for (int y = 0; y < height; y++) {
        png_bytep row = rows[y];
        for (int x = 0; x < width; x++) {
            size_t i = ((size_t)y * (size_t)width + (size_t)x) * 3;
            pixels[i + 0] = row[x * channels + 0];
            pixels[i + 1] = row[x * channels + 1];
            pixels[i + 2] = row[x * channels + 2];
        }
    }

    for (int y = 0; y < height; y++) free(rows[y]);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(f);

    GfxTexture *t = calloc(1, sizeof(GfxTexture));
    if (!t) { free(pixels); return -1; }
    t->type = GFX_TEX_IMAGE;
    gfx_vec3_set(&t->color_a, 1, 1, 1);
    gfx_vec3_set(&t->color_b, 1, 1, 1);
    t->scale = 1.0f;
    t->width = width; t->height = height; t->pixels = pixels; t->has_image = 1;
    t->filter = GFX_FILTER_NEAREST;
    t->wrap_s = GFX_WRAP_REPEAT; t->wrap_t = GFX_WRAP_REPEAT;
    return gfx_alloc(GFX_OBJ_TEXTURE, t);
}

/* ---- JPEG loading ---- */

int gfx_texture_load_jpeg(const char *path) {
    if (!path) return -1;
    struct jpeg_decompress_struct cinfo;
    struct jpeg_error_mgr jerr;
    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_decompress(&cinfo);

    FILE *f = fopen(path, "rb");
    if (!f) { jpeg_destroy_decompress(&cinfo); return -1; }
    jpeg_stdio_src(&cinfo, f);

    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        fclose(f);
        return -1;
    }

    /* force RGB output */
    cinfo.out_color_space = JCS_RGB;
    if (jpeg_start_decompress(&cinfo) == FALSE) {
        jpeg_destroy_decompress(&cinfo);
        fclose(f);
        return -1;
    }

    int width = cinfo.output_width;
    int height = cinfo.output_height;
    int channels = cinfo.output_components;
    if (channels < 3) {
        jpeg_destroy_decompress(&cinfo);
        fclose(f);
        return -1;
    }

    unsigned char *pixels = malloc((size_t)width * (size_t)height * 3);
    if (!pixels) { jpeg_destroy_decompress(&cinfo); fclose(f); return -1; }

    unsigned char *row = malloc((size_t)width * (size_t)channels);
    if (!row) { free(pixels); jpeg_destroy_decompress(&cinfo); fclose(f); return -1; }

    int y = 0;
    while (cinfo.output_scanline < height) {
        jpeg_read_scanlines(&cinfo, &row, 1);
        for (int x = 0; x < width; x++) {
            size_t i = ((size_t)y * (size_t)width + (size_t)x) * 3;
            pixels[i + 0] = row[x * channels + 0];
            pixels[i + 1] = row[x * channels + 1];
            pixels[i + 2] = row[x * channels + 2];
        }
        y++;
    }

    free(row);
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    fclose(f);

    GfxTexture *t = calloc(1, sizeof(GfxTexture));
    if (!t) { free(pixels); return -1; }
    t->type = GFX_TEX_IMAGE;
    gfx_vec3_set(&t->color_a, 1, 1, 1);
    gfx_vec3_set(&t->color_b, 1, 1, 1);
    t->scale = 1.0f;
    t->width = width; t->height = height; t->pixels = pixels; t->has_image = 1;
    t->filter = GFX_FILTER_NEAREST;
    t->wrap_s = GFX_WRAP_REPEAT; t->wrap_t = GFX_WRAP_REPEAT;
    return gfx_alloc(GFX_OBJ_TEXTURE, t);
}

void gfx_texture_set_filter(int texture, int filter) {
    GfxTexture *t = gfx_get(texture, GFX_OBJ_TEXTURE);
    if (t) t->filter = (filter == 1) ? GFX_FILTER_BILINEAR : GFX_FILTER_NEAREST;
}

void gfx_texture_set_wrap(int texture, int wrap_s, int wrap_t) {
    GfxTexture *t = gfx_get(texture, GFX_OBJ_TEXTURE);
    if (t) {
        t->wrap_s = (GfxWrap)wrap_s;
        t->wrap_t = (GfxWrap)wrap_t;
    }
}

void gfx_texture_free(GfxTexture *t) {
    if (!t) return;
    if (t->pixels) free(t->pixels);
    free(t);
}

static float wrap_coord(float c, int wrap) {
    if (wrap == GFX_WRAP_REPEAT) {
        c = c - floorf(c);
        if (c < 0.0f) c += 1.0f;
        return c;
    }
    if (wrap == GFX_WRAP_MIRROR) {
        float rep = c - floorf(c);
        if (rep < 0.0f) rep += 1.0f;
        if (rep > 0.5f) rep = 1.0f - rep;
        return rep;
    }
    /* CLAMP */
    if (c < 0.0f) return 0.0f;
    if (c > 1.0f) return 1.0f;
    return c;
}

void gfx_texture_sample(const GfxTexture *t, float u, float v, float out[3]) {
    if (!t) { out[0] = out[1] = out[2] = 1.0f; return; }

    if (t->type == GFX_TEX_SOLID) {
        out[0] = t->color_a.x; out[1] = t->color_a.y; out[2] = t->color_a.z;
        return;
    }
    if (t->type == GFX_TEX_CHECKER) {
        float su = u * t->scale;
        float sv = v * t->scale;
        int parity = ((int)floorf(su) + (int)floorf(sv)) & 1;
        const GfxVec3 *c = parity ? &t->color_b : &t->color_a;
        out[0] = c->x; out[1] = c->y; out[2] = c->z;
        return;
    }

    /* image texture */
    if (!t->has_image || t->width <= 0 || t->height <= 0 || !t->pixels) {
        out[0] = out[1] = out[2] = 1.0f;
        return;
    }

    float uu = wrap_coord(u, t->wrap_s);
    float vv = wrap_coord(v, t->wrap_t);

    if (t->filter == GFX_FILTER_BILINEAR) {
        float fu = uu * (float)(t->width - 1);
        float fv = vv * (float)(t->height - 1);
        int x0 = (int)fu; int y0 = (int)fv;
        int x1 = x0 + 1; int y1 = y0 + 1;
        if (x1 >= t->width) x1 = t->width - 1;
        if (y1 >= t->height) y1 = t->height - 1;
        float fx = fu - (float)x0;
        float fy = fv - (float)y0;

        unsigned char *p00 = t->pixels + ((size_t)y0 * (size_t)t->width + (size_t)x0) * 3;
        unsigned char *p10 = t->pixels + ((size_t)y0 * (size_t)t->width + (size_t)x1) * 3;
        unsigned char *p01 = t->pixels + ((size_t)y1 * (size_t)t->width + (size_t)x0) * 3;
        unsigned char *p11 = t->pixels + ((size_t)y1 * (size_t)t->width + (size_t)x1) * 3;

        float r = (1 - fx) * (1 - fy) * p00[0] + fx * (1 - fy) * p10[0]
                + (1 - fx) * fy * p01[0] + fx * fy * p11[0];
        float g = (1 - fx) * (1 - fy) * p00[1] + fx * (1 - fy) * p10[1]
                + (1 - fx) * fy * p01[1] + fx * fy * p11[1];
        float b = (1 - fx) * (1 - fy) * p00[2] + fx * (1 - fy) * p10[2]
                + (1 - fx) * fy * p01[2] + fx * fy * p11[2];
        out[0] = r / 255.0f; out[1] = g / 255.0f; out[2] = b / 255.0f;
    } else {
        /* nearest */
        int x = (int)(uu * (float)t->width + 0.5f);
        int y = (int)(vv * (float)t->height + 0.5f);
        if (x < 0) x = 0; if (x >= t->width) x = t->width - 1;
        if (y < 0) y = 0; if (y >= t->height) y = t->height - 1;
        size_t i = ((size_t)y * (size_t)t->width + (size_t)x) * 3;
        out[0] = t->pixels[i + 0] / 255.0f;
        out[1] = t->pixels[i + 1] / 255.0f;
        out[2] = t->pixels[i + 2] / 255.0f;
    }
}

/* --------------------------------------------------------------- lighting */

int gfx_light_ambient(float r, float g, float b, float intensity) {
    GfxLight *l = calloc(1, sizeof(GfxLight));
    if (!l) return -1;
    l->type = GFX_LIGHT_AMBIENT;
    gfx_vec3_set(&l->color, r, g, b);
    l->intensity = intensity;
    gfx_vec3_set(&l->direction, 0, 0, 0);
    return gfx_alloc(GFX_OBJ_LIGHT, l);
}

int gfx_light_directional(float dx, float dy, float dz,
                          float r, float g, float b, float intensity) {
    GfxLight *l = calloc(1, sizeof(GfxLight));
    if (!l) return -1;
    l->type = GFX_LIGHT_DIRECTIONAL;
    gfx_vec3_set(&l->color, r, g, b);
    l->intensity = intensity;
    gfx_vec3_set(&l->direction, dx, dy, dz);
    gfx_vec3_set(&l->position, 0, 0, 0);
    l->att_constant = 1.0f; l->att_linear = 0.0f; l->att_quadratic = 0.0f;
    l->spot_cutoff = 180.0f; l->spot_outer_cutoff = 180.0f;
    return gfx_alloc(GFX_OBJ_LIGHT, l);
}

int gfx_light_point(float x, float y, float z,
                    float r, float g, float b, float intensity) {
    GfxLight *l = calloc(1, sizeof(GfxLight));
    if (!l) return -1;
    l->type = GFX_LIGHT_POINT;
    gfx_vec3_set(&l->color, r, g, b);
    l->intensity = intensity;
    gfx_vec3_set(&l->position, x, y, z);
    gfx_vec3_set(&l->direction, 0, 0, 0);
    l->att_constant = 1.0f; l->att_linear = 0.0f; l->att_quadratic = 0.0f;
    l->spot_cutoff = 180.0f; l->spot_outer_cutoff = 180.0f;
    return gfx_alloc(GFX_OBJ_LIGHT, l);
}

int gfx_light_spot(float x, float y, float z,
                   float dx, float dy, float dz,
                   float r, float g, float b, float intensity) {
    GfxLight *l = calloc(1, sizeof(GfxLight));
    if (!l) return -1;
    l->type = GFX_LIGHT_SPOT;
    gfx_vec3_set(&l->color, r, g, b);
    l->intensity = intensity;
    gfx_vec3_set(&l->position, x, y, z);
    gfx_vec3_set(&l->direction, dx, dy, dz);
    l->att_constant = 1.0f; l->att_linear = 0.0f; l->att_quadratic = 0.0f;
    l->spot_cutoff = 30.0f; l->spot_outer_cutoff = 45.0f;
    return gfx_alloc(GFX_OBJ_LIGHT, l);
}

void gfx_light_free(GfxLight *l) { free(l); }

/* --------------------------------------------------------------- camera */

int gfx_camera_create_perspective(float fov_deg, float near, float far) {
    if (near <= 0.0f) near = GFX_DEFAULT_NEAR;
    if (far <= near) far = near + 1.0f;
    if (fov_deg <= 0.0f) fov_deg = 60.0f;
    if (fov_deg > 170.0f) fov_deg = 170.0f;
    GfxCamera *c = calloc(1, sizeof(GfxCamera));
    if (!c) return -1;
    c->proj = GFX_CAM_PERSP;
    c->fov_deg = fov_deg;
    c->size = 1.0f;
    c->aspect = 1.0f;
    c->near = near; c->far = far;
    gfx_vec3_set(&c->position, 0, 0, 3);
    gfx_vec3_set(&c->rotation, 0, 0, 0);
    c->has_lookat = 0;
    return gfx_alloc(GFX_OBJ_CAMERA, c);
}

int gfx_camera_create_orthographic(float size, float near, float far) {
    if (near <= 0.0f) near = GFX_DEFAULT_NEAR;
    if (far <= near) far = near + 1.0f;
    if (size <= 0.0f) size = 1.0f;
    GfxCamera *c = calloc(1, sizeof(GfxCamera));
    if (!c) return -1;
    c->proj = GFX_CAM_ORTHO;
    c->fov_deg = 60.0f;
    c->size = size;
    c->aspect = 1.0f;
    c->near = near; c->far = far;
    gfx_vec3_set(&c->position, 0, 0, 3);
    gfx_vec3_set(&c->rotation, 0, 0, 0);
    c->has_lookat = 0;
    return gfx_alloc(GFX_OBJ_CAMERA, c);
}

void gfx_camera_free(GfxCamera *c) { free(c); }

void gfx_camera_set_position(int camera, float x, float y, float z) {
    GfxCamera *c = gfx_get(camera, GFX_OBJ_CAMERA);
    if (c) gfx_vec3_set(&c->position, x, y, z);
}

void gfx_camera_set_rotation(int camera, float x, float y, float z) {
    GfxCamera *c = gfx_get(camera, GFX_OBJ_CAMERA);
    if (c) {
        gfx_vec3_set(&c->rotation, x, y, z);
        c->has_lookat = 0;
    }
}

void gfx_camera_look_at(int camera, float ex, float ey, float ez,
                        float tx, float ty, float tz) {
    GfxCamera *c = gfx_get(camera, GFX_OBJ_CAMERA);
    if (c) {
        gfx_vec3_set(&c->position, ex, ey, ez);
        gfx_vec3_set(&c->lookat_center, tx, ty, tz);
        c->has_lookat = 1;
    }
}

void gfx_camera_set_fov(int camera, float fov_deg) {
    GfxCamera *c = gfx_get(camera, GFX_OBJ_CAMERA);
    if (c) c->fov_deg = fov_deg > 0 ? fov_deg : 60.0f;
}

void gfx_camera_set_clip(int camera, float near, float far) {
    GfxCamera *c = gfx_get(camera, GFX_OBJ_CAMERA);
    if (c) {
        if (near > 0) c->near = near;
        if (far > c->near) c->far = far;
    }
}

/* --------------------------------------------------------------- scene */

int gfx_scene_create(void) {
    GfxScene *s = calloc(1, sizeof(GfxScene));
    if (!s) return -1;
    gfx_vec3_set(&s->ambient_color, 1, 1, 1);
    s->ambient_intensity = 0.3f;
    return gfx_alloc(GFX_OBJ_SCENE, s);
}

void gfx_scene_free(GfxScene *s) {
    if (!s) return;
    free(s->meshes); free(s->cameras); free(s->lights);
    free(s);
}

void gfx_scene_add_mesh(int scene, int mesh) {
    GfxScene *s = gfx_get(scene, GFX_OBJ_SCENE);
    if (!s || !gfx_get(mesh, GFX_OBJ_MESH)) return;
    if (s->mesh_count + 1 > s->mesh_cap) {
        size_t nc = s->mesh_cap ? s->mesh_cap * 2 : 8;
        int *nm = realloc(s->meshes, sizeof(int) * nc);
        if (!nm) return;
        s->meshes = nm; s->mesh_cap = nc;
    }
    s->meshes[s->mesh_count++] = mesh;
}

void gfx_scene_add_camera(int scene, int camera) {
    GfxScene *s = gfx_get(scene, GFX_OBJ_SCENE);
    if (!s || !gfx_get(camera, GFX_OBJ_CAMERA)) return;
    if (s->camera_count + 1 > s->camera_cap) {
        size_t nc = s->camera_cap ? s->camera_cap * 2 : 4;
        int *ncams = realloc(s->cameras, sizeof(int) * nc);
        if (!ncams) return;
        s->cameras = ncams; s->camera_cap = nc;
    }
    s->cameras[s->camera_count++] = camera;
}

void gfx_scene_add_light(int scene, int light) {
    GfxScene *s = gfx_get(scene, GFX_OBJ_SCENE);
    if (!s || !gfx_get(light, GFX_OBJ_LIGHT)) return;
    if (s->light_count + 1 > s->light_cap) {
        size_t nc = s->light_cap ? s->light_cap * 2 : 4;
        int *nl = realloc(s->lights, sizeof(int) * nc);
        if (!nl) return;
        s->lights = nl; s->light_cap = nc;
    }
    s->lights[s->light_count++] = light;
}

void gfx_scene_set_ambient(int scene, float r, float g, float b, float intensity) {
    GfxScene *s = gfx_get(scene, GFX_OBJ_SCENE);
    if (s) { gfx_vec3_set(&s->ambient_color, r, g, b); s->ambient_intensity = intensity; }
}

/* --------------------------------------------------------------- animation */

int gfx_animation_create(void) {
    GfxAnimation *a = calloc(1, sizeof(GfxAnimation));
    if (!a) return -1;
    return gfx_alloc(GFX_OBJ_ANIMATION, a);
}

void gfx_animation_free(GfxAnimation *a) {
    if (!a) return;
    free(a->pos.times); free(a->pos.xs); free(a->pos.ys); free(a->pos.zs);
    free(a->rot.times); free(a->rot.xs); free(a->rot.ys); free(a->rot.zs);
    free(a->scale.times); free(a->scale.xs); free(a->scale.ys); free(a->scale.zs);
    free(a);
}

static void kf_append(GfxKfTrack *t, float time, float x, float y, float z) {
    if (t->count + 1 > t->cap) {
        size_t nc = t->cap ? t->cap * 2 : 4;
        float *nx = realloc(t->times, sizeof(float) * nc);
        float *xx = realloc(t->xs, sizeof(float) * nc);
        float *yx = realloc(t->ys, sizeof(float) * nc);
        float *zx = realloc(t->zs, sizeof(float) * nc);
        if (!nx || !xx || !yx || !zx) return;
        t->times = nx; t->xs = xx; t->ys = yx; t->zs = zx; t->cap = nc;
    }
    t->times[t->count] = time;
    t->xs[t->count] = x; t->ys[t->count] = y; t->zs[t->count] = z;
    t->count++;
}

void gfx_animation_kf_position(int anim, float t, float x, float y, float z) {
    GfxAnimation *a = gfx_get(anim, GFX_OBJ_ANIMATION);
    if (a) kf_append(&a->pos, t, x, y, z);
}

void gfx_animation_kf_rotation(int anim, float t, float x, float y, float z) {
    GfxAnimation *a = gfx_get(anim, GFX_OBJ_ANIMATION);
    if (a) kf_append(&a->rot, t, x, y, z);
}

void gfx_animation_kf_scale(int anim, float t, float x, float y, float z) {
    GfxAnimation *a = gfx_get(anim, GFX_OBJ_ANIMATION);
    if (a) kf_append(&a->scale, t, x, y, z);
}

void gfx_animation_set_interpolation(int anim, int interp) {
    GfxAnimation *a = gfx_get(anim, GFX_OBJ_ANIMATION);
    if (a) a->interp = interp ? 1 : 0;
}

float gfx_animation_duration(int anim) {
    GfxAnimation *a = gfx_get(anim, GFX_OBJ_ANIMATION);
    if (!a) return 0.0f;
    float d = 0.0f;
    for (size_t i = 0; i < 3; i++) {
        const GfxKfTrack *tr = i == 0 ? &a->pos : (i == 1 ? &a->rot : &a->scale);
        for (size_t j = 0; j < tr->count; j++)
            if (tr->times[j] > d) d = tr->times[j];
    }
    return d;
}


/* Proper per-axis evaluation: tracks contain all three values interleaved? 
 * Simpler: keep separate x/y/z eval via index. Implement here: */
static float kf_smoothstep(float f) {
    return f * f * (3.0f - 2.0f * f);
}

static float kf_eval_axis(const GfxKfTrack *t, float time, int axis,
                          int interp) {
    const float *vals = axis == 0 ? t->xs : (axis == 1 ? t->ys : t->zs);
    if (t->count == 0) return 0.0f;
    if (t->count == 1 || time <= t->times[0]) return vals[0];
    if (time >= t->times[t->count - 1]) return vals[t->count - 1];
    size_t i = 0;
    while (i + 1 < t->count && t->times[i + 1] <= time) i++;
    float t0 = t->times[i], t1 = t->times[i + 1];
    if (t1 <= t0) return vals[i];
    float f = (time - t0) / (t1 - t0);
    if (interp == 1) f = kf_smoothstep(f);
    return vals[i] + (vals[i + 1] - vals[i]) * f;
}

void gfx_animation_eval3(const GfxAnimation *a, float t,
                         GfxVec3 *pos, GfxVec3 *rot, GfxVec3 *scl) {
    if (!a) { gfx_vec3_set(pos,0,0,0); gfx_vec3_set(rot,0,0,0); gfx_vec3_set(scl,1,1,1); return; }
    gfx_vec3_set(pos, 0.0f, 0.0f, 0.0f);
    gfx_vec3_set(rot, 0.0f, 0.0f, 0.0f);
    gfx_vec3_set(scl, 1.0f, 1.0f, 1.0f);
    if (a->pos.count > 0) {
        pos->x = kf_eval_axis(&a->pos, t, 0, a->interp);
        pos->y = kf_eval_axis(&a->pos, t, 1, a->interp);
        pos->z = kf_eval_axis(&a->pos, t, 2, a->interp);
    }
    if (a->rot.count > 0) {
        rot->x = kf_eval_axis(&a->rot, t, 0, a->interp);
        rot->y = kf_eval_axis(&a->rot, t, 1, a->interp);
        rot->z = kf_eval_axis(&a->rot, t, 2, a->interp);
    }
    if (a->scale.count > 0) {
        scl->x = kf_eval_axis(&a->scale, t, 0, a->interp);
        scl->y = kf_eval_axis(&a->scale, t, 1, a->interp);
        scl->z = kf_eval_axis(&a->scale, t, 2, a->interp);
    }
}

/* --------------------------------------------------------------- framebuffer */

int gfx_fb_create(int width, int height) {
    if (width <= 0 || height <= 0) return -1;
    GfxFramebuffer *fb = calloc(1, sizeof(GfxFramebuffer));
    if (!fb) return -1;
    fb->width = width; fb->height = height;
    size_t npix = (size_t)width * (size_t)height;
    fb->rgb = calloc(npix * 3, 1);
    fb->depth = malloc(sizeof(float) * npix);
    if (!fb->rgb || !fb->depth) { gfx_fb_free(fb); return -1; }
    return gfx_alloc(GFX_OBJ_FRAMEBUFFER, fb);
}

void gfx_fb_free(GfxFramebuffer *fb) {
    if (!fb) return;
    free(fb->rgb); free(fb->depth); free(fb);
}

void gfx_fb_clear(GfxFramebuffer *fb,
                  unsigned char r, unsigned char g, unsigned char b) {
    if (!fb) return;
    size_t npix = (size_t)fb->width * (size_t)fb->height;
    for (size_t i = 0; i < npix; i++) {
        fb->rgb[i*3+0] = r; fb->rgb[i*3+1] = g; fb->rgb[i*3+2] = b;
        fb->depth[i] = 1e30f;
    }
}

int gfx_fb_checksum(const GfxFramebuffer *fb) {
    if (!fb) return 0;
    unsigned long long h = 1469598103934665603ULL;
    size_t npix = (size_t)fb->width * (size_t)fb->height;
    for (size_t i = 0; i < npix * 3; i++) {
        h ^= (unsigned long long)fb->rgb[i];
        h *= 1099511628211ULL;
    }
    return (int)(h & 0x7fffffffLL);
}

int gfx_fb_non_background(const GfxFramebuffer *fb,
                          unsigned char r, unsigned char g, unsigned char b) {
    if (!fb) return 0;
    int count = 0;
    size_t npix = (size_t)fb->width * (size_t)fb->height;
    for (size_t i = 0; i < npix; i++) {
        if (fb->rgb[i*3+0] != r || fb->rgb[i*3+1] != g || fb->rgb[i*3+2] != b)
            count++;
    }
    return count;
}

int gfx_fb_get_pixel(const GfxFramebuffer *fb, int x, int y,
                     unsigned char out[3]) {
    if (!fb || x < 0 || x >= fb->width || y < 0 || y >= fb->height) return -1;
    size_t i = ((size_t)y * (size_t)fb->width + (size_t)x) * 3;
    out[0] = fb->rgb[i+0]; out[1] = fb->rgb[i+1]; out[2] = fb->rgb[i+2];
    return 0;
}

/* --------------------------------------------------------------- PPM */

int gfx_image_write_ppm(const GfxFramebuffer *fb, const char *path) {
    if (!fb || !path) { gfx_set_err("image_write_ppm: invalid arguments"); return -1; }
    FILE *f = fopen(path, "wb");
    if (!f) { gfx_set_err("image_write_ppm: cannot open file"); return -1; }
    if (fprintf(f, "P6\n%d %d\n255\n", fb->width, fb->height) < 0) {
        fclose(f); gfx_set_err("image_write_ppm: write header failed"); return -1;
    }
    size_t npix = (size_t)fb->width * (size_t)fb->height;
    if (fwrite(fb->rgb, 3, npix, f) != npix) {
        fclose(f); gfx_set_err("image_write_ppm: write pixels failed"); return -1;
    }
    if (fclose(f) != 0) { gfx_set_err("image_write_ppm: close failed"); return -1; }
    return 0;
}

/* --------------------------------------------------------------- PNG */

static unsigned png_crc_table[256];
static int png_crc_ready = 0;

static void png_crc_init(void) {
    for (unsigned n = 0; n < 256; n++) {
        unsigned c = n;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
        png_crc_table[n] = c;
    }
    png_crc_ready = 1;
}

static unsigned png_crc(const unsigned char *data, size_t len) {
    if (!png_crc_ready) png_crc_init();
    unsigned c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++)
        c = png_crc_table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static unsigned png_adler32(const unsigned char *data, size_t len) {
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < len; i++) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

static void png_write_u32(FILE *f, unsigned v) {
    unsigned char b[4] = {
        (unsigned char)(v >> 24), (unsigned char)(v >> 16),
        (unsigned char)(v >> 8), (unsigned char)v
    };
    fwrite(b, 1, 4, f);
}

static void png_chunk(FILE *f, const char *type,
                      const unsigned char *data, size_t len) {
    png_write_u32(f, (unsigned)len);
    fwrite(type, 1, 4, f);
    unsigned c = png_crc((const unsigned char *)type, 4);
    if (data && len) c = png_crc(data, len) ^ 0; /* recompute below properly */
    /* compute crc over type+data */
    c = 0xFFFFFFFFu;
    for (size_t i = 0; i < 4; i++) c = png_crc_table[(c ^ (unsigned char)type[i]) & 0xFF] ^ (c >> 8);
    if (data && len) {
        for (size_t i = 0; i < len; i++) c = png_crc_table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    }
    c ^= 0xFFFFFFFFu;
    png_write_u32(f, c);
    if (data && len) fwrite(data, 1, len, f);
}

static int png_idat_stored(FILE *f, const unsigned char *data, size_t len) {
    /* zlib header 0x78 0x01 (stored deflate) */
    static const unsigned char hdr[2] = {0x78, 0x01};
    fwrite(hdr, 1, 2, f);
    const size_t chunk_max = 65535;
    size_t off = 0;
    while (off < len) {
        size_t chunk = len - off;
        int final = (chunk <= chunk_max);
        if (!final) chunk = chunk_max;
        /* stored block header: 3 bits (BFINAL, BTYPE=00) then byte align */
        unsigned char hb = (unsigned char)(final ? 1 : 0);
        fputc(hb, f);
        unsigned short le = (unsigned short)chunk;
        unsigned short nle = (unsigned short)~le;
        fputc((unsigned char)(le & 0xFF), f);
        fputc((unsigned char)(le >> 8), f);
        fputc((unsigned char)(nle & 0xFF), f);
        fputc((unsigned char)(nle >> 8), f);
        fwrite(data + off, 1, chunk, f);
        off += chunk;
    }
    unsigned adl = png_adler32(data, len);
    png_write_u32(f, adl);
    return 0;
}

int gfx_image_write_png(const GfxFramebuffer *fb, const char *path) {
    if (!fb || !path) { gfx_set_err("image_write_png: invalid arguments"); return -1; }
    FILE *f = fopen(path, "wb");
    if (!f) { gfx_set_err("image_write_png: cannot open file"); return -1; }
    static const unsigned char sig[8] = {137,80,78,71,13,10,26,10};
    fwrite(sig, 1, 8, f);
    /* IHDR */
    {
        unsigned char ihdr[13];
        png_write_u32((FILE*)0, 0); /* noop */
        ihdr[0] = (unsigned char)(fb->width >> 24);
        ihdr[1] = (unsigned char)(fb->width >> 16);
        ihdr[2] = (unsigned char)(fb->width >> 8);
        ihdr[3] = (unsigned char)fb->width;
        ihdr[4] = (unsigned char)(fb->height >> 24);
        ihdr[5] = (unsigned char)(fb->height >> 16);
        ihdr[6] = (unsigned char)(fb->height >> 8);
        ihdr[7] = (unsigned char)fb->height;
        ihdr[8] = 8;  ihdr[9] = 2;  ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
        png_chunk(f, "IHDR", ihdr, 13);
    }
    /* IDAT: filtered rows (filter 0) */
    {
        size_t npix = (size_t)fb->width * (size_t)fb->height;
        size_t rowlen = (size_t)fb->width * 3 + 1;
        unsigned char *raw = malloc(rowlen * (size_t)fb->height);
        if (!raw) { fclose(f); gfx_set_err("image_write_png: out of memory"); return -1; }
        size_t off = 0;
        for (int y = 0; y < fb->height; y++) {
            raw[off++] = 0; /* filter none */
            for (int x = 0; x < fb->width; x++) {
                size_t i = ((size_t)y * (size_t)fb->width + (size_t)x) * 3;
                raw[off++] = fb->rgb[i+0];
                raw[off++] = fb->rgb[i+1];
                raw[off++] = fb->rgb[i+2];
            }
        }
        png_chunk(f, "IDAT", raw, off);
        free(raw);
    }
    /* IEND */
    png_chunk(f, "IEND", NULL, 0);
    if (fclose(f) != 0) { gfx_set_err("image_write_png: close failed"); return -1; }
    return 0;
}

/* --------------------------------------------------------------- renderer */

typedef struct {
    float sx, sy;      /* screen coords */
    float depth;       /* ndc z */
    float invw;        /* 1 / w_clip */
    float nx, ny, nz;  /* world normal (interpolated) */
    float wx, wy, wz;  /* world position (interpolated) */
    float u, v;        /* texcoord (interpolated) */
} GfxVertOut;

static float edge2(float x0, float y0, float x1, float y1,
                   float px, float py) {
    return (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
}

static void shade_pixel(GfxFramebuffer *fb, int x, int y,
                        const GfxVertOut *a, const GfxVertOut *b,
                        const GfxVertOut *c,
                        float w0, float w1, float w2,
                        const GfxScene *scene,
                        const GfxVec3 *cam_pos,
                        const GfxMaterial *mat) {
    (void)fb;
    /* perspective-correct attributes */
    float invw = w0 * a->invw + w1 * b->invw + w2 * c->invw;
    if (invw <= 0.0f) return;
    float oow = 1.0f / invw;
    GfxVec3 n;
    n.x = (w0 * a->nx * a->invw + w1 * b->nx * b->invw + w2 * c->nx * c->invw) * oow;
    n.y = (w0 * a->ny * a->invw + w1 * b->ny * b->invw + w2 * c->ny * c->invw) * oow;
    n.z = (w0 * a->nz * a->invw + w1 * b->nz * b->invw + w2 * c->nz * c->invw) * oow;
    gfx_vec3_norm(&n, &n);
    float uu = (w0 * a->u * a->invw + w1 * b->u * b->invw + w2 * c->u * c->invw) * oow;
    float vv = (w0 * a->v * a->invw + w1 * b->v * b->invw + w2 * c->v * c->invw) * oow;
    /* world position (interpolated) */
    float out_wx = (w0 * a->wx * a->invw + w1 * b->wx * b->invw + w2 * c->wx * c->invw) * oow;
    float out_wy = (w0 * a->wy * a->invw + w1 * b->wy * b->invw + w2 * c->wy * c->invw) * oow;
    float out_wz = (w0 * a->wz * a->invw + w1 * b->wz * b->invw + w2 * c->wz * c->invw) * oow;

    GfxVec3 base = mat ? mat->base : (GfxVec3){1,1,1};
    float amb = mat ? mat->ambient : 0.2f;
    float dif = mat ? mat->diffuse : 0.8f;
    int tex = mat ? mat->texture : -1;

    /* texture color */
    GfxVec3 tcol = {1,1,1};
    if (tex >= 0) {
        const GfxTexture *t = gfx_get(tex, GFX_OBJ_TEXTURE);
        if (t) {
            float tu = uu * mat->uv_scale, tv = vv * mat->uv_scale;
            gfx_texture_sample(t, tu, tv, (float[3]){tcol.x,tcol.y,tcol.z});
            tcol.x = ((float[3]){tcol.x,tcol.y,tcol.z})[0];
            tcol.y = ((float[3]){tcol.x,tcol.y,tcol.z})[1];
            tcol.z = ((float[3]){tcol.x,tcol.y,tcol.z})[2];
        }
    }

    /* lighting: ambient */
    GfxVec3 acc;
    gfx_vec3_set(&acc,
        scene->ambient_color.x * scene->ambient_intensity * amb,
        scene->ambient_color.y * scene->ambient_intensity * amb,
        scene->ambient_color.z * scene->ambient_intensity * amb);

    /* view direction (from pixel to camera) */
    GfxVec3 view_dir;
    gfx_vec3_set(&view_dir, cam_pos->x - out_wx,
                     cam_pos->y - out_wy,
                     cam_pos->z - out_wz);
    gfx_vec3_norm(&view_dir, &view_dir);

    /* lights */
    for (size_t i = 0; i < scene->light_count; i++) {
        const GfxLight *l = gfx_get(scene->lights[i], GFX_OBJ_LIGHT);
        if (!l) continue;

        if (l->type == GFX_LIGHT_DIRECTIONAL) {
            GfxVec3 ldir = l->direction;
            gfx_vec3_norm(&ldir, &ldir);
            float diff = gfx_vec3_dot(&n, &ldir);
            if (diff < 0.0f) diff = 0.0f;
            acc.x += l->color.x * l->intensity * diff * dif;
            acc.y += l->color.y * l->intensity * diff * dif;
            acc.z += l->color.z * l->intensity * diff * dif;

            /* specular */
            if (mat && mat->specular > 0.0f) {
                GfxVec3 reflect;
                gfx_vec3_set(&reflect, -2.0f * diff * ldir.x + n.x,
                                 -2.0f * diff * ldir.y + n.y,
                                 -2.0f * diff * ldir.z + n.z);
                gfx_vec3_norm(&reflect, &reflect);
                float spec = gfx_vec3_dot(&reflect, &view_dir);
                if (spec < 0.0f) spec = 0.0f;
                spec = powf(spec, mat->shininess);
                acc.x += l->color.x * l->intensity * spec * mat->specular;
                acc.y += l->color.y * l->intensity * spec * mat->specular;
                acc.z += l->color.z * l->intensity * spec * mat->specular;
            }
        }
        else if (l->type == GFX_LIGHT_POINT || l->type == GFX_LIGHT_SPOT) {
            GfxVec3 ldir;
            gfx_vec3_set(&ldir, l->position.x - out_wx,
                             l->position.y - out_wy,
                             l->position.z - out_wz);
            float dist = gfx_vec3_len(&ldir);
            gfx_vec3_norm(&ldir, &ldir);

            float diff = gfx_vec3_dot(&n, &ldir);
            if (diff < 0.0f) diff = 0.0f;

            /* attenuation */
            float att = 1.0f;
            if (l->type == GFX_LIGHT_POINT || l->type == GFX_LIGHT_SPOT) {
                float denom = l->att_constant + l->att_linear * dist
                            + l->att_quadratic * dist * dist;
                if (denom > 0.0f) att = 1.0f / denom;
            }

            /* spot light cone */
            float spot = 1.0f;
            if (l->type == GFX_LIGHT_SPOT) {
                GfxVec3 spot_dir; gfx_vec3_norm(&spot_dir, &l->direction);
                float cos_ang = gfx_vec3_dot(&ldir, &spot_dir);
                float cos_cutoff = cosf(l->spot_cutoff * (float)M_PI / 180.0f);
                float cos_outer = cosf(l->spot_outer_cutoff * (float)M_PI / 180.0f);
                if (cos_ang < cos_outer) spot = 0.0f;
                else if (cos_ang < cos_cutoff) {
                    spot = (cos_ang - cos_outer) / (cos_cutoff - cos_outer);
                }
            }

            float contrib = diff * att * spot;
            acc.x += l->color.x * l->intensity * contrib * dif;
            acc.y += l->color.y * l->intensity * contrib * dif;
            acc.z += l->color.z * l->intensity * contrib * dif;

            /* specular */
            if (mat && mat->specular > 0.0f && diff > 0.0f) {
                GfxVec3 reflect;
                gfx_vec3_set(&reflect, -2.0f * diff * ldir.x + n.x,
                                 -2.0f * diff * ldir.y + n.y,
                                 -2.0f * diff * ldir.z + n.z);
                gfx_vec3_norm(&reflect, &reflect);
                float spec = gfx_vec3_dot(&reflect, &view_dir);
                if (spec < 0.0f) spec = 0.0f;
                spec = powf(spec, mat->shininess);
                acc.x += l->color.x * l->intensity * spec * att * spot * mat->specular;
                acc.y += l->color.y * l->intensity * spec * att * spot * mat->specular;
                acc.z += l->color.z * l->intensity * spec * att * spot * mat->specular;
            }
        }
    }

    /* apply base color and texture */
    acc.x *= base.x * tcol.x;
    acc.y *= base.y * tcol.y;
    acc.z *= base.z * tcol.z;
    if (acc.x < 0) acc.x = 0; if (acc.x > 1) acc.x = 1;
    if (acc.y < 0) acc.y = 0; if (acc.y > 1) acc.y = 1;
    if (acc.z < 0) acc.z = 0; if (acc.z > 1) acc.z = 1;

    size_t i = ((size_t)y * (size_t)fb->width + (size_t)x) * 3;
    fb->rgb[i+0] = (unsigned char)(acc.x * 255.0f + 0.5f);
    fb->rgb[i+1] = (unsigned char)(acc.y * 255.0f + 0.5f);
    fb->rgb[i+2] = (unsigned char)(acc.z * 255.0f + 0.5f);
}

static int gfx_raster_triangle(GfxFramebuffer *fb,
                               const GfxVertOut *va, const GfxVertOut *vb,
                               const GfxVertOut *vc,
                               const GfxScene *scene,
                               const GfxVec3 *cam_pos,
                               const GfxMaterial *mat) {
    float x0 = va->sx, y0 = va->sy;
    float x1 = vb->sx, y1 = vb->sy;
    float x2 = vc->sx, y2 = vc->sy;

    float area = edge2(x0, y0, x1, y1, x2, y2);
    if (area == 0.0f) return 0;
    int cull = (area < 0.0f); /* backface if area negative (CCW front) */

    int minx = (int)floorf(x0); if (x1 < minx) minx = (int)floorf(x1);
    if (x2 < minx) minx = (int)floorf(x2);
    int miny = (int)floorf(y0); if (y1 < miny) miny = (int)floorf(y1);
    if (y2 < miny) miny = (int)floorf(y2);
    int maxx = (int)ceilf(x0); if (x1 > maxx) maxx = (int)ceilf(x1);
    if (x2 > maxx) maxx = (int)ceilf(x2);
    int maxy = (int)ceilf(y0); if (y1 > maxy) maxy = (int)ceilf(y1);
    if (y2 > maxy) maxy = (int)ceilf(y2);

    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > fb->width) maxx = fb->width;
    if (maxy > fb->height) maxy = fb->height;

    int drawn = 0;
    for (int y = miny; y < maxy; y++) {
        for (int x = minx; x < maxx; x++) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            float e0 = edge2(x1, y1, x2, y2, px, py);
            float e1 = edge2(x2, y2, x0, y0, px, py);
            float e2_ = edge2(x0, y0, x1, y1, px, py);
            int inside;
            if (cull) inside = (e0 <= 0.0f && e1 <= 0.0f && e2_ <= 0.0f);
            else inside = (e0 >= 0.0f && e1 >= 0.0f && e2_ >= 0.0f);
            if (!inside) continue;
            float w0 = e0 / area;
            float w1 = e1 / area;
            float w2 = e2_ / area;
            float depth = w0 * va->depth + w1 * vb->depth + w2 * vc->depth;
            size_t idx = ((size_t)y * (size_t)fb->width + (size_t)x);
            if (depth < fb->depth[idx]) {
                fb->depth[idx] = depth;
                shade_pixel(fb, x, y, va, vb, vc, w0, w1, w2, scene, cam_pos, mat);
                drawn++;
            }
        }
    }
    return drawn;
}

static void transform_vertex(GfxVertOut *out,
                             const GfxVertex *v,
                             const GfxMat4 *model,
                             const GfxMat4 *view,
                             const GfxMat4 *proj,
                             const GfxMat4 *normal_matrix,
                             int width, int height) {
    GfxVec3 p; gfx_vec3_set(&p, v->x, v->y, v->z);
    gfx_mat4_transform_vec3(&p, model, &p);
    out->wx = p.x; out->wy = p.y; out->wz = p.z;
    GfxVec3 pv; gfx_mat4_transform_vec3(&pv, view, &p);
    /* apply projection manually */
    float x = pv.x, y = pv.y, z = pv.z;
    float cx = proj->m[0]*x + proj->m[4]*y + proj->m[8]*z + proj->m[12];
    float cy = proj->m[1]*x + proj->m[5]*y + proj->m[9]*z + proj->m[13];
    float cz = proj->m[2]*x + proj->m[6]*y + proj->m[10]*z + proj->m[14];
    float cw = proj->m[3]*x + proj->m[7]*y + proj->m[11]*z + proj->m[15];
    if (cw == 0.0f) cw = 1e-6f;
    float ndc_x = cx / cw, ndc_y = cy / cw, ndc_z = cz / cw;
    out->sx = (ndc_x + 1.0f) * 0.5f * (float)width;
    out->sy = (1.0f - ndc_y) * 0.5f * (float)height;
    out->depth = ndc_z;
    out->invw = 1.0f / cw;
    /* world normal */
    GfxVec3 wn; gfx_mat4_transform_vec3_no_translation(&wn, normal_matrix, &(GfxVec3){v->nx, v->ny, v->nz});
    out->nx = wn.x; out->ny = wn.y; out->nz = wn.z;
    out->u = v->u; out->v = v->v;
}

int gfx_render_cpu_impl(GfxScene *scene, GfxCamera *camera, GfxFramebuffer *fb, float t) {
    if (!scene || !camera || !fb) { gfx_set_err("gfx_render: invalid arguments"); return -1; }
    gfx_fb_clear(fb, GFX_BG_R, GFX_BG_G, GFX_BG_B);

    float aspect = (float)fb->width / (float)fb->height;
    if (aspect <= 0.0f) aspect = 1.0f;

    /* view matrix */
    GfxMat4 view; gfx_mat4_identity(&view);
    if (camera->has_lookat) {
        GfxVec3 up; gfx_vec3_set(&up, 0, 1, 0);
        gfx_mat4_look_at(&view, &camera->position, &camera->lookat_center, &up);
    } else {
        GfxMat4 r; gfx_mat4_identity(&r);
        gfx_mat4_rotate_x(&r, camera->rotation.x);
        gfx_mat4_rotate_y(&r, camera->rotation.y);
        gfx_mat4_rotate_z(&r, camera->rotation.z);
        GfxMat4 tmat; gfx_mat4_identity(&tmat);
        gfx_mat4_translate(&tmat, -camera->position.x, -camera->position.y, -camera->position.z);
        gfx_mat4_mul(&view, &r, &tmat);
    }

    /* projection */
    GfxMat4 proj;
    if (camera->proj == GFX_CAM_PERSP)
        gfx_mat4_perspective(&proj, camera->fov_deg, aspect, camera->near, camera->far);
    else
        gfx_mat4_orthographic(&proj, camera->size, aspect, camera->near, camera->far);

    int triangles_drawn = 0;
    int triangles_culled = 0;

    for (size_t mi = 0; mi < scene->mesh_count; mi++) {
        GfxMesh *m = gfx_get(scene->meshes[mi], GFX_OBJ_MESH);
        if (!m) continue;
        /* animation */
        GfxVec3 apos, arot, ascl;
        gfx_vec3_set(&apos, 0, 0, 0);
        gfx_vec3_set(&arot, 0, 0, 0);
        gfx_vec3_set(&ascl, 1, 1, 1);
        if (m->animation >= 0) {
            const GfxAnimation *a = gfx_get(m->animation, GFX_OBJ_ANIMATION);
            if (a) {
                gfx_animation_eval3(a, t, &apos, &arot, &ascl);
            }
        }
        GfxVec3 pos; gfx_vec3_set(&pos,
            m->position.x + apos.x, m->position.y + apos.y, m->position.z + apos.z);
        GfxVec3 rot; gfx_vec3_set(&rot,
            m->rotation.x + arot.x, m->rotation.y + arot.y, m->rotation.z + arot.z);
        GfxVec3 scl; gfx_vec3_set(&scl,
            m->scale.x * ascl.x, m->scale.y * ascl.y, m->scale.z * ascl.z);

        GfxMat4 model; gfx_mat4_identity(&model);
        gfx_mat4_translate(&model, pos.x, pos.y, pos.z);
        gfx_mat4_rotate_x(&model, rot.x);
        gfx_mat4_rotate_y(&model, rot.y);
        gfx_mat4_rotate_z(&model, rot.z);
        gfx_mat4_scale(&model, scl.x, scl.y, scl.z);

        GfxMat4 nm; gfx_mat4_inverse3(&model, &nm);

        const GfxMaterial *mat = NULL;
        if (m->material >= 0)
            mat = gfx_get(m->material, GFX_OBJ_MATERIAL);

        for (size_t ti = 0; ti < m->tri_count; ti++) {
            const GfxTriangle *tri = &m->tris[ti];
            const GfxVertex *va = &m->verts[tri->a];
            const GfxVertex *vb = &m->verts[tri->b];
            const GfxVertex *vc = &m->verts[tri->c];

            GfxVertOut ta, tb, tc;
            transform_vertex(&ta, va, &model, &view, &proj, &nm, fb->width, fb->height);
            transform_vertex(&tb, vb, &model, &view, &proj, &nm, fb->width, fb->height);
            transform_vertex(&tc, vc, &model, &view, &proj, &nm, fb->width, fb->height);
            /* clip against near and far planes in view space. Simplify: skip
             * triangles fully behind near plane using z test after transform.
             * We already projected; use depth bounds as conservative cull. */
            if (ta.depth > camera->far || tb.depth > camera->far || tc.depth > camera->far) {
                triangles_culled++; continue;
            }
            if (ta.depth < -camera->near || tb.depth < -camera->near || tc.depth < -camera->near) {
                /* near-plane clip not implemented; drop */
                triangles_culled++; continue;
            }
            if (m->culling) {
                float area = edge2(ta.sx, ta.sy, tb.sx, tb.sy, tc.sx, tc.sy);
                if (area < 0.0f) { triangles_culled++; continue; }
            }

            triangles_drawn += gfx_raster_triangle(fb, &ta, &tb, &tc, scene,
                                                    &camera->position, mat);
        }
    }
    return triangles_drawn;
}

/* --------------------------------------------------------------- renderer backend abstraction */

struct GfxRendererBackend {
    GfxRendererBackendType type;
    int (*render)(GfxScene *, GfxCamera *, GfxFramebuffer *, float);
};

static int gfx_render_cpu_dispatch(GfxScene *scene, GfxCamera *camera,
                                   GfxFramebuffer *fb, float t) {
    return gfx_render_cpu_impl(scene, camera, fb, t);
}

GfxRendererBackend *gfx_renderer_backend_create(GfxRendererBackendType type) {
    if (type == GFX_RENDER_BACKEND_CPU) {
        GfxRendererBackend *b = calloc(1, sizeof(GfxRendererBackend));
        if (!b) return NULL;
        b->type = GFX_RENDER_BACKEND_CPU;
        b->render = gfx_render_cpu_dispatch;
        return b;
    }
    if (type == GFX_RENDER_BACKEND_VULKAN) {
#ifdef GFX_HAVE_VULKAN
        /* Vulkan backend created in gfx_renderer_vulkan.c */
        extern GfxRendererBackend *gfx_renderer_vulkan_create(void);
        return gfx_renderer_vulkan_create();
#else
        return NULL;
#endif
    }
    return NULL;
}

void gfx_renderer_backend_destroy(GfxRendererBackend *backend) {
    if (!backend) return;
    free(backend);
}

int gfx_renderer_backend_available(GfxRendererBackendType type) {
    if (type == GFX_RENDER_BACKEND_CPU) return 1;
    if (type == GFX_RENDER_BACKEND_VULKAN) {
#ifdef GFX_HAVE_VULKAN
        extern int gfx_renderer_vulkan_available(void);
        return gfx_renderer_vulkan_available();
#else
        return 0;
#endif
    }
    return 0;
}

const char *gfx_renderer_backend_name(GfxRendererBackendType type) {
    switch (type) {
        case GFX_RENDER_BACKEND_CPU: return "CPU software renderer";
        case GFX_RENDER_BACKEND_VULKAN: return "Vulkan GPU renderer";
        default: return "unknown";
    }
}

int gfx_render_backend(GfxRendererBackend *backend,
                       GfxScene *scene, GfxCamera *camera,
                       GfxFramebuffer *fb, float t) {
    if (!backend || !backend->render) { gfx_set_err("gfx_render_backend: invalid backend"); return -1; }
    if (!scene || !camera || !fb) { gfx_set_err("gfx_render_backend: invalid arguments"); return -1; }
    return backend->render(scene, camera, fb, t);
}

int gfx_render(GfxScene *scene, GfxCamera *camera, GfxFramebuffer *fb, float t) {
    GfxRendererBackend *b = gfx_renderer_backend_create(GFX_RENDER_BACKEND_CPU);
    if (!b) { gfx_set_err("gfx_render: cannot create CPU backend"); return -1; }
    int rc = gfx_render_backend(b, scene, camera, fb, t);
    gfx_renderer_backend_destroy(b);
    return rc;
}

/* --------------------------------------------------------------- video */

static int dir_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int recursive_remove(const char *path) {
    DIR *d = opendir(path);
    if (!d) return remove(path) == 0 ? 0 : -1;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char child[4096];
        snprintf(child, sizeof(child), "%s/%s", path, e->d_name);
        if (recursive_remove(child) != 0) { closedir(d); return -1; }
    }
    closedir(d);
    return rmdir(path) == 0 ? 0 : -1;
}

static int find_executable(const char *name, char *out, size_t outsz) {
    const char *path = getenv("PATH");
    if (!path) path = "/usr/bin:/bin";
    char buf[4096];
    snprintf(buf, sizeof(buf), "%s", path);
    char *tok = strtok(buf, ":");
    while (tok) {
        char cand[4096];
        snprintf(cand, sizeof(cand), "%s/%s", tok, name);
        struct stat st;
        if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0111)) {
            if (out) snprintf(out, outsz, "%s", cand);
            return 1;
        }
        tok = strtok(NULL, ":");
    }
    return 0;
}

int gfx_ffmpeg_available(void) {
    char out[4096];
    return find_executable("ffmpeg", out, sizeof(out));
}

int gfx_video_export(GfxScene *scene, GfxCamera *camera,
                     const char *path,
                     int width, int height,
                     int fps, float duration) {
    if (!scene || !camera || !path) { gfx_set_err("gfx_video_export: invalid arguments"); return -1; }
    if (width <= 0 || height <= 0 || fps <= 0 || duration <= 0.0f) {
        gfx_set_err("gfx_video_export: invalid resolution/fps/duration"); return -1;
    }
    char ffmpeg_path[4096];
    if (!find_executable("ffmpeg", ffmpeg_path, sizeof(ffmpeg_path))) {
        gfx_set_err("gfx_video_export: ffmpeg not found on PATH");
        return -1;
    }
    /* temp dir for frames */
    char tmpl[4096];
    const char *tmpdir = getenv("TMPDIR");
    if (!tmpdir || !*tmpdir) tmpdir = "/tmp";
    snprintf(tmpl, sizeof(tmpl), "%s/camelthon-gfx-XXXXXX", tmpdir);
    char *td = mkdtemp(tmpl);
    if (!td) { gfx_set_err("gfx_video_export: cannot create temp dir"); return -1; }
    int ok = 0;
    int frames = (int)(duration * (float)fps + 0.5f);
    if (frames < 1) frames = 1;

    GfxFramebuffer *fb = calloc(1, sizeof(GfxFramebuffer));
    if (!fb) { recursive_remove(td); gfx_set_err("gfx_video_export: out of memory"); return -1; }
    fb->width = width; fb->height = height;
    size_t npix = (size_t)width * (size_t)height;
    fb->rgb = calloc(npix * 3, 1);
    fb->depth = malloc(sizeof(float) * npix);
    if (!fb->rgb || !fb->depth) {
        free(fb->rgb); free(fb->depth); free(fb);
        recursive_remove(td);
        gfx_set_err("gfx_video_export: out of memory"); return -1;
    }

    unsigned long long frame_hash = 1469598103934665603ULL;

    for (int i = 0; i < frames; i++) {
        float t = (float)i / (float)fps;
        gfx_fb_clear(fb, GFX_BG_R, GFX_BG_G, GFX_BG_B);
        if (gfx_render(scene, camera, fb, t) < 0) {
            gfx_set_err("gfx_video_export: render failed");
            goto cleanup;
        }
        char fpath[4096];
        snprintf(fpath, sizeof(fpath), "%s/frame_%04d.ppm", td, i);
        if (gfx_image_write_ppm(fb, fpath) != 0) {
            /* error already set */
            goto cleanup;
        }
        /* fold frame pixels into running hash for determinism reporting */
        for (size_t j = 0; j < npix * 3; j++) {
            frame_hash ^= (unsigned long long)fb->rgb[j];
            frame_hash *= 1099511628211ULL;
        }
    }

    /* build ffmpeg command */
    char args[4096];
    int n = snprintf(args, sizeof(args),
        "%s -y -hide_banner -loglevel error -framerate %d -i \"%s/frame_%%04d.ppm\" "
        "-c:v mpeg4 -q:v 2 -r %d \"%s\"",
        ffmpeg_path, fps, td, fps, path);
    if (n < 0 || n >= (int)sizeof(args)) {
        gfx_set_err("gfx_video_export: command too long"); goto cleanup;
    }

    pid_t pid = fork();
    if (pid < 0) { gfx_set_err("gfx_video_export: fork failed"); goto cleanup; }
    if (pid == 0) {
        /* child: redirect stderr to log file in temp dir */
        char log[4096];
        snprintf(log, sizeof(log), "%s/ffmpeg.log", td);
        int fd = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) { dup2(fd, STDERR_FILENO); close(fd); }
        /* use /bin/sh -c for argument parsing simplicity */
        execl("/bin/sh", "sh", "-c", args, (char*)NULL);
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    int exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;

    /* check output file exists and non-empty */
    struct stat st;
    int file_ok = stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;

    if (exit_code != 0 || !file_ok) {
        char log[4096];
        snprintf(log, sizeof(log), "%s/ffmpeg.log", td);
        FILE *lf = fopen(log, "r");
        if (lf) {
            char line[512];
            snprintf(gfx_err_msg, sizeof(gfx_err_msg),
                     "gfx_video_export: ffmpeg failed (exit %d)", exit_code);
            size_t used = strlen(gfx_err_msg);
            while (fgets(line, sizeof(line), lf) && used + 1 < sizeof(gfx_err_msg)) {
                size_t l = strlen(line);
                if (used + l < sizeof(gfx_err_msg) - 1) {
                    memcpy(gfx_err_msg + used, line, l); used += l;
                    gfx_err_msg[used] = '\0';
                }
            }
            fclose(lf);
        } else {
            snprintf(gfx_err_msg, sizeof(gfx_err_msg),
                     "gfx_video_export: ffmpeg failed (exit %d)", exit_code);
        }
        goto cleanup;
    }

    ok = 1;

cleanup:
    free(fb->rgb); free(fb->depth); free(fb);
    recursive_remove(td);
    if (!ok) return -1;
    snprintf(gfx_err_msg, sizeof(gfx_err_msg), "");
    return (int)(frame_hash & 0x7fffffffLL); /* checksum-ish return */
}
