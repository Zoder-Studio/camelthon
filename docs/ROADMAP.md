# Camelthon Expansion — Inventory & Phased Roadmap

## 1. Inventory of existing capabilities (Stage 0 bootstrap, C11)

### Lexer (`bootstrap/src/lexer.c`, `include/lexer.h`)
- Tokens: int/float/string/bool/null literals; identifiers; `val`/`var`; `if`/`ifelse`/`else`; `loop`/`while`; `modded`/`uses`; `try`/`catch`; `return`; builtins `!print`/`!printml`/`!input`; operators `+ - * / % == != < > <= >= and or not` and UTF-8 aliases `«»`/`«=»`; punctuation `( ) { } , . :`.
- 4-space indentation validation; tabs rejected; mandatory trailing comma on simple statements.
- Source-position tracking (line/col) for diagnostics.

### Parser (`bootstrap/src/parser.c`, `include/parser.h`)
- AST node types: program, func_decl, var_decl, assign, return, if, while, loop, try_catch, expr_stmt, binary, unary, call, builtin print/printml/input, literals (int/float/string/bool/null/list), variable, uses, modded.
- `DataType` enum: ANY/STRING/INT/FLOAT/BOOL/LIST/NULL.
- Repl-mode parsing (incomplete-statement detection), `require_main` flag.
- Statement-level peek-ahead to disambiguate assignment vs call vs expression.
- Rejects duplicate `main`, missing `main`, val reassignment at runtime.

### Interpreter (`bootstrap/src/interpreter.c`, `include/interpreter.h`)
- Tree-walking evaluator; `Value` (null/int/float/bool/string/list/func/return/error).
- Environments with parent chains; symbols with mutability + type annotation.
- `val` immutable / `var` mutable; type-annotation mismatch => `type_error`.
- Arithmetic, comparisons, boolean logic, list literals, recursion, function closures.
- `try`/`catch` via setjmp/longjmp; runtime errors catchable.
- Builtins `!print`/`!printml`/`!input`.

### Code generator (`bootstrap/src/codegen.c`, `include/codegen.h`)
- GNU ARM64 (`aarch64`) assembly emitter; string `.byte` per line; runtime values passed in `x0`.
- Invokes clang as assembler/linker against `bootstrap/runtime/cmltn_runtime.o`.
- Native build intentionally fails for `try`/`catch` (interpreter-only).
- Target: aarch64 only (verified on this machine).

### Runtime (`bootstrap/runtime/cmltn_runtime.c`)
- `rt_*` primitives: arithmetic, comparisons, equality, print, input, allocation helpers.

### CLI (`bootstrap/src/main.c`)
- `run`, `build`/`compile`, `check`, `fmt`, `repl`, `init`, `mod` (list/add/remove/install/update/info), `config`, `version`, `help`.
- `modded()` validation + auto-load of installed package sources (excluding library `main`).
- `uses()` merge with relative + CWD fallback and cycle detection.

### Module system (`bootstrap/src/modules.c`)
- Custom manifest (`.cmlcfg`) parser; `.cmlmod` / `.cmlmod.lock`; SHA-256 integrity; transitive dep resolution, conflict & cycle detection; local registry under `$HOME/.camelthon/registry/<name>/<version>/`; install to `packages/<name>/`.

### Formatter (`bootstrap/src/fmt.c`)
- Indentation normalizer (4 spaces), preserves multiline strings; idempotent.

### Tests (`tests/run_tests.sh`)
- 53 passing, 0 failed; negative tests for bad indent, tabs, div by zero, missing comma/main, type mismatch, undefined var, unexpected char, unknown builtin, val reassign.

### Docs
- `specifications/language.md`, `specifications/config.md`, `README.md`, `selfhost/README.md`.

### What does NOT yet exist (expansion scope)
Advanced types, pattern matching, concurrency/async, GC/memory management, macros/metaprogramming, CIR, optimizations/SIMD, cross-compilation, FFI, freestanding/embedded, WASM backend, compile-time eval, conditional compilation, debugger/profiler/test-framework/doc-generator/LSP, plugin API, security, notebook `.cmlnb`, profiles, `.cmlbuild` build system, playground, CLI commands `test/doc/debug/profile/analyze/clean/target/publish/audit/doctor/plugin/notebook`, `fmt --check`.

---

## 2. Dependency analysis (new features)

Foundational -> dependent:

1. **Type system** (feature 1) is the root dependency. Needed by: pattern matching (type patterns), CIR (type info), ownership/lifetime analysis (feature 4), compile-time eval (feature 12), conditional compilation (feature 13, feature-gated types), LSP/diagnostics/tooling (feature 14).
2. **CIR** (feature 6) depends on type system + AST. Needed by: optimizations/SIMD (feature 7), cross-compilation backends (feature 8), WASM (feature 11).
3. **Pattern matching** (feature 2) depends on type system + CIR (exhaustiveness needs types/control flow).
4. **Concurrency/async** (feature 3) depends on memory model (feature 4) and runtime scheduling; type system for `Task<T>`/`Future<T>` generics.
5. **Memory management/GC** (feature 4) depends on runtime + type info for ownership; needed by concurrency safety and freestanding.
6. **Compile-time eval** (feature 12) depends on interpreter + type system; needed by macros (feature 5) and conditional compilation (feature 13).
7. **Macros/metaprogramming** (feature 5) depends on compile-time eval + CIR/AST transformation.
8. **Optimizations/SIMD** (feature 7) depends on CIR.
9. **Cross-compilation** (feature 8) depends on CIR + target triples + runtime selection.
10. **FFI** (feature 9) depends on type layout + C ABI.
11. **WASM** (feature 11) depends on CIR + runtime integration.
12. **Tooling** (feature 14: debugger/profiler/tests/docs/LSP) depends on CIR + debug info + interpreter hooks.
13. **Plugin API** (feature 15) depends on stable C ABI/plugin interfaces.
14. **Security** (feature 16) depends on runtime sandboxing + package integrity (module system exists).
15. **Notebook** (feature 17) depends on interpreter + session persistence.
16. **Profiles** (feature 18) depend on compiler/runtime config (`.cmlcfg` exists).
17. **Build system** (feature 19 `.cmlbuild`) depends on module system + profiles + cross-compilation.
18. **Playground** (feature 20) depends on interpreter + sandboxing (feature 16).
19. **CLI integration** (feature 21) wires all the above into `cln`.

Safe starting point: nothing in phase 1 should break existing `run`/`build`/`check`/`fmt` behavior.

---

## 3. Phased implementation roadmap

### Phase 0 — Foundation (this session)
- ROADMAP.md: inventory, dependencies, phases (this document).
- No behavior change to existing commands/tests.

### Phase 1 — Advanced type system (additive, non-breaking)
Goal: extend type syntax without rejecting any currently-valid program.
- Type expressions: `optional(T)`, `union(T, U, ...)`, generic `List<T>`, type aliases `type Name = ...`.
- TypeExpr AST nodes + parser support (optional; existing annotations unchanged).
- Type inference for literals.
- Compile-time type checking + diagnostics (only when annotations are present; permissive default so existing programs keep compiling/running).
- CLI `cln analyze <file>` + `cln check` integrates type checking.
- Tests: valid/invalid type annotations, inference, aliasing, unions/optionals, diagnostics.

### Phase 2 — Pattern matching
- `match` expression/statement syntax; literal/variable/wildcard/type/nested/destructuring patterns; exhaustiveness checking + diagnostics.
- Requires Phase 1 types.

### Phase 3 — Memory management & ownership
- GC for interpreter; explicit alloc/free where supported; leak detection diagnostics; ownership/lifetime analysis (conservative).
- Required before concurrency safety.

### Phase 4 — Concurrency & async
- `async` functions, `await`, tasks, channels, synchronization, cancellation, error propagation.
- Requires Phase 3 memory model.

### Phase 5 — CIR
- Platform-independent IR with explicit control flow, type info, validation, debug info, serialization.
- Backend integration (native + future).

### Phase 6 — Optimizations & SIMD
- Constant folding, DCE, inlining, CSE, control-flow/loop optimization, LTO stubs, SIMD, optimization profiles (`-O0/-O1/-O2/-O3`).
- Requires CIR.

### Phase 7 — Cross-compilation & targets
- Target triples (Android/Linux/Windows/macOS ARM64/x86_64 + WASM), target-specific codegen, runtime selection, sysroot/linker config, capability detection.
- Validate each target with a real compiled & executed program before marking supported.
- Requires CIR.

### Phase 8 — FFI & freestanding
- C ABI interop (import/export), native data layout, safe/unsafe boundaries; freestanding/no_std mode, custom entry points, configurable allocation.
- Requires type layout + CIR.

### Phase 9 — WASM backend
- Real WASM codegen + WASI + browser-compatible output + import/export + memory config + debug info.
- Requires CIR.

### Phase 10 — Compile-time eval & conditional compilation
- Deterministic compile-time function execution with limits; compile-time validation/codegen; `#if`-style conditional compilation on OS/arch/target/flags/profiles.
- Requires interpreter + type system.

### Phase 11 — Macros & metaprogramming
- User-defined syntax aliases, keyword aliases, structured macros, AST transformation, compile-time codegen.
- Must not introduce parser ambiguity or change existing program meaning.
- Requires compile-time eval + CIR.

### Phase 12 — Tooling
- Debugger (breakpoints/step/inspect/stack/exceptions), profiler (time/function/memory/allocations), native test framework (unit/integration/discovery/assertions/filtering/coverage), doc generator (HTML/MD + cross-refs), LSP (diagnostics/autocomplete/go-to-def/find-refs/hover/rename/format/symbols/highlighting).
- Requires CIR + debug info + interpreter hooks.

### Phase 13 — Plugin API, security, notebook, profiles, build system, playground, CLI
- Versioned plugin API with permissions/error-isolation; security sandbox + package integrity; `.cmlnb` notebook; build/runtime profiles; `.cmlbuild` build system integrated with `cln` + modules; playground; `cln test/doc/debug/profile/analyze/clean/target/publish/audit/doctor/plugin/notebook` + `fmt --check`.

---

## 4. Architectural changes required

| Area | Current | Required for expansion |
|------|---------|------------------------|
| AST | Single `union` with fixed fields | Add `TypeExpr` nodes; keep existing nodes untouched |
| Types | Flat `DataType` enum | Extend to `TypeExpr` (named/optional/union/generic/alias) |
| Symbols | `DataType ann` | Full type expression + inference |
| Interpreter | Tree-walk `Value` | GC hooks; typed slots; async/task support later |
| Codegen | ARM64 asm emitter | CIR layer before target emission |
| CLI | Fixed command table | Extensible subcommand registry |
| Modules | Manifest/lock/install | Security signing/audit hooks (later) |

**Rule:** Every change keeps existing `run`/`build`/`check`/`fmt` passing (53 tests) and does not alter established syntax semantics.
