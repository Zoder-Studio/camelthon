# Camelthon self-hosting

This directory is reserved for the Camelthon compiler written in Camelthon
(Stages 1–4). The C implementation under `bootstrap/` is the Stage 0 bootstrap
and remains the reference semantics.

## Staged plan

1. **Lexer + parser in Camelthon**
   - Tokenize `.cmltn` source and build the same AST shape as `bootstrap/`.
   - Validate by diffing parse results against the C parser on `examples/` and
     the test corpus.
2. **Interpreter in Camelthon**
   - Evaluate the AST; match output and error behavior of the C interpreter.
3. **Native backend in Camelthon**
   - Emit ARM64 assembly equivalent to `bootstrap/src/codegen.c`.
4. **Fixed-point bootstrap**
   - Build the Camelthon compiler with the C bootstrap, then rebuild it with
     itself; assert byte-identical or behavior-equivalent output.

## Prerequisite runtime work

Efficient self-hosting needs host primitives that the current language does not
yet expose:

- string indexing, slicing, `length`, and character codes
- list indexing, `append`, `length`, slicing
- file open/read/write/close and directory listing
- a byte buffer / dynamic string builder
- process exit codes and argv access

These should be added to both the interpreter and `cmltn_runtime.c` before the
parser port, then covered by the test suite.

## Conventions

- Keep semantics identical to `bootstrap/`; when the two disagree, the specs in
  `specifications/` are authoritative and both implementations must be fixed.
- The self-hosted toolchain must not depend on the C implementation at runtime.
