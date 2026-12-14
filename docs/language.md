# Camelthon Language Specification (v0.1.0)

## 1. Executive Summary
Camelthon is an independent, strongly-typed, self-hosting programming language with strict syntax rules including 4-space indentation and mandatory statement-ending commas.

## 2. File Extensions & CLI
- Source extension: `.cmltn`
- Configuration extension: `.cmlcfg`
- CLI binary: `cln`

## 3. Syntax Rules

### 3.1 Main Entry Point
Every executable Camelthon program must define a `main` function:
```camelthon
main () {
    !print("Hello World"),
}
```

### 3.2 Indentation
- Exactly 4 spaces per indentation level.
- Tabs are forbidden.
- Inconsistent indentation causes an `Indentation Error`.
- Multiline string contents do not count toward code indentation.

### 3.3 Commas
A comma `,` is MANDATORY at the end of simple statements:
- Variable declarations (`val x = 1,`, `var y = 2,`)
- Variable assignments (`y = 3,`)
- Function call statements (`!print("hi"),`)
- Return statements (`return x,`)
- Input statements (`val x = !input("prompt: "),`)

Commas are NOT allowed after closing braces of block constructs (`if`, `ifelse`, `else`, `while`, `loop`, `try`, `catch`, function declarations).

### 3.4 Variable Declarations & Reassignment
- `val`: Immutable binding.
- `var`: Mutable variable.
- Type annotations optional: `val name: string = "Nasa",`
- Reassigning `val` raises a Runtime/Compile Error.

### 3.5 Data Types
- `string`: `"text"`
- `int`: `42`
- `float`: `3.14`
- `bool`: `true`, `false`
- `list`: `[1, 2, "three"]`
- `null`: `null`

### 3.6 Functions
Function names are declared directly without keywords:
```camelthon
add (a, b) {
    return a + b,
}
```

### 3.7 Output & Input
- `!print(expr)`: Evaluates expression, prints string representation followed by a newline.
- `!printml(expr)`: Preserves multiline string formatting, strips leading indentation matching the opening quote, preserves blank lines.
- `!input(prompt)`: Displays prompt and returns user input as a string.

### 3.8 Control Flow
- `if (cond) { ... } ifelse (cond) { ... } else { ... }`
- `loop (N) { ... }` (loops N times)
- `while (cond) { ... }`

### 3.9 Error Handling
```camelthon
try {
    # risky code
} catch (err) {
    !print(err),
}
```

### 3.10 Modules & Dependencies
- `uses (...)`: Source inclusion. Takes a parenthesized, comma-separated list of
  **quoted** paths, e.g. `uses ("/lib/math.cmltn", "/lib/text"),`. Paths are
  **project-root absolute**: `/` means the project root discovered from the
  nearest `.cmlcfg`/`.cmlroot`, never the OS root. Relative paths (`lib.cmltn`),
  path traversal (`../`), and non-`.cmltn` extensions are rejected. A `"/dir/*"`
  entry imports every direct `*.cmltn` file in that directory (non-recursive,
  sorted). The closing `)` must be followed by a comma; a trailing comma inside
  the parentheses is optional. Empty declarations and duplicate entries within
  one declaration are rejected; re-importing a module is idempotent and circular
  imports are errors.
- `modded (...)`: Package/dependency declaration using the same quoted-string
  list syntax, e.g. `modded ("math", "database"),`. Entries resolve installed
  packages under `packages/<name>`.

### 3.11 System commands
- `!command(uses: "...", timeout_ms: N)`: Runs a shell command and returns
  `[exit_status, stdout, stderr, timed_out]`. Execution is denied by default;
  grant it via the `system.command` permission in `.cmlcfg`. When the deadline
  expires the process group is killed and `timed_out` is `true`.
