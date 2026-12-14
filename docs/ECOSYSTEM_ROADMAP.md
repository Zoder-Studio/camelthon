# Camelthon Ecosystem Expansion — Inventory, Gaps & Roadmap

This document records the prerequisite inspection performed before implementing
the GUI, Mobile, Networking, Database, Graphics, Audio and GameKit ecosystems.
It defines the milestones and the first implemented vertical slice.

## 1. Repository inventory (Stage 0 bootstrap)

| Area | Location | State |
|------|----------|-------|
| Lexer / Parser / AST | `bootstrap/src/lexer.c`, `parser.c`, `ast.c` | Implemented (C11) |
| Type expressions | `bootstrap/src/types.c` | `optional/union/generic` + aliases (Phase 1) |
| Interpreter (reference) | `bootstrap/src/interpreter.c` | Tree-walking `Value` evaluator |
| Native codegen | `bootstrap/src/codegen.c` | GNU ARM64 assembly only |
| Native runtime | `bootstrap/runtime/cmltn_runtime.c` | `rt_*` value primitives |
| Module system | `bootstrap/src/modules.c` | `modded()`, `.cmlmod`, lockfile, SHA-256 |
| Source includes | `bootstrap/src/main.c` | `uses()` merge + cycle detection |
| CLI | `bootstrap/src/main.c` | `run/build/compile/check/fmt/repl/init/mod/config/version` |
| Build system | `Makefile` | Compiles `bootstrap/src/*.c` + runtime object |
| Standard library | `std/*.cmltn` | Pure Camelthon (`math`, `strings`, `platform`, `net`, `json`) |
| Shared runtime cores | `bootstrap/runtime/net_core.c`, `json_core.c` | Pure C, used by interpreter + native |
| Tests | `tests/run_tests.sh` | 90 passing |

### Key facts that constrain the design

- The interpreter is the reference implementation; native codegen is ARM64-only.
- There is a **native function ABI** (`VAL_NATIVE_FUNC` + `NativeFn`) used by
  the platform, networking and JSON primitives; there is still no general FFI.
  The builtins `!print`, `!printml`, `!input` remain dedicated AST nodes.
- Values are `Value` (interpreter) and `RtValue` (native runtime); the two
  representations are separate, so shared logic is written in pure C cores in
  `bootstrap/runtime/*_core.c` and wrapped on both sides.
- The module system (`modded`) merges **Camelthon source**; it has no notion of
  native libraries. `uses()` also merges source.
- No threading/async runtime, no GC, no struct/map values, no argv access.
- The CLI is a fixed `if/else` chain, not a registry.

## 2. Gaps vs. the ecosystem vision

Missing foundations (prerequisites for all frameworks):

1. **Native function ABI** — a first-class way for Camelthon code to call
   C-implemented functions through the normal `name(args)` call syntax.
2. **Platform abstraction** — OS/arch detection, time, environment, filesystem.
3. **Runtime integration for natives** — the same functions available to native
   builds (`rt_*`) and mapped by the code generator.
4. **Networking core** — sockets, DNS, HTTP.
5. **Database, GUI, graphics, audio, game, mobile** — all dependent on (1)–(4).

Deliberately out of scope for the first slice: GUI toolkits, GPU backends,
audio codecs, Android/iOS packaging, ORM, physics. These require the platform
foundation and are sequenced in later milestones.

## 3. Milestones

- **A — Platform Foundation (implemented this session)**: native function ABI,
  platform module (`os`, `arch`, `now_ms`, `unix_time`, `env_get`, filesystem),
  native runtime equivalents, codegen mapping, std wrappers, tests.
- **B — Networking & Database**: TCP/UDP, DNS, HTTP client, HTTP server,
  SQLite adapter, query/transaction API, backend helpers. (First slice:
  TCP + DNS + HTTP/1.1 client + JSON, now implemented in both the interpreter
  and native builds via a shared C core; HTTP server and database are pending.)
- **C — Desktop GUI**: windowing abstraction + native widgets.
- **D — Graphics & Audio**: rendering backend abstraction, 2D/3D, audio engine.
- **E — GameKit**: loop, ECS, scenes, physics, assets.
- **F — Mobile**: Android integration, lifecycle, permissions, APK/AAB.
- **F2 — iOS**: only once toolchain/signing requirements can be validated.
- **G — Ecosystem integration**: CLI subcommands, packaging, docs, examples.

Each milestone must ship a working, tested vertical slice before the next.

## 4. Implemented first slice (this session)

### Native function ABI
- `VAL_NATIVE_FUNC` value + `NativeFn` signature in `bootstrap/include/interpreter.h`.
- `env_define_native` + dispatch in `AST_CALL` (`bootstrap/src/interpreter.c`).
- Native functions are registered in the global environment at interpreter init
  and called with ordinary `name(args)` syntax.

### Platform module (`std/platform.cmltn`, natives `__os` … `__fs_*`)
Interpreter-backed and native-backed:
`os()`, `arch()`, `now_ms()`, `unix_time()`, `env_get(name)`,
`fs_read(path)`, `fs_write(path, data)`, `fs_append(path, data)`,
`fs_exists(path)`.

### Networking + JSON core (interpreter- and native-backed)
The socket/URL/HTTP implementation lives in `bootstrap/runtime/net_core.c`
(`nc_*`) and is compiled into `cln` and included by the native runtime. The
JSON parser/encoder lives in `bootstrap/runtime/json_core.c` (`jv_*`) and is
shared the same way. Both backends therefore exercise identical logic.

`std/net.cmltn` provides:
- `tcp_connect(host, port)` / `tcp_connect_timeout(host, port, ms)`
- `tcp_send`, `tcp_recv`, `tcp_close`, `dns_lookup`
- `url_encode(value)`
- `http_get(url)` / `http_get_timeout(url, connect_ms, read_ms)`
- `http_request(method, url, headers, body)` → `[status, headers, body]`
- `http_request_timeout(...)` with explicit connect/read timeouts
- streaming: `http_open` / `http_open_timeout`, `http_status`,
  `http_headers`, `http_read(handle, max)`, `http_close`

`std/json.cmltn` provides `json_parse(text)`, `json_encode(value)` and
`json_get(object, key)`. Objects are represented as lists of `[key, value]`
pairs; the encoder recognizes that shape as an object.

Scope/limits stated honestly:
- Plain TCP + HTTP/1.1 only. **TLS/HTTPS is not implemented** and returns a
  clear error rather than pretending. WebSockets are not implemented.
- Chunked responses are decoded (buffered for streaming handles).
- There is no HTTP server in the standard library; tests use a C fixture.

### Public API ownership
Native primitives are hidden behind `__`-prefixed names; the public API lives in
Camelthon (`std/platform.cmltn`, `std/net.cmltn`, `std/json.cmltn`). Native
code is isolated in `bootstrap/src/platform.c`, `bootstrap/src/net.c`,
`bootstrap/src/json.c`, and `bootstrap/runtime/`.

## 5. Non-goals / honesty rules

- No browser-embedding is ever described as a native UI.
- Untested platforms are never listed as supported.
- No placeholder implementations are presented as working features.
- Existing `run/build/check/fmt` behavior and the existing test suite are preserved
  (currently 90 passing tests).
