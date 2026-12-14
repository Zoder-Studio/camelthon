# Camelthon Graphics Framework — Completion Report

## Summary

Implemented the first real version of the Camelthon Graphics Framework: a
CPU-based software 3D renderer with animation, image output (PPM/PNG), and
FFmpeg-based MP4 video export. Camelthon remains the application language;
no Rust, Python, or JavaScript was used for the engine.

## Build results

```
make
```
- Compiles cleanly with `clang -std=c11 -O2 -Wall -Wextra`.
- Added `-lm` to the Makefile link step (math functions for trig/projection).
- `make test` → **114 passed, 0 failed** (108 pre-existing + 6 new graphics tests).

## Files created

| File | Purpose |
| --- | --- |
| `bootstrap/runtime/graphics_core.h` | Public C core API (handles, math, mesh, camera, scene, material, texture, lighting, animation, framebuffer, image, renderer, video) |
| `bootstrap/runtime/graphics_core.c` | C core implementation (~1480 lines): math, camera, mesh primitives, rasterizer, Z-buffer, lighting, PPM/PNG writer, animation keyframes, FFmpeg video export |
| `bootstrap/src/graphics.c` | Interpreter `__gfx_*` builtin wrappers (~110 functions) |
| `graphics/core.cmltn` | Camelthon wrapper: version, ffmpeg_available |
| `graphics/geometry.cmltn` | Camelthon wrapper: cube/plane/sphere/mesh property setters |
| `graphics/camera.cmltn` | Camelthon wrapper: perspective/orthographic camera controls |
| `graphics/scene.cmltn` | Camelthon wrapper: scene composition |
| `graphics/materials.cmltn` | Camelthon wrapper: materials |
| `graphics/textures.cmltn` | Camelthon wrapper: solid/checker textures |
| `graphics/lighting.cmltn` | Camelthon wrapper: ambient/directional lights |
| `graphics/renderer.cmltn` | Camelthon wrapper: render, render_at, render_ppm, render_png |
| `graphics/animation.cmltn` | Camelthon wrapper: keyframe animation |
| `graphics/image.cmltn` | Camelthon wrapper: framebuffer and image output |
| `graphics/video.cmltn` | Camelthon wrapper: FFmpeg MP4 export |
| `examples/graphics_static_cube.cmltn` | Example 1: static cube → PPM |
| `examples/graphics_rotating_cube.cmltn` | Example 2: rotating cube → MP4 |
| `examples/graphics_multiple_cubes.cmltn` | Example 3: two rotating cubes → MP4 |
| `examples/graphics_lit_sphere.cmltn` | Example 4: lit sphere → PPM |
| `examples/graphics_camera_move.cmltn` | Example 5: camera positions → PPM |
| `examples/graphics_animated_scene.cmltn` | Example 6: position/rotation/scale animation → PPM |
| `examples/graphics_video_export.cmltn` | Example 7: full MP4 export pipeline |
| `website/src/content/docs/frameworks/graphics.mdx` | Documentation page |

## Files modified

| File | Change |
| --- | --- |
| `Makefile` | Added `-lm` to link step |
| `bootstrap/include/native.h` | Declared `graphics_register_natives` |
| `bootstrap/src/native.c` | Registered graphics builtins in interpreter |
| `bootstrap/runtime/cmltn_runtime.c` | Included `graphics_core.c`; added `rt_gfx_*` native runtime symbols |
| `bootstrap/src/codegen.c` | Added `__gfx_*` entries to `NATIVE_MAP` (native backend support) |
| `tests/run_tests.sh` | Added "Graphics framework" test section (6 tests) |
| `website/src/content/docs/frameworks/graphics.mdx` | Replaced "planned" stub with implemented documentation |

## Tests executed and results

All 114 tests pass (0 failed):

### Pre-existing (unchanged)
- 108 tests across lexer, parser, interpreter, native compiler, modules, config, CLI, networking, JSON.

### New graphics tests (6)
| Test | Result |
| --- | --- |
| graphics core loads | PASS |
| graphics render writes PPM | PASS |
| graphics render has visible pixels | PASS |
| graphics animation produces different frames | PASS |
| graphics render is deterministic | PASS |
| graphics video export creates MP4 | PASS |

## Example commands and outputs

### Static cube (PPM)
```sh
./cln run examples/graphics_static_cube.cmltn
# triangles_drawn: 10806
# ppm_written: 1
# non_background_pixels: 10796
```
Produces `gfx_static_cube.ppm` (320×240 RGB, 10796 non-background pixels).

### Rotating cube (MP4)
```sh
./cln run examples/graphics_rotating_cube.cmltn
# duration: 5
# export_ok: 1
# frames: 150
```
Produces `gfx_rotating_cube.mp4`:
- codec: mpeg4
- resolution: 320×240
- framerate: 30 fps
- duration: 5.0 s

### Native build
```sh
./cln build examples/graphics_static_cube.cmltn gfx_static
./gfx_static
# Also works via the ARM64 native compiler.
```

## Missing dependencies

- **FFmpeg** is required for MP4 video export. It is available on this host
  (`ffmpeg 9.1`). Without it, `video_export` reports a clear error and
  PPM/PNG output still works.
- No GPU SDK (Vulkan/OpenGL/Metal/Direct3D) — software renderer only.

## Unsupported features

- **No GPU backend.** CPU software renderer only. GPU backends (Vulkan,
  OpenGL, Direct3D, Metal) are planned future work.
- **No file-based texture loading.** Textures are procedural (solid, checker)
  only.
- **No model file loading.** Meshes are created programmatically (cube,
  plane, sphere, custom vertex/index buffers).
- **No native MP4 encoder.** FFmpeg is used externally; the interface is
  modular so a native encoder can replace it later.

## Remaining work

- GPU renderer backend (OpenGL/Vulkan) behind the existing renderer interface.
- Model importers (OBJ, glTF).
- Additional lighting models (point lights, spot lights, PBR).
- Performance optimization of the software rasterizer.

## Verification of success criterion

> Camelthon must be able to create a real 3D scene, render a rotating cube
> into actual image frames, and produce a playable MP4 video.

**Verified.** `examples/graphics_rotating_cube.cmltn` creates a scene with a
camera, cube, and light; animates the cube's rotation over 5 seconds;
exports 150 frames via FFmpeg; and produces `gfx_rotating_cube.mp4` — a valid
MPEG-4 file (320×240, 30 FPS, 5.0 s) confirmed by `ffprobe`. The same
pipeline works under both the interpreter (`cln run`) and the native ARM64
compiler (`cln build`).
