# Camelthon Graphics Framework — Expansion Completion Report

## Summary

Expanded the Camelthon Graphics Framework from a basic CPU software renderer
into a more complete 3D graphics ecosystem with file-based texture loading
(PNG/JPEG), OBJ/glTF model loading, point/spot/specular lighting, a renderer
backend abstraction (CPU + Vulkan skeleton), and full test coverage.

## Build results

```
make
```
- Compiles cleanly with `clang -std=c11 -O2 -Wall -Wextra`.
- Links against `-lm -lpng -ljpeg -lz`.
- `make test` → **120 passed, 0 failed** (114 pre-existing + 6 new expansion tests).

## Files created

| File | Purpose |
| --- | --- |
| `bootstrap/runtime/gfx_renderer_vulkan.c` | Vulkan backend skeleton (device discovery, instance/device creation; rendering not yet implemented) |
| `tests/run_tests.sh` (modified) | Added OBJ/glTF/texture loading tests |

## Files modified

| File | Change |
| --- | --- |
| `bootstrap/runtime/graphics_core.h` | Added `GFX_TEX_IMAGE`, `GfxFilter`, `GfxWrap`, expanded `GfxTexture`, expanded `GfxLight` (point/spot), expanded `GfxMaterial` (specular/shininess), added `gfx_texture_load_png/jpeg`, `gfx_texture_set_filter/wrap`, `gfx_light_point/spot`, `gfx_mesh_load_obj/gltf`, renderer backend abstraction types/functions |
| `bootstrap/runtime/graphics_core.c` | Added PNG/JPEG texture loading (libpng/libjpeg), texture sampling with nearest/bilinear filtering + wrap modes, OBJ loader, glTF 2.0 loader, point/spot/specular lighting in rasterizer, world position interpolation, renderer backend abstraction (CPU dispatch, Vulkan placeholder) |
| `bootstrap/runtime/cmltn_runtime.c` | Added `rt_gfx_texture_load_png/jpeg`, `rt_gfx_texture_set_filter/wrap`, `rt_gfx_light_point/spot`, `rt_gfx_mesh_load_obj/gltf`, updated `rt_gfx_material_create` (7 args) |
| `bootstrap/src/graphics.c` | Added interpreter builtins for all new functions, registered them |
| `bootstrap/src/codegen.c` | Added native map entries for all new `__gfx_*` primitives, updated `gfx_material_create` arity (5→7), added FFmpeg libs to native link command |
| `Makefile` | Added `-lpng -ljpeg -lz` to link, added `gfx_renderer_vulkan.c` to build |
| `graphics/textures.cmltn` | Added `texture_load_png/jpeg`, `texture_set_filter/wrap`, filter/wrap constants |
| `graphics/lighting.cmltn` | Added `light_point`, `light_spot` |
| `graphics/materials.cmltn` | Updated `material_create` to 7 params (specular, shininess) |
| `graphics/geometry.cmltn` | Added `mesh_load_obj`, `mesh_load_gltf` |
| `examples/graphics_*.cmltn` | Updated all `material_create` calls to 7 params |
| `tests/run_tests.sh` | Added 6 new graphics expansion tests (OBJ load/render, OBJ invalid, texture missing, texture format validation, glTF load/render, glTF invalid) |
| `website/src/content/docs/frameworks/graphics.mdx` | Full rewrite documenting all features, statuses, limitations |

## Tests executed and results

All 120 tests pass (0 failed):

| Test | Result |
| --- | --- |
| graphics core loads | PASS |
| graphics render writes PPM | PASS |
| graphics render has visible pixels | PASS |
| graphics animation produces different frames | PASS |
| graphics render is deterministic | PASS |
| graphics video export creates MP4 | PASS |
| graphics OBJ model loads and renders | PASS |
| graphics OBJ invalid file returns -1 | PASS |
| graphics texture missing file returns -1 | PASS |
| graphics texture format validation rejects mismatched file | PASS |
| graphics glTF model loads and renders | PASS |
| graphics glTF invalid file returns -1 | PASS |

Plus all 108 pre-existing tests across lexer, parser, interpreter, native compiler, modules, config, CLI, networking, JSON.

## Supported formats

| Format | Support | Notes |
| --- | --- | --- |
| PNG image texture | Yes | Via libpng; validates signature, normalizes to RGB |
| JPEG image texture | Yes | Via libjpeg-turbo; forces RGB output |
| OBJ model | Yes | Positions, texcoords, normals, faces; triangulates n-gons |
| glTF 2.0 (`.gltf`) | Partial | External `.bin` buffers only; positions/normals/UVs/indices; no embedded buffers, `.glb`, animations, skins, PBR |
| MP4 video | Yes | Via FFmpeg external encoder (mpeg4 codec) |
| PPM image | Yes | Direct framebuffer write |
| PNG image | Yes | Custom PNG writer (stored deflate, no zlib dependency) |

## Vulkan status

- Vulkan loader and ICD are installed on the build host.
- Vulkan **headers are not available** (no `vulkan-devel` package), so `GFX_HAVE_VULKAN` is not defined.
- The Vulkan backend file exists with instance/device/queue creation code guarded by `#ifdef GFX_HAVE_VULKAN`.
- `gfx_renderer_backend_available(GFX_RENDER_BACKEND_VULKAN)` returns 0 on this build.
- **Honest status: Vulkan backend is NOT available.** CPU software renderer is the only functional backend. No GPU test reports success.

## Verified outputs

- **Rotating cube MP4**: `gfx_rotating_cube.mp4` — MPEG-4, 320×240, 30 FPS, 5.0 s, confirmed by `ffprobe`.
- **Static cube PPM**: `gfx_static_cube.ppm` — 320×240 RGB, 10,796 non-background pixels.
- **Lit sphere PPM**: 13,376 non-background pixels.
- **OBJ cube PPM**: 10,812 non-background pixels.
- **glTF triangle PPM**: 33,360 non-background pixels.

## Remaining limitations

- **Vulkan rendering not implemented** — backend structure exists but `render` callback is NULL; CPU is the only working backend.
- **CPU performance** — simple per-pixel rasterizer; correctness-first, not optimized.
- **FFmpeg required for MP4** — without it, `video_export` returns an error; PPM/PNG still works.
- **glTF limitations** — external `.bin` buffers only; no `.glb`, embedded buffers, animations, skins, or PBR materials.
- **No OpenGL/Direct3D/Metal backends**.

## Next milestones (from expansion roadmap)

A. ✅ Audit and stabilize existing renderer
B. ✅ PNG/JPEG texture loading
C. ✅ UV mapping + texture filtering
D. ✅ OBJ model loading
E. ⚠️ glTF 2.0 support (partial — external buffers only)
F. ✅ Renderer backend abstraction
G. ❌ Vulkan backend (headers unavailable; structure ready)
H. ✅ Advanced lighting (point/spot/specular)
I. ❌ Native video encoding investigation (not started)
