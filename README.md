# Camelthon (`cln`)

Camelthon is a small, indentation-based programming language with optional type
annotations, its own lexer, parser, AST, interpreter, native code generator,
runtime, package manager and REPL. This repository contains **Stage 0**: a
complete C11 bootstrap implementation of the language toolchain.

- Source files use the `.cmltn` extension.
- Project configuration uses `.cmlcfg`.
- The command-line tool is `cln`.

The formal specifications live in:
- [`docs/language.md`](docs/language.md) — language grammar and semantics
- [`docs/config.md`](docs/config.md) — `.cmlcfg` configuration format

## Status

| Area | Status |
|------|--------|
| Lexer, parser, AST | Implemented |
| Interpreter (tree-walking) | Implemented |
| Native code generation (ARM64) | Implemented, tested on `aarch64` |
| Runtime library (`rt_*`) | Implemented |
| Variables, types, functions, recursion | Implemented |
| `if` / `ifelse` / `else`, `while`, `loop` | Implemented |
| Lists, string operators, boolean logic | Implemented |
| `try` / `catch` | Interpreter only (native build reports a clear error) |
| `modded()` packages | Parsed, validated, auto-loads installed package sources |
| `uses()` source includes | Implemented (project-root paths, cycle detection) |
| Package manager (`cln mod ...`) | Implemented (add/install/list/info/remove, transitive, lockfile) |
| Config parsing (`.cmlcfg`) | Implemented |
| Formatter (`cln fmt`) | Implemented (indentation normalization) |
| REPL | Implemented |
| List / string indexing (`xs[i]`) | Implemented (interpreter + native) |
| Native function ABI + platform natives | Implemented (interpreter + native) |
| Networking (TCP/DNS/HTTP client) | Implemented (interpreter + native); HTTP/1.1, no TLS yet |
| JSON parse/encode/get (`std/json.cmltn`) | Implemented (interpreter + native) |
| Graphics framework (software 3D renderer, animation, PPM/PNG, FFmpeg MP4) | Implemented |
| OBJ / glTF model loading | Implemented |
| Self-hosting (Stages 1–4) | **Not yet implemented** (see roadmap) |

### Native target scope

The native backend emits GNU ARM64 assembly and uses the system assembler/linker
(`clang`) against `bootstrap/runtime/cmltn_runtime.o`. It currently targets
**ARM64 (`aarch64`) only**; other architectures are not yet supported. The
interpreter is portable C11 and is the reference implementation.

## Build

Requirements: a C11 compiler, `make`, and (for native output) `clang` or
`aarch64-linux-gnu-gcc` plus a linker. PNG and JPEG support requires `libpng`
and `libjpeg-turbo`.

```sh
make            # builds ./cln and bootstrap/runtime/cmltn_runtime.o
make test       # runs the full test suite
make clean
```

Verified environment: Termux on Android (aarch64, clang 21), but the bootstrap
is plain C11.

## CLI reference

```
cln run <file.cmltn>                 Run through the interpreter
cln build <file.cmltn> [output]      Compile to a native executable
cln compile <file.cmltn> [output]    Compile native binary (alias of build)
cln check <file.cmltn>               Parse + validate only
cln emit-ir <file.cmltn>             Emit intermediate representation to stdout
cln emit-asm <file.cmltn> [output.s] Emit assembly to a file
cln fmt <file.cmltn>                 Normalize indentation
cln repl                             Interactive REPL
cln init                             Create .cmlcfg and hello.cmltn in cwd
cln config [file]                    Show parsed .cmlcfg (or built-in defaults)
cln mod add <name>                   Declare a dependency in .cmlcfg
cln mod install                      Resolve, lock and install dependencies
cln mod list                         List installed packages
cln mod info <name>                  Show package metadata + integrity
cln mod remove <name>                Remove a dependency and its package
cln version | cln help
```

## Language quick reference

```cmltn
# comments start with #
modded ("math"),
uses ("/std/strings.cmltn"),

square (x) {
    return x * x,
}

main () {
    val name = "Camelthon",
    var total = 0,

    if (total == 0) {
        !printml(name),
    } else {
        !print(total),
    }

    loop (3) {
        total = total + 1,
    }

    var i = 0,
    while (i < 3) {
        !print(i),
        i = i + 1,
    }

    if (total > 0 and not false) {
        !print(square(7)),
    }
}
```

Key rules:
- Indentation is 4 spaces; tabs are rejected.
- Simple statements end with a comma. Block statements (`if`, `while`,
  `loop`, function bodies) do not take a trailing comma after their braces.
- `val` is immutable; `var` is mutable.
- Types: `string`, `int`, `float`, `bool`, `list`, `null`.
- Comparison operators: `== != < > <= >=` and UTF-8 aliases `«»` / `«=»`.
- Built-in I/O: `!print`, `!printml`, `!input`.
- `!input` returns a string.
- Binary numeric operators accept `int`/`float` mixes and promote to float.

## Imports (`uses`) and modules (`modded`)

Both declarations take a parenthesized, comma-separated list of **quoted**
module paths. A trailing comma inside the parentheses is optional, but the
closing `)` must always be followed by a comma.

```cmltn
uses (
    "/lib/calculator.cmltn",
    "/helpers/strings.cmltn"
),

modded ("math", "database"),

main () {
    !print(add(2, 3)),
}
```

- Paths in `uses` are **project-root absolute**: `/` means the project root
  discovered from the nearest `.cmlcfg`/`.cmlroot`, never the OS root. Relative
  paths (`lib.cmltn`), path traversal (`../`), and non-`.cmltn` extensions are
  rejected.
- A directory entry ending in `/*` (e.g. `"/lib/*"`) imports every direct
  `*.cmltn` file in that directory (non-recursive, sorted).
- Importing the same module twice is idempotent; circular imports are reported
  as an error. Empty declarations and duplicate entries within one declaration
  are rejected.
- `modded` declares installed packages (resolved under `packages/<name>`); its
  entries use the same quoted-string syntax.

## Running system commands (`!command`)

`!command(...)` runs a shell command and returns
`[exit_status, stdout, stderr, timed_out]`:

```cmltn
main () {
    val r = !command(uses: "printf 'hi'", timeout_ms: 5000),
    !print(r[0]),   # exit status
    !print(r[1]),   # stdout
    !print(r[2]),   # stderr
    !print(r[3]),   # timed_out (bool)
}
```

Command execution is **denied by default**. Grant it in `.cmlcfg`:

```text
permissions:
    system.command: true
    system.command.timeout_ms: 30000
```

`timeout_ms` on the call overrides the configured default; the process group is
killed when the deadline expires and `timed_out` becomes `true`.

## Repository layout

```
bootstrap/
  include/        Public headers (lexer, ast, parser, interpreter, ...)
  src/            C11 implementation
  runtime/        cmltn_runtime.c -> cmltn_runtime.o for native output
selfhost/         Reserved for the Camelthon self-hosted compiler (see roadmap)
std/              Standard library written in Camelthon (math, strings)
examples/         Example programs
docs/             Documentation, roadmaps, and completion reports
tests/            End-to-end test suite (bash)
graphics/         Graphics framework Camelthon modules (.cmltn)
website/          Official Astro/Starlight developer platform website
```

## Standard library

Pure-Camelthon modules are imported with `uses`:

```cmltn
uses ("/std/math.cmltn"),
uses ("/std/strings.cmltn"),
```

Provided (among others): `abs`, `min`, `max`, `clamp`, `pow`, `gcd`,
`factorial`, `is_prime`, `fib`, `repeat`. See
[`examples/stdlib.cmltn`](examples/stdlib.cmltn).

### Platform API (`std/platform.cmltn`)

Native-backed, available in both the interpreter and native builds:

```cmltn
uses ("/std/platform.cmltn"),

main () {
    !print(os()),            # "android" | "linux" | "windows" | "macos"
    !print(arch()),          # "aarch64" | "x86_64" | ...
    !print(now_ms()),        # monotonic milliseconds (int)
    !print(unix_time()),     # seconds since epoch (int)
    !print(env_get("HOME")),
    !print(fs_write("a.txt", "hi")),
    !print(fs_read("a.txt")),
    !print(fs_exists("a.txt")),
}
```

### Network API (`std/net.cmltn`)

Available in both the interpreter and native builds. Plain TCP + DNS + an
HTTP/1.1 client over `http://`, including query encoding, request bodies,
custom headers, timeouts and streaming reads. **TLS/HTTPS is not implemented**
and raises a clear error; WebSockets are not implemented.

```cmltn
uses ("/std/net.cmltn"),

main () {
    val url = "http://127.0.0.1:8080/query?q=" + url_encode("a b"),
    val r = http_request("GET", url, [], ""),
    !print(r[0]),   # status code
    !print(r[1]),   # response headers
    !print(r[2]),   # response body

    val s = tcp_connect_timeout("127.0.0.1", 8080, 3000),
    tcp_send(s, "ping"),
    !print(tcp_recv(s, 64)),
    tcp_close(s),

    # Streaming response body
    val h = http_open("GET", "http://127.0.0.1:8080/big", [], ""),
    !print(http_status(h)),
    !print(http_read(h, 4096)),
    http_close(h),
}
```

Provided: `tcp_connect` / `tcp_connect_timeout`, `tcp_send`, `tcp_recv`,
`tcp_close`, `dns_lookup`, `url_encode`, `http_get`, `http_get_timeout`,
`http_request` / `http_request_timeout` (→ `[status, headers, body]`),
`http_open` / `http_open_timeout`, `http_status`, `http_headers`, `http_read`,
`http_close`.

### JSON API (`std/json.cmltn`)

Available in both the interpreter and native builds. JSON arrays map to lists;
objects map to a list of `[key, value]` two-element lists. The encoder treats a
non-empty list whose every element is a `[string, value]` pair as an object.

```cmltn
uses ("/std/json.cmltn"),

main () {
    val o = json_parse("{\"n\":42,\"items\":[true,null]}"),
    !print(json_get(o, "n")),          # 42
    !print(json_get(o, "items")[0]),   # true
    !print(json_encode(o)),            # {"n":42,"items":[true,null]}
}
```

### Graphics framework

CPU software 3D renderer with animation, image output (PPM/PNG), OBJ/glTF
model loading, and FFmpeg-based MP4 video export. See
[`docs/frameworks/graphics.mdx`](docs/frameworks/graphics.mdx) and
[`examples/graphics_*.cmltn`](examples/).

## Packages and `modded()`

- `cln init` creates `.cmlcfg` and `hello.cmltn` (does **not** create
  `packages/`; that directory is created by `cln mod install`).
- `cln mod add math` records `math` in `.cmlcfg`.
- `cln mod install` resolves transitive dependencies from the local registry
  (`$HOME/.camelthon/registry/<name>/<version>/`), writes `.cmlmod` and
  `.cmlmod.lock`, verifies SHA-256 integrity, and installs into `packages/`.
- A source file declares runtime/library dependencies with `modded(name ...)`.
  When the program runs or is compiled, Camelthon verifies each module is
  installed and merges its `.cmltn` sources (excluding any library `main`), so
  library functions become available. A missing module produces an actionable
  error.

`uses()` merges another source file directly and is intended for local source
sharing; `modded()` is for versioned, installed packages.

## Roadmap to self-hosting

Stage 0 (this repository) provides the bootstrap toolchain. The remaining
stages, tracked in [`docs/ROADMAP.md`](docs/ROADMAP.md), are:

1. Port the lexer/parser to Camelthon and validate against the C bootstrap.
2. Port the interpreter and package/config handling.
3. Port the ARM64 code generator and runtime glue.
4. Bootstrap-chain: build the compiler with itself and verify fixed point.

Self-hosting first requires extending the runtime with richer primitives
(string indexing/slicing, list indexing/append/length, file I/O and a
byte-oriented buffer API) so programs can manipulate source text efficiently.

## Known limitations

- Native output is ARM64-only.
- `try`/`catch` is interpreter-only (native compilation rejects it explicitly).
- Networking supports plain HTTP/1.1 in both backends; TLS/HTTPS and WebSockets
  are not implemented yet, and the standard library has no HTTP server (the
  test suite uses a small C fixture server).
- JSON has no dedicated map type; objects use the documented `[key, value]`
  list convention.
- Native builds have no exceptions: networking/JSON errors are printed to
  stderr and the affected primitive returns `-1`, `""` or `null`. The
  interpreter raises a catchable runtime error instead.
- GUI, database, graphics, audio, game and mobile frameworks are planned
  (see [`docs/ECOSYSTEM_ROADMAP.md`](docs/ECOSYSTEM_ROADMAP.md)); they are not
  yet present.
- The standard library is intentionally small.
- Self-hosting is not complete; the C bootstrap is the current compiler.

## License

MIT License. See [`LICENSE`](LICENSE) for details.