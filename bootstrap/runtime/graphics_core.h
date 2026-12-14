#ifndef CAMELTHON_GFX_CORE_H
#define CAMELTHON_GFX_CORE_H

#include <stddef.h>

#define GFX_DEFAULT_NEAR 0.1f
#define GFX_DEFAULT_FAR 100.0f
#define GFX_BG_R 16u
#define GFX_BG_G 20u
#define GFX_BG_B 24u

/* Opaque handle-based graphics core shared by interpreter and native runtime.
 * Handles are small integers (1-based). 0 is always invalid.
 */

typedef enum {
    GFX_OBJ_SCENE,
    GFX_OBJ_MESH,
    GFX_OBJ_CAMERA,
    GFX_OBJ_MATERIAL,
    GFX_OBJ_TEXTURE,
    GFX_OBJ_LIGHT,
    GFX_OBJ_ANIMATION,
    GFX_OBJ_FRAMEBUFFER,
    GFX_OBJ_COUNT
} GfxObjType;

/* Allocate a slot and store ptr. Returns handle >= 1, or -1 on failure. */
int gfx_alloc(GfxObjType type, void *ptr);

/* Look up a handle; returns NULL if invalid or wrong type. */
void *gfx_get(int handle, GfxObjType type);

/* Free a slot (caller owns ptr lifetime; scenes/meshes/etc. have their own
 * free functions that should be called first when applicable). */
void gfx_free_handle(int handle);

/* ---- math ---- */

typedef struct { float x, y, z; } GfxVec3;
typedef struct { float m[16]; } GfxMat4;

void gfx_vec3_set(GfxVec3 *v, float x, float y, float z);
void gfx_vec3_add(GfxVec3 *dst, const GfxVec3 *a, const GfxVec3 *b);
void gfx_vec3_sub(GfxVec3 *dst, const GfxVec3 *a, const GfxVec3 *b);
float gfx_vec3_dot(const GfxVec3 *a, const GfxVec3 *b);
void gfx_vec3_cross(GfxVec3 *dst, const GfxVec3 *a, const GfxVec3 *b);
float gfx_vec3_len(const GfxVec3 *v);
void gfx_vec3_norm(GfxVec3 *dst, const GfxVec3 *v);

void gfx_mat4_identity(GfxMat4 *m);
void gfx_mat4_translate(GfxMat4 *m, float x, float y, float z);
void gfx_mat4_rotate_x(GfxMat4 *m, float deg);
void gfx_mat4_rotate_y(GfxMat4 *m, float deg);
void gfx_mat4_rotate_z(GfxMat4 *m, float deg);
void gfx_mat4_scale(GfxMat4 *m, float x, float y, float z);
void gfx_mat4_mul(GfxMat4 *dst, const GfxMat4 *a, const GfxMat4 *b);
void gfx_mat4_perspective(GfxMat4 *m, float fov_deg, float aspect,
                          float near, float far);
void gfx_mat4_orthographic(GfxMat4 *m, float size, float aspect,
                           float near, float far);
void gfx_mat4_look_at(GfxMat4 *m,
                      const GfxVec3 *eye, const GfxVec3 *center,
                      const GfxVec3 *up);
void gfx_mat4_transform_vec3(GfxVec3 *dst, const GfxMat4 *m,
                             const GfxVec3 *v);
void gfx_mat4_transform_vec3_no_translation(GfxVec3 *dst,
                                            const GfxMat4 *m,
                                            const GfxVec3 *v);
int gfx_mat4_inverse3(const GfxMat4 *m, GfxMat4 *inv); /* upper-left 3x3 */

/* ---- geometry/mesh ---- */

typedef struct {
    float x, y, z;       /* position */
    float nx, ny, nz;    /* normal */
    float u, v;          /* texture coordinate */
} GfxVertex;

typedef struct {
    int a, b, c;
} GfxTriangle;

typedef struct {
    GfxVertex *verts;
    size_t vert_count;
    GfxTriangle *tris;
    size_t tri_count;
    /* instance transform */
    GfxVec3 position;
    GfxVec3 rotation; /* degrees */
    GfxVec3 scale;
    int material;     /* handle, -1 = none */
    int animation;    /* handle, -1 = none */
    int culling;      /* 1 = backface culling on */
    int lighting;     /* 1 = lighting on */
} GfxMesh;

int gfx_mesh_create_cube(float size);
int gfx_mesh_create_plane(float size);
int gfx_mesh_create_sphere(float radius, int segments);
int gfx_mesh_create_custom(const float *positions, const float *normals,
                           const float *uvs, size_t vert_count,
                           const int *indices, size_t tri_count);
int gfx_mesh_load_obj(const char *path);
int gfx_mesh_load_gltf(const char *path);
void gfx_mesh_free(GfxMesh *m);
void gfx_mesh_set_position(int mesh, float x, float y, float z);
void gfx_mesh_set_rotation(int mesh, float x, float y, float z);
void gfx_mesh_set_scale(int mesh, float x, float y, float z);
void gfx_mesh_set_material(int mesh, int material);
void gfx_mesh_set_animation(int mesh, int animation);
void gfx_mesh_set_culling(int mesh, int on);
void gfx_mesh_set_lighting(int mesh, int on);

/* ---- material ---- */

typedef struct {
    GfxVec3 base;
    float ambient;
    float diffuse;
    float specular;   /* specular strength */
    float shininess;  /* specular exponent (Phong) */
    int texture; /* handle, -1 = none */
    float uv_scale;
} GfxMaterial;

int gfx_material_create(float r, float g, float b,
                        float ambient, float diffuse,
                        float specular, float shininess);
void gfx_material_free(GfxMaterial *mat);
void gfx_material_set_texture(int material, int texture);
void gfx_material_set_uv_scale(int material, float scale);

/* ---- texture (procedural + image) ---- */

typedef enum {
    GFX_TEX_SOLID,
    GFX_TEX_CHECKER,
    GFX_TEX_IMAGE
} GfxTexType;

typedef enum {
    GFX_FILTER_NEAREST,
    GFX_FILTER_BILINEAR
} GfxFilter;

typedef enum {
    GFX_WRAP_REPEAT,
    GFX_WRAP_CLAMP,
    GFX_WRAP_MIRROR
} GfxWrap;

typedef struct {
    GfxTexType type;
    GfxVec3 color_a;
    GfxVec3 color_b;
    float scale;
    /* image texture */
    int width, height;
    unsigned char *pixels; /* width*height*3 RGB */
    int has_image;
    GfxFilter filter;
    GfxWrap wrap_s, wrap_t;
} GfxTexture;

int gfx_texture_solid(float r, float g, float b);
int gfx_texture_checker(float r1, float g1, float b1,
                        float r2, float g2, float b2,
                        float scale);
int gfx_texture_load_png(const char *path);
int gfx_texture_load_jpeg(const char *path);
void gfx_texture_set_filter(int texture, int filter);
void gfx_texture_set_wrap(int texture, int wrap_s, int wrap_t);
void gfx_texture_free(GfxTexture *t);
void gfx_texture_sample(const GfxTexture *t, float u, float v,
                        float out[3]);

/* ---- lighting ---- */

typedef enum {
    GFX_LIGHT_AMBIENT,
    GFX_LIGHT_DIRECTIONAL,
    GFX_LIGHT_POINT,
    GFX_LIGHT_SPOT
} GfxLightType;

typedef struct {
    GfxLightType type;
    GfxVec3 color;
    float intensity;
    /* Position (for point/spot), direction (for directional/spot) */
    GfxVec3 position;
    GfxVec3 direction;
    /* Attenuation for point/spot: 1 / (constant + linear*d + quadratic*d^2) */
    float att_constant, att_linear, att_quadratic;
    /* Spot light cone angles (degrees) */
    float spot_cutoff, spot_outer_cutoff;
} GfxLight;

int gfx_light_ambient(float r, float g, float b, float intensity);
int gfx_light_directional(float dx, float dy, float dz,
                          float r, float g, float b, float intensity);
int gfx_light_point(float x, float y, float z,
                    float r, float g, float b, float intensity);
int gfx_light_spot(float x, float y, float z,
                   float dx, float dy, float dz,
                   float r, float g, float b, float intensity);
void gfx_light_free(GfxLight *l);

/* ---- camera ---- */

typedef enum {
    GFX_CAM_PERSP,
    GFX_CAM_ORTHO
} GfxCamProj;

typedef struct {
    GfxCamProj proj;
    float fov_deg;   /* perspective */
    float size;      /* orthographic height */
    float aspect;
    float near, far;
    GfxVec3 position;
    GfxVec3 rotation; /* degrees */
    int has_lookat;
    GfxVec3 lookat_center;
} GfxCamera;

int gfx_camera_create_perspective(float fov_deg, float near, float far);
int gfx_camera_create_orthographic(float size, float near, float far);
void gfx_camera_free(GfxCamera *c);
void gfx_camera_set_position(int camera, float x, float y, float z);
void gfx_camera_set_rotation(int camera, float x, float y, float z);
void gfx_camera_look_at(int camera, float ex, float ey, float ez,
                        float tx, float ty, float tz);
void gfx_camera_set_fov(int camera, float fov_deg);
void gfx_camera_set_clip(int camera, float near, float far);

/* ---- scene ---- */

typedef struct {
    int *meshes;
    size_t mesh_count, mesh_cap;
    int *cameras;
    size_t camera_count, camera_cap;
    int *lights;
    size_t light_count, light_cap;
    GfxVec3 ambient_color;
    float ambient_intensity;
} GfxScene;

int gfx_scene_create(void);
void gfx_scene_free(GfxScene *s);
void gfx_scene_add_mesh(int scene, int mesh);
void gfx_scene_add_camera(int scene, int camera);
void gfx_scene_add_light(int scene, int light);
void gfx_scene_set_ambient(int scene, float r, float g, float b, float intensity);

/* ---- animation ---- */

typedef struct {
    float *times;
    float *xs, *ys, *zs;
    size_t count, cap;
} GfxKfTrack;

typedef struct {
    GfxKfTrack pos, rot, scale;
    int interp; /* 0 = linear, 1 = smoothstep */
} GfxAnimation;

int gfx_animation_create(void);
void gfx_animation_free(GfxAnimation *a);
void gfx_animation_kf_position(int anim, float t, float x, float y, float z);
void gfx_animation_kf_rotation(int anim, float t, float x, float y, float z);
void gfx_animation_kf_scale(int anim, float t, float x, float y, float z);
void gfx_animation_set_interpolation(int anim, int interp);
float gfx_animation_duration(int anim);
void gfx_animation_eval(const GfxAnimation *a, float t,
                        GfxVec3 *pos, GfxVec3 *rot, GfxVec3 *scl);

/* ---- framebuffer/image ---- */

typedef struct {
    int width, height;
    unsigned char *rgb;  /* width*height*3 */
    float *depth;        /* width*height */
} GfxFramebuffer;

int gfx_fb_create(int width, int height);
void gfx_fb_free(GfxFramebuffer *fb);
void gfx_fb_clear(GfxFramebuffer *fb,
                  unsigned char r, unsigned char g, unsigned char b);
int gfx_fb_checksum(const GfxFramebuffer *fb);
int gfx_fb_non_background(const GfxFramebuffer *fb,
                          unsigned char r, unsigned char g, unsigned char b);
int gfx_fb_get_pixel(const GfxFramebuffer *fb, int x, int y,
                     unsigned char out[3]);

int gfx_image_write_ppm(const GfxFramebuffer *fb, const char *path);
int gfx_image_write_png(const GfxFramebuffer *fb, const char *path);

/* ---- renderer ---- */

/* Renderer backend types. */
typedef enum {
    GFX_RENDER_BACKEND_CPU,
    GFX_RENDER_BACKEND_VULKAN,
    GFX_RENDER_BACKEND_COUNT
} GfxRendererBackendType;

/* Opaque renderer backend handle. */
typedef struct GfxRendererBackend GfxRendererBackend;

/* Create a renderer backend of the given type. Returns NULL if the backend
 * is unavailable (for example, Vulkan when no Vulkan driver is present). */
GfxRendererBackend *gfx_renderer_backend_create(GfxRendererBackendType type);

/* Destroy a renderer backend. */
void gfx_renderer_backend_destroy(GfxRendererBackend *backend);

/* Query whether a backend type is available on this system. */
int gfx_renderer_backend_available(GfxRendererBackendType type);

/* Get a human-readable name for a backend type. */
const char *gfx_renderer_backend_name(GfxRendererBackendType type);

/* Vulkan backend symbols (implementation in gfx_renderer_vulkan.c).
 * Only available when GFX_HAVE_VULKAN is defined (Vulkan headers installed). */
#ifdef GFX_HAVE_VULKAN
GfxRendererBackend *gfx_renderer_vulkan_create(void);
int gfx_renderer_vulkan_available(void);
#endif

/* Render scene with camera into fb at animation time t (seconds), using the
 * given backend. Returns 0 on success, -1 on error. */
int gfx_render_backend(GfxRendererBackend *backend,
                       GfxScene *scene, GfxCamera *camera,
                       GfxFramebuffer *fb, float t);

/* Render scene with camera into fb at animation time t (seconds), using the
 * default (CPU) backend. Returns 0 on success, -1 on error. */
int gfx_render(GfxScene *scene, GfxCamera *camera, GfxFramebuffer *fb,
               float t);

/* Render scene with camera into fb at time 0. */
static inline int gfx_render_now(GfxScene *scene, GfxCamera *camera,
                                 GfxFramebuffer *fb) {
    return gfx_render(scene, camera, fb, 0.0f);
}

/* ---- video export ---- */

/* Export an animated scene to MP4 via FFmpeg (external encoder).
 * Returns 0 on success, -1 on failure (stderr message). */
int gfx_video_export(GfxScene *scene, GfxCamera *camera,
                     const char *path,
                     int width, int height,
                     int fps, float duration);

/* Check whether ffmpeg exists on PATH. */
int gfx_ffmpeg_available(void);

/* Last error message buffer (thread-unsafe, single-process). */
const char *gfx_last_error(void);

#endif
