# Camelthon Graphics Framework — Implementation Plan

## Status/constraints
- Language: C11 for runtime integration; Camelthon source for wrappers/examples/tests. No Rust/Python/JS for engine.
- Version: 0.1.0 (unchanged); keep existing build/tests/docs passing.
- Module system: `.cmlroot`, `uses ("/graphics/*.cmltn")`, public wrappers in `graphics/`.
- Runtime: `__gfx_*` primitives registered by interpreter (`graphics.c`) and mirrored in native runtime (`cmltn_runtime.c` via `graphics_core.c`); codegen `NATIVE_MAP` entries; max 8 args per call; lists for structured data.
- Renderer: CPU software renderer; PPM + custom PNG (no zlib dep); FFmpeg for MP4 (mpeg4 codec, no libx264 dependency assumed).

## Files to create
- `bootstrap/runtime/graphics_core.h` — C core types/API
- `bootstrap/runtime/graphics_core.c` — math, camera, scene, renderer, rasterizer, image, animation, video
- `bootstrap/src/graphics.c` — interpreter `__gfx_*` wrappers
- `graphics/*.cmltn` — Camelthon API wrappers (core, math, geometry, camera, scene, renderer, materials, textures, lighting, animation, image, video)
- `examples/graphics_*.cmltn` — working examples
- `website/src/content/docs/frameworks/graphics.mdx` — docs (implemented status)

## Files to modify
- `bootstrap/include/native.h` — declare `graphics_register_natives`
- `bootstrap/src/native.c` — register graphics builtins
- `bootstrap/runtime/cmltn_runtime.c` — include `graphics_core.c`, add `rt_gfx_*`
- `bootstrap/src/codegen.c` — add `__gfx_*` entries to `NATIVE_MAP`
- `tests/run_tests.sh` — add graphics test section
- `website/...` — update roadmap/changelog/api-reference as needed

## Milestones
B math+geometry → C renderer → image output → animation → FFmpeg video → examples/tests/docs → final build/test/report.
