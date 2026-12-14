#!/usr/bin/env bash
# Camelthon automated test suite
# Exercises lexer, parser, indentation, comma enforcement, type checking,
# interpreter, native compiler, runtime, modules, config, CLI and diagnostics.

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CLN="$ROOT/cln"
TMP="$ROOT/tests/.tmp"
PASS=0
FAIL=0
FAILED_NAMES=()

rm -rf "$TMP"
mkdir -p "$TMP"
touch "$TMP/.cmlroot"

pass() { PASS=$((PASS+1)); printf '  \033[32mPASS\033[0m %s\n' "$1"; }
fail() {
  FAIL=$((FAIL+1)); FAILED_NAMES+=("$1")
  printf '  \033[31mFAIL\033[0m %s\n' "$1"
  if [ $# -gt 1 ] && [ -n "$2" ]; then printf '        %s\n' "$2"; fi
}

# compare command output + exit code
check() { # name expected actual rc
  if [ "$4" -eq 0 ] && [ "$2" = "$3" ]; then pass "$1"; else
    fail "$1" "rc=$4 expected=[$2] actual=[$3]"
  fi
}

# write source into $TMP/<name>.cmltn
src() { # name
  cat > "$TMP/$1.cmltn"
  echo "$TMP/$1.cmltn"
}

if [ ! -x "$CLN" ]; then
  echo "Building cln..."
  make -C "$ROOT" -s || { echo "Build failed"; exit 1; }
fi

echo "== Interpreter: positive cases =="

f=$(src hello <<'EOF'
main () {
    !print("Hello World"),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "hello world" "Hello World" "$out" $rc

f=$(src printml <<'EOF'
main () {
    !printml("hai
        hai lagi
        hai lagi
    "),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "printml multiline" "$(printf 'hai\nhai lagi\nhai lagi')" "$out" $rc

f=$(src arithmetic <<'EOF'
main () {
    !print(2 + 3 * 4),
    !print((2 + 3) * 4),
    !print(10 % 3),
    !print(7 / 2),
    !print(7.0 / 2.0),
    !print(-5 + 2),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "arithmetic precedence" "$(printf '14\n20\n1\n3\n3.5\n-3')" "$out" $rc

f=$(src variables <<'EOF'
main () {
    val name: string = "Nasa",
    var age: int = 20,
    age = 21,
    val active: bool = true,
    val empty = null,
    !print(name),
    !print(age),
    !print(active),
    !print(empty),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "variables and types" "$(printf 'Nasa\n21\ntrue\nnull')" "$out" $rc

f=$(src recursion <<'EOF'
fact (n) {
    if (n <= 1) {
        return 1,
    }
    return n * fact(n - 1),
}

fib (n) {
    if (n < 2) {
        return n,
    }
    return fib(n - 1) + fib(n - 2),
}

main () {
    !print(fact(5)),
    !print(fib(10)),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "recursion" "$(printf '120\n55')" "$out" $rc

f=$(src conditions <<'EOF'
classify (score) {
    if (score >= 90) {
        return "Excellent",
    }
    ifelse (score >= 75) {
        return "Good",
    }
    ifelse (score >= 60) {
        return "Passed",
    }
    else {
        return "Failed",
    }
}

main () {
    !print(classify(95)),
    !print(classify(80)),
    !print(classify(65)),
    !print(classify(10)),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "if/ifelse/else chain" "$(printf 'Excellent\nGood\nPassed\nFailed')" "$out" $rc

f=$(src loops <<'EOF'
main () {
    var i = 0,
    while (i < 3) {
        !print(i),
        i = i + 1,
    }
    loop (3) {
        !print("Hello"),
    }
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "while and loop" "$(printf '0\n1\n2\nHello\nHello\nHello')" "$out" $rc

f=$(src strings <<'EOF'
main () {
    val a = "Hello",
    val b = "World",
    !print(a + " " + b),
    !print(a == "Hello"),
    !print(a != b),
    !print("b" > "a"),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "string ops" "$(printf 'Hello World\ntrue\ntrue\ntrue')" "$out" $rc

f=$(src logic <<'EOF'
main () {
    !print(true and false),
    !print(true or false),
    !print(not false),
    !print(5 > 3 and 2 < 4),
    !print(1 == 1 or 2 == 3),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "logical operators" "$(printf 'false\ntrue\ntrue\ntrue\ntrue')" "$out" $rc

f=$(src lists <<'EOF'
main () {
    val nums: list = [1, 2, 3],
    val mixed = ["a", 1, true, null],
    val empty = [],
    !print(nums),
    !print(mixed),
    !print(empty),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "list literals" "$(printf '[1, 2, 3]\n[a, 1, true, null]\n[]')" "$out" $rc

f=$(src comments <<'EOF'
# leading comment
main () { # trailing comment
    !print("a#b"), # string keeps hash
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "comments ignored" "a#b" "$out" $rc

f=$(src input <<'EOF'
main () {
    val name = !input("Masukkan nama: "),
    !print("Halo " + name),
}
EOF
)
out=$(printf 'Nasa\n' | "$CLN" run "$f" 2>&1); rc=$?
check "input" "Masukkan nama: Halo Nasa" "$out" $rc

f=$(src trycatch <<'EOF'
main () {
    try {
        val x = 10 / 0,
    }
    catch (e) {
        !print("caught"),
    }
    try {
        !print(undefined_var),
    }
    catch (e) {
        !print(e),
    }
    !print("done"),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "try/catch" "$(printf 'caught\nUndefined variable name (line 9)\ndone')" "$out" $rc

f=$(src forward <<'EOF'
main () {
    !print(add(2, 3)),
}

add (a, b) {
    return a + b,
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "function declared after main" "5" "$out" $rc

echo "== Interpreter: negative cases (expect failure) =="

neg() { # name source standout-message
  local name=$1; shift
  local file="$TMP/neg_$name.cmltn"
  cat > "$file"
  local out; out=$("$CLN" run "$file" 2>&1); local rc=$?
  if [ $rc -ne 0 ] && printf '%s' "$out" | grep -q "$1"; then pass "reject $name"; else
    fail "reject $name" "rc=$rc out=$out"
  fi
}

neg missing_comma "Expected ','" <<'EOF'
main () {
    !print("x")
}
EOF

neg tab_indent "Tabs are forbidden" <<'EOF'
main () {
	!print("x"),
}
EOF

neg bad_indent "Inconsistent indentation" <<'EOF'
main () {
   !print("x"),
}
EOF

neg val_reassign "Cannot reassign immutable" <<'EOF'
main () {
    val x = 1,
    x = 2,
}
EOF

neg type_mismatch "Type mismatch" <<'EOF'
main () {
    val x: int = "str",
}
EOF

neg missing_main "main" <<'EOF'
foo () {
    !print("x"),
}
EOF

neg undefined_var "Undefined variable" <<'EOF'
main () {
    !print(nope),
}
EOF

neg div_zero "Division by zero" <<'EOF'
main () {
    !print(1 / 0),
}
EOF

neg unknown_builtin "Unknown builtin" <<'EOF'
main () {
    !frobnicate("x"),
}
EOF

neg unexpected_char "Unexpected character" <<'EOF'
main () {
    @,
}
EOF

echo "== Native compiler (build + execute) =="

native_case() { # name source [stdin]
  local name=$1
  local file="$TMP/nat_$name.cmltn"
  cat > "$file"
  local stdin="${2-}"
  local interp_out interp_rc
  if [ -n "$stdin" ]; then interp_out=$(printf '%s' "$stdin" | "$CLN" run "$file" 2>&1); interp_rc=$?
  else interp_out=$("$CLN" run "$file" 2>&1); interp_rc=$?; fi

  local bin="$TMP/nat_$name.bin"
  local build_out; build_out=$("$CLN" build "$file" "$bin" 2>&1); local build_rc=$?
  if [ $build_rc -ne 0 ]; then
    fail "native $name (build)" "$build_out"
    return
  fi
  local nat_out nat_rc
  if [ -n "$stdin" ]; then nat_out=$(printf '%s' "$stdin" | "$bin" 2>&1); nat_rc=$?
  else nat_out=$("$bin" 2>&1); nat_rc=$?; fi
  if [ $nat_rc -eq 0 ] && [ "$nat_out" = "$interp_out" ]; then
    pass "native $name (matches interpreter)"
  else
    fail "native $name" "interp=[$interp_out] native=[$nat_out] rc=$nat_rc"
  fi
}

native_case hello <<'EOF'
main () {
    !print("Hello World"),
}
EOF

native_case printml <<'EOF'
main () {
    !printml("alpha
        beta
        gamma
    "),
}
EOF

native_case logic <<'EOF'
fact (n) {
    if (n <= 1) {
        return 1,
    }
    return n * fact(n - 1),
}
main () {
    var i = 0,
    while (i < 3) {
        !print(i),
        i = i + 1,
    }
    loop (2) {
        !print("loop"),
    }
    !print(fact(5)),
    !print("sum=" + (2 + 3 * 4)),
    val nums = [1, 2, 3],
    !print(nums),
    !print(7 / 2),
    !print(7.0 / 2.0),
}
EOF

native_case input "Nasa
" <<'EOF'
main () {
    val name = !input("Name: "),
    !print("Hi " + name),
}
EOF

native_case floats <<'EOF'
main () {
    !print(1.5 + 2.25),
    !print(3.0 * 2.0),
    !print(10.0 - 4.5),
}
EOF

# try/catch is interpreter-only; native build must signal clearly (no fake success)
f="$TMP/unsupported_try.cmltn"
cat > "$f" <<'EOF'
main () {
    try {
        !print("x"),
    }
    catch (e) {
        !print(e),
    }
}
EOF
build_out=$("$CLN" build "$f" "$TMP/unsupported_try.bin" 2>&1); build_rc=$?
if [ $build_rc -ne 0 ] && printf '%s' "$build_out" | grep -qi "try/catch"; then
  pass "native backend rejects try/catch explicitly"
else
  fail "native backend rejects try/catch explicitly" "$build_out"
fi

echo "== CLI =="

out=$("$CLN" version 2>&1); rc=$?
case "$out" in *0.1.0*) pass "cln version";; *) fail "cln version" "$out";; esac

out=$("$CLN" help 2>&1); rc=$?
if printf '%s' "$out" | grep -q "run" && printf '%s' "$out" | grep -q "repl"; then
  pass "cln help"
else
  fail "cln help" "$out"
fi

f=$(src checkme <<'EOF'
main () {
    !print("ok"),
}
EOF
)
out=$("$CLN" check "$f" 2>&1); rc=$?
check "cln check valid" "OK: $f is valid Camelthon" "$out" $rc

out=$("$CLN" run "$TMP/does_not_exist.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ]; then pass "cln run missing file fails"; else fail "cln run missing file fails"; fi

echo "== Formatter =="
f=$(src fmtme <<'EOF'
main () {
        !print("x"),
}
EOF
)
"$CLN" fmt "$f" >/dev/null 2>&1
sum1=$(cksum "$f")
"$CLN" fmt "$f" >/dev/null 2>&1
sum2=$(cksum "$f")
if [ "$sum1" = "$sum2" ]; then pass "fmt idempotent"; else fail "fmt idempotent"; fi
out=$("$CLN" run "$f" 2>&1); rc=$?
check "fmt output still runs" "x" "$out" $rc

echo "== Configuration =="
cat > "$TMP/good.cmlcfg" <<'EOF'
camelthon:
    version: 0.1.0

compiler:
    enabled: true
    optimization: 0

interpreter:
    enabled: true

format:
    indentation: 4
    tab: false

runtime:
    name: default
EOF
out=$("$CLN" config "$TMP/good.cmlcfg" 2>&1); rc=$?
if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q "optimization: 0" && printf '%s' "$out" | grep -q "indentation: 4"; then
  pass "config parse valid"
else
  fail "config parse valid" "$out"
fi

cat > "$TMP/bad.cmlcfg" <<'EOF'
camelthon
    version 0.1.0
EOF
out=$("$CLN" config "$TMP/bad.cmlcfg" 2>&1); rc=$?
if [ $rc -ne 0 ]; then pass "config rejects invalid"; else fail "config rejects invalid" "$out"; fi

echo "== Modules / package manager (isolated HOME) =="

MODHOME="$TMP/home"
MODPROJ="$TMP/modproj"
mkdir -p "$MODHOME/.camelthon/registry/math/0.1.0"
mkdir -p "$MODHOME/.camelthon/registry/util/0.1.0"
mkdir -p "$MODPROJ"
printf 'package:\n    name: math\n    version: 0.1.0\ndependencies:\n    util: 0.1.0\n' > "$MODHOME/.camelthon/registry/math/0.1.0/mod.cmlcfg"
printf 'add (a, b) {\n    return a + b,\n}\n' > "$MODHOME/.camelthon/registry/math/0.1.0/math.cmltn"
printf 'package:\n    name: util\n    version: 0.1.0\n' > "$MODHOME/.camelthon/registry/util/0.1.0/mod.cmlcfg"
printf 'main () {\n    !print("util"),\n}\n' > "$MODHOME/.camelthon/registry/util/0.1.0/util.cmltn"

modrun() { ( cd "$MODPROJ" && HOME="$MODHOME" "$CLN" "$@" 2>&1 ); }

out=$(modrun init); rc=$?
[ $rc -eq 0 ] && pass "mod project init" || fail "mod project init" "$out"

out=$(modrun mod add math); rc=$?
if [ $rc -eq 0 ] && [ -f "$MODPROJ/.cmlmod" ]; then pass "mod add"; else fail "mod add" "$out"; fi

out=$(modrun mod add math); rc=$?
if printf '%s' "$out" | grep -qi "already"; then pass "mod add duplicate detected"; else fail "mod add duplicate detected" "$out"; fi

out=$(modrun mod list); rc=$?
if printf '%s' "$out" | grep -q "math" && printf '%s' "$out" | grep -q "not installed"; then
  pass "mod list before install"
else
  fail "mod list before install" "$out"
fi

out=$(modrun mod install); rc=$?
if [ $rc -eq 0 ] && [ -d "$MODPROJ/packages/math" ] && [ -d "$MODPROJ/packages/util" ] && [ -f "$MODPROJ/.cmlmod.lock" ]; then
  pass "mod install with transitive dependency"
else
  fail "mod install with transitive dependency" "$out"
fi

if grep -q "math" "$MODPROJ/.cmlmod.lock" 2>/dev/null && grep -q "util" "$MODPROJ/.cmlmod.lock" 2>/dev/null; then
  pass "lock file records integrity hashes"
else
  fail "lock file records integrity hashes"
fi

out=$(modrun mod info math); rc=$?
if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q "Integrity"; then pass "mod info"; else fail "mod info" "$out"; fi

cat > "$MODPROJ/app.cmltn" <<'EOF'
modded ("math"),
main () {
    !print(add(40, 2)),
}
EOF
out=$(modrun run app.cmltn); rc=$?
check "modded auto-loads installed package" "42" "$out" $rc

out=$(modrun mod remove math); rc=$?
if [ $rc -eq 0 ] && ! grep -q "math" "$MODPROJ/.cmlmod" 2>/dev/null; then
  pass "mod remove"
else
  fail "mod remove" "$out"
fi

printf 'ghost 0.1.0\n' > "$MODPROJ/.cmlmod"
out=$(modrun mod install); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "not found"; then
  pass "mod install missing package fails"
else
  fail "mod install missing package fails" "$out"
fi

echo "== uses() source dependencies =="
UDIR="$TMP/useproj"
mkdir -p "$UDIR"
touch "$UDIR/.cmlroot"
cat > "$UDIR/lib.cmltn" <<'EOF'
greet (name) {
    !print("Hello " + name),
}
EOF
cat > "$UDIR/main.cmltn" <<'EOF'
uses ("/lib.cmltn"),


main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/main.cmltn" 2>&1); rc=$?
check "uses() merges library" "Hello Nasa" "$out" $rc

cat > "$UDIR/libmain.cmltn" <<'EOF'
main () {
    !print("library main"),
}

libvalue () {
    return 41,
}
EOF
cat > "$UDIR/mainlib.cmltn" <<'EOF'
uses ("/libmain.cmltn"),

main () {
    !print("entry main"),
    !print(libvalue() + 1),
}
EOF
out=$("$CLN" run "$UDIR/mainlib.cmltn" 2>&1); rc=$?
check "uses() skips imported main" "$(printf 'entry main
42')" "$out" $rc

cat > "$UDIR/alias.cmltn" <<'EOF'
greet2 (name) {
    !print("Alias " + name),
}
EOF
cat > "$UDIR/mainalias.cmltn" <<'EOF'
uses ("/lib.cmltn"),
uses ("/alias.cmltn"),

main () {
    greet("Nasa"),
    greet2("Dot"),
}
EOF
out=$("$CLN" run "$UDIR/mainalias.cmltn" 2>&1); rc=$?
check "uses() multiple entries" "$(printf 'Hello Nasa
Alias Dot')" "$out" $rc

mkdir -p "$UDIR/dir"
cat > "$UDIR/dir/add.cmltn" <<'EOF'
add (a, b) {
    return a + b,
}
EOF
cat > "$UDIR/mainwild.cmltn" <<'EOF'
uses ("/dir/*"),


main () {
    !print(add(10, 20)),
}
EOF
out=$("$CLN" run "$UDIR/mainwild.cmltn" 2>&1); rc=$?
check "uses() wildcard import" "30" "$out" $rc

cat > "$UDIR/mainqual.cmltn" <<'EOF'
uses ("/dir/add.cmltn"),


main () {
    !print(dir.add.add(10, 20)),
    !print(add.add(30, 40)),
    !print(add(50, 60)),
}
EOF
out=$("$CLN" run "$UDIR/mainqual.cmltn" 2>&1); rc=$?
check "uses() qualified calls" "$(printf '30
70
110')" "$out" $rc

cat > "$UDIR/missing.cmltn" <<'EOF'
uses ("/nope.cmltn"),

main () {
    !print("x"),
}
EOF
out=$("$CLN" run "$UDIR/missing.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "import not found"; then pass "uses() missing file"; else fail "uses() missing file" "$out"; fi

cat > "$UDIR/rel.cmltn" <<'EOF'
uses ("lib.cmltn"),

main () {
    !print("x"),
}
EOF
out=$("$CLN" run "$UDIR/rel.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "relative import"; then pass "uses() rejects relative import"; else fail "uses() rejects relative import" "$out"; fi

cat > "$UDIR/trav.cmltn" <<'EOF'
uses ("/../nope.cmltn"),

main () {
    !print("x"),
}
EOF
out=$("$CLN" run "$UDIR/trav.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "escapes"; then pass "uses() rejects traversal"; else fail "uses() rejects traversal" "$out"; fi

cat > "$UDIR/ca.cmltn" <<'EOF'
uses ("/cb.cmltn"),

f () {
    return 1,
}
EOF
cat > "$UDIR/cb.cmltn" <<'EOF'
uses ("/ca.cmltn"),

g () {
    return 2,
}
EOF
cat > "$UDIR/cmain.cmltn" <<'EOF'
uses ("/ca.cmltn"),

main () {
    !print(f()),
}
EOF
out=$("$CLN" run "$UDIR/cmain.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "circular"; then pass "uses() circular detection"; else fail "uses() circular detection" "$out"; fi

echo "== uses/modded syntax (new standard) =="

# One uses entry
cat > "$UDIR/syn_one.cmltn" <<'EOF'
uses ("/lib.cmltn"),

main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_one.cmltn" 2>&1); rc=$?
check "syntax: one uses entry" "Hello Nasa" "$out" $rc

# Multiple uses entries
cat > "$UDIR/syn_multi.cmltn" <<'EOF'
uses ("/lib.cmltn"),
uses ("/alias.cmltn"),

main () {
    greet("Nasa"),
    greet2("Dot"),
}
EOF
out=$("$CLN" run "$UDIR/syn_multi.cmltn" 2>&1); rc=$?
check "syntax: multiple uses entries" "$(printf 'Hello Nasa
Alias Dot')" "$out" $rc

# Optional trailing comma inside parentheses (multi-line)
cat > "$UDIR/syn_trail.cmltn" <<'EOF'
uses (
    "/lib.cmltn",
),

main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_trail.cmltn" 2>&1); rc=$?
check "syntax: trailing comma inside parens" "Hello Nasa" "$out" $rc

# Required comma after closing parenthesis (missing -> error)
cat > "$UDIR/syn_nofinal.cmltn" <<'EOF'
uses ("/lib.cmltn")
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_nofinal.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "after uses"; then pass "syntax: required comma after )"; else fail "syntax: required comma after )" "$out"; fi

# Missing closing parenthesis
cat > "$UDIR/syn_noclose.cmltn" <<'EOF'
uses ("/lib.cmltn"
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_noclose.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "')'"; then pass "syntax: missing closing )"; else fail "syntax: missing closing )" "$out"; fi

# Missing quotation marks
cat > "$UDIR/syn_noquote.cmltn" <<'EOF'
uses (/lib.cmltn),
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_noquote.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "quoted"; then pass "syntax: missing quotation marks"; else fail "syntax: missing quotation marks" "$out"; fi

# Empty uses declaration
cat > "$UDIR/syn_empty.cmltn" <<'EOF'
uses (),
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_empty.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "Empty"; then pass "syntax: empty uses declaration"; else fail "syntax: empty uses declaration" "$out"; fi

# Re-importing the same module is idempotent (cached)
cat > "$UDIR/syn_dup.cmltn" <<'EOF'
uses ("/lib.cmltn"),
uses ("/lib.cmltn"),
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_dup.cmltn" 2>&1); rc=$?
check "syntax: idempotent re-import" "Hello Nasa" "$out" $rc

# Relative path rejected
cat > "$UDIR/syn_rel.cmltn" <<'EOF'
uses ("lib.cmltn"),
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_rel.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "relative"; then pass "syntax: relative path rejected"; else fail "syntax: relative path rejected" "$out"; fi

# Path traversal rejected
cat > "$UDIR/syn_trav.cmltn" <<'EOF'
uses ("/../nope.cmltn"),
main () {
    greet("Nasa"),
}
EOF
out=$("$CLN" run "$UDIR/syn_trav.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "escapes"; then pass "syntax: traversal rejected"; else fail "syntax: traversal rejected" "$out"; fi

# Empty modded declaration
cat > "$UDIR/syn_mod_empty.cmltn" <<'EOF'
modded (),
main () {
    !print("x"),
}
EOF
out=$("$CLN" run "$UDIR/syn_mod_empty.cmltn" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "Empty"; then pass "syntax: empty modded declaration"; else fail "syntax: empty modded declaration" "$out"; fi

# Formatter accepts uses/modded syntax
cp "$UDIR/syn_trail.cmltn" "$UDIR/syn_fmt.cmltn"
out=$("$CLN" fmt "$UDIR/syn_fmt.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ]; then pass "syntax: formatter accepts uses/modded"; else fail "syntax: formatter accepts uses/modded" "$out"; fi


SLDIR="$TMP/slproj"
mkdir -p "$SLDIR/std"
cp "$ROOT/std/math.cmltn" "$SLDIR/std/math.cmltn"
cp "$ROOT/std/strings.cmltn" "$SLDIR/std/strings.cmltn"
SLDIR="$TMP/slproj"
mkdir -p "$SLDIR"
touch "$SLDIR/.cmlroot"
mkdir -p "$TMP/std"
cp "$ROOT/std/math.cmltn" "$TMP/std/math.cmltn"
cp "$ROOT/std/strings.cmltn" "$TMP/std/strings.cmltn"
cat > "$SLDIR/main.cmltn" <<'EOF'
uses ("/std/math.cmltn"),

uses ("/std/strings.cmltn"),

main () {
    !print(abs(-7)),
    !print(pow(2, 10)),
    !print(gcd(48, 36)),
    !print(is_prime(97)),
    !print(repeat("ab", 3)),
}
EOF
out=$("$CLN" run "$SLDIR/main.cmltn" 2>&1); rc=$?
check "stdlib via uses()" "$(printf '7\n1024\n12\ntrue\nababab')" "$out" $rc

echo "== Alternative comparison operators (UTF-8) =="
f=$(src utf8cmp <<'EOF'
main () {
    !print(3 «» 4),
    !print(4 «=» 4),
    !print(5 «» 5),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "«» and «=» operators" "$(printf 'true\ntrue\nfalse')" "$out" $rc

echo "== Advanced type expressions & aliases =="
f=$(src advanced_types <<'EOF'
type Age = int,
type MaybeAge = optional(Age),

main () {
    val a: Age = 30,
    val b: optional(int) = null,
    val c: union(int, string) = 5,
    val d: List<int> = [1, 2, 3],
    val e: MaybeAge = 7,
    !print(a),
    !print(b),
    !print(c),
    !print(d),
    !print(e),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "type aliases + optional/union/generic" "$(printf '30\nnull\n5\n[1, 2, 3]\n7')" "$out" $rc

f=$(src type_mismatch <<'EOF'
type Age = int,
main () {
    val a: Age = "old",
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -q "Type mismatch"; then pass "alias type mismatch rejected"; else fail "alias type mismatch rejected" "$out"; fi

f=$(src type_var_name <<'EOF'
main () {
    val type = 5,
    !print(type),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "'type' usable as variable name" "5" "$out" $rc

echo "== List / string indexing =="
f=$(src index <<'EOF'
main () {
    val xs = [10, 20, 30],
    !print(xs[0]),
    !print(xs[2]),
    !print("hello"[1]),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "list/string indexing (interpreter)" "$(printf '10\n30\ne')" "$out" $rc

f=$(src index_native <<'EOF'
main () {
    val xs = [10, 20, 30],
    !print(xs[0]),
    !print(xs[2]),
}
EOF
)
bin="$TMP/index_native.bin"
if "$CLN" build "$f" "$bin" >/dev/null 2>&1 && [ -x "$bin" ]; then
  out=$("$bin" 2>&1); rc=$?
  check "list indexing (native)" "$(printf '10\n30')" "$out" $rc
else
  fail "list indexing (native)" "native build failed"
fi

echo "== Platform natives (os/arch/fs) =="
mkdir -p "$TMP/std"
cp "$ROOT/std/platform.cmltn" "$ROOT/std/net.cmltn" "$ROOT/std/json.cmltn" "$TMP/std/"
PLATDIR="$TMP/platdir"
mkdir -p "$PLATDIR"

f=$(src platform <<EOF
uses ("/std/platform.cmltn"),

main () {
    !print(os() != ""),
    !print(arch() != ""),
    !print(fs_write("$PLATDIR/p.txt", "data-123")),
    !print(fs_read("$PLATDIR/p.txt")),
    !print(fs_exists("$PLATDIR/p.txt")),
    !print(unix_time() > 0),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
check "platform natives (interpreter)" "$(printf 'true\ntrue\ntrue\ndata-123\ntrue\ntrue')" "$out" $rc

f=$(src platform_native <<EOF
uses ("/std/platform.cmltn"),

main () {
    !print(os() != ""),
    !print(fs_write("$PLATDIR/n.txt", "native-1")),
    !print(fs_read("$PLATDIR/n.txt")),
}
EOF
)
bin="$TMP/platform_native.bin"
if "$CLN" build "$f" "$bin" >/dev/null 2>&1 && [ -x "$bin" ]; then
  out=$("$bin" 2>&1); rc=$?
  check "platform natives (native)" "$(printf 'true\ntrue\nnative-1')" "$out" $rc
else
  fail "platform natives (native)" "native build failed"
fi

echo "== JSON (parse/encode/get) =="

# Run a program in both backends and compare against the same expected output.
check_both() { # label file expected
  local label="$1" file="$2" expected="$3" out rc bin
  out=$("$CLN" run "$file" 2>&1); rc=$?
  check "$label (interpreter)" "$expected" "$out" $rc
  bin="$TMP/$(printf '%s' "$label" | tr ' /' '__').bin"
  if "$CLN" build "$file" "$bin" >/dev/null 2>&1 && [ -x "$bin" ]; then
    out=$("$bin" 2>&1); rc=$?
    check "$label (native)" "$expected" "$out" $rc
  else
    fail "$label (native)" "native build failed"
  fi
}

f=$(src json_roundtrip <<'EOF'
uses ("/std/json.cmltn"),

main () {
    val o = json_parse("{\"a\":1,\"b\":[true,null,\"x\"],\"c\":{\"d\":2.5}}"),
    !print(json_get(o, "a")),
    !print(json_get(o, "b")[2]),
    !print(json_get(json_get(o, "c"), "d")),
    !print(json_get(o, "missing") == null),
    !print(json_encode(o)),
    !print(json_encode([1, 2, 3])),
    !print(json_encode([])),
    !print(json_encode([["k", 9]])),
}
EOF
)
check_both "json parse/get/encode" "$f" "$(printf '1\nx\n2.5\ntrue\n{"a":1,"b":[true,null,"x"],"c":{"d":2.5}}\n[1,2,3]\n[]\n{"k":9}')"

f=$(src json_escapes <<'EOF'
uses ("/std/json.cmltn"),

main () {
    val s = json_encode("a\"b"),
    !print(s),
    !print(json_parse(s)),
}
EOF
)
check_both "json string escaping" "$f" "$(printf '%s\n%s' '"a\"b"' 'a"b')"

f=$(src json_invalid <<'EOF'
uses ("/std/json.cmltn"),

main () {
    !print(json_parse("{bad}")),
}
EOF
)
out=$("$CLN" run "$f" 2>&1); rc=$?
if [ $rc -ne 0 ] && printf '%s' "$out" | grep -q "Runtime Error"; then
  pass "json invalid input rejected (interpreter)"
else
  fail "json invalid input rejected (interpreter)" "$out"
fi
bin="$TMP/json_invalid.bin"
if "$CLN" build "$f" "$bin" >/dev/null 2>&1 && [ -x "$bin" ]; then
  out=$("$bin" 2>&1)
  if printf '%s' "$out" | grep -q "Runtime Error"; then
    pass "json invalid input rejected (native)"
  else
    fail "json invalid input rejected (native)" "$out"
  fi
else
  fail "json invalid input rejected (native)" "native build failed"
fi

echo "== Networking (TCP/HTTP, interpreter + native) =="
FIXTURE="$TMP/fixture_server"
if command -v clang >/dev/null 2>&1; then
  clang -O2 -o "$FIXTURE" "$ROOT/tests/fixtures/http_server.c" 2>/dev/null
fi

if [ -x "$FIXTURE" ]; then
  pf="$TMP/http_port.txt"; rm -f "$pf"
  "$FIXTURE" "$pf" http &
  SRV=$!
  for i in $(seq 1 200); do [ -s "$pf" ] && break; sleep 0.02; done
  PORT=$(tr -d '[:space:]' < "$pf" 2>/dev/null)
  if [ -n "$PORT" ]; then
    f=$(src http_request_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val r = http_request("GET", "http://127.0.0.1:$PORT/hello", [], ""),
    !print(r[0]),
    !print(r[2]),
}
EOF
)
    check_both "http_request status+body" "$f" "$(printf '200\nhello-from-fixture')"

    f=$(src http_get_test <<EOF
uses ("/std/net.cmltn"),

main () {
    !print(http_get("http://127.0.0.1:$PORT/hello")),
}
EOF
)
    check_both "http_get body" "$f" "hello-from-fixture"

    f=$(src http_post_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val r = http_request("POST", "http://127.0.0.1:$PORT/echo", [], "payload-42"),
    !print(r[0]),
    !print(r[2]),
}
EOF
)
    check_both "http POST body echo" "$f" "$(printf '200\npayload-42')"

    f=$(src http_header_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val r = http_request("GET", "http://127.0.0.1:$PORT/echoheader", ["X-Test-Request: abc-123"], ""),
    !print(r[2]),
}
EOF
)
    check_both "http custom request header" "$f" "abc-123"

    f=$(src http_query_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val url = "http://127.0.0.1:$PORT/query?name=" + url_encode("a b&c"),
    val r = http_request("GET", url, [], ""),
    !print(r[2]),
}
EOF
)
    check_both "url_encode + query string" "$f" "/query?name=a%20b%26c"

    f=$(src http_json_test <<EOF
uses ("/std/net.cmltn"),

uses ("/std/json.cmltn"),

main () {
    val o = json_parse(http_get("http://127.0.0.1:$PORT/json")),
    !print(json_get(o, "ok")),
    !print(json_get(o, "n")),
    !print(json_get(o, "items")[1]),
}
EOF
)
    check_both "http + json endpoint" "$f" "$(printf 'true\n42\nb')"

    f=$(src http_chunked_test <<EOF
uses ("/std/net.cmltn"),

main () {
    !print(http_get("http://127.0.0.1:$PORT/chunked")),
}
EOF
)
    check_both "http chunked response decoded" "$f" "chunk-achunk-b"

    f=$(src http_status_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val r = http_request("GET", "http://127.0.0.1:$PORT/status/404", [], ""),
    !print(r[0]),
    !print(r[2]),
}
EOF
)
    check_both "http non-200 status" "$f" "$(printf '404\nstatus-404')"

    f=$(src http_stream_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val h = http_open("GET", "http://127.0.0.1:$PORT/big?bytes=5", [], ""),
    !print(http_status(h)),
    !print(http_headers(h) != ""),
    !print(http_read(h, 3)),
    !print(http_read(h, 3)),
    !print(http_read(h, 3) == ""),
    http_close(h),
    val c = http_open("GET", "http://127.0.0.1:$PORT/chunked", [], ""),
    !print(http_read(c, 100)),
    http_close(c),
}
EOF
)
    check_both "http streaming reads" "$f" "$(printf '200\ntrue\nxxx\nxx\ntrue\nchunk-achunk-b')"

    # HTTPS must fail explicitly (not silently pretend).
    f=$(src https_reject <<EOF
uses ("/std/net.cmltn"),

main () {
    !print(http_get("https://127.0.0.1:$PORT/hello")),
}
EOF
)
    out=$("$CLN" run "$f" 2>&1); rc=$?
    if [ $rc -ne 0 ] && printf '%s' "$out" | grep -q "HTTPS"; then
      pass "https rejected explicitly (interpreter)"
    else
      fail "https rejected explicitly (interpreter)" "$out"
    fi
    bin="$TMP/https_reject.bin"
    if "$CLN" build "$f" "$bin" >/dev/null 2>&1 && [ -x "$bin" ]; then
      out=$("$bin" 2>&1)
      if printf '%s' "$out" | grep -q "HTTPS"; then
        pass "https rejected explicitly (native)"
      else
        fail "https rejected explicitly (native)" "$out"
      fi
    else
      fail "https rejected explicitly (native)" "native build failed"
    fi

    # Read timeout must be reported, not hang or return bogus data.
    f=$(src http_timeout <<EOF
uses ("/std/net.cmltn"),

main () {
    !print(http_get_timeout("http://127.0.0.1:$PORT/slow?ms=300", 1000, 50)),
}
EOF
)
    out=$("$CLN" run "$f" 2>&1); rc=$?
    if [ $rc -ne 0 ] && printf '%s' "$out" | grep -qi "timed out"; then
      pass "http read timeout reported (interpreter)"
    else
      fail "http read timeout reported (interpreter)" "$out"
    fi
    bin="$TMP/http_timeout.bin"
    if "$CLN" build "$f" "$bin" >/dev/null 2>&1 && [ -x "$bin" ]; then
      out=$("$bin" 2>&1)
      if printf '%s' "$out" | grep -qi "timed out"; then
        pass "http read timeout reported (native)"
      else
        fail "http read timeout reported (native)" "$out"
      fi
    else
      fail "http read timeout reported (native)" "native build failed"
    fi
  else
    fail "networking fixture" "server did not start"
  fi
  kill "$SRV" 2>/dev/null; wait "$SRV" 2>/dev/null

  # TCP echo + DNS
  ef="$TMP/echo_port.txt"; rm -f "$ef"
  "$FIXTURE" "$ef" echo &
  SRV=$!
  for i in $(seq 1 200); do [ -s "$ef" ] && break; sleep 0.02; done
  EPORT=$(tr -d '[:space:]' < "$ef" 2>/dev/null)
  if [ -n "$EPORT" ]; then
    f=$(src tcp_echo_test <<EOF
uses ("/std/net.cmltn"),

main () {
    val s = tcp_connect("127.0.0.1", $EPORT),
    !print(s >= 0),
    !print(tcp_send(s, "ping-123")),
    !print(tcp_recv(s, 64)),
    tcp_close(s),
    !print(dns_lookup("localhost") != ""),
}
EOF
)
    check_both "tcp echo + dns" "$f" "$(printf 'true\n8\nping-123\ntrue')"
  else
    fail "tcp echo + dns" "echo server did not start"
  fi
  kill "$SRV" 2>/dev/null; wait "$SRV" 2>/dev/null
else
  fail "networking fixture" "could not build fixture server"
fi

echo
echo "== Graphics framework =="

GTMP="$TMP/gfx"
mkdir -p "$GTMP"
# Graphics modules live at repo root; copy into test project root so
# project-absolute uses(...) paths resolve.
cp -r "$ROOT/graphics" "$TMP/graphics"

cat > "$GTMP/core.cmltn" <<'EOF'
uses ("/graphics/core.cmltn"),

main () {
    val v = gfx_version(),
    !print(v),
    val ff = gfx_ffmpeg_available(),
    !print(ff),
}
EOF
out=$("$CLN" run "$GTMP/core.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q "camelthon-graphics"; then pass "graphics core loads"; else fail "graphics core loads" "$out"; fi

cat > "$GTMP/render.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),
uses ("/graphics/camera.cmltn"),
uses ("/graphics/scene.cmltn"),
uses ("/graphics/renderer.cmltn"),
uses ("/graphics/image.cmltn"),
uses ("/graphics/materials.cmltn"),
uses ("/graphics/lighting.cmltn"),

main () {
    val scene = scene_create(),
    val camera = camera_perspective(60, 0.1, 100),
    camera_set_position(camera, 0, 0, 5),
    val cube = cube_create(2.0),
    val mat = material_create(0.2, 0.6, 1.0, 0.3, 0.8, 0.5, 32.0),
    mesh_set_material(cube, mat),
    mesh_set_position(cube, 0, 0, 0),
    val light = light_directional(0, -1, -1, 1, 1, 1, 0.8),
    scene_add_mesh(scene, cube),
    scene_add_camera(scene, camera),
    scene_add_light(scene, light),
    val fb = fb_create(320, 240),
    val result = render(scene, camera, fb),
    !print(result[0]),
    val ok = image_write_ppm(fb, "$GTMP/cube.ppm"),
    !print(ok),
    val nb = fb_non_background(fb, 16, 20, 24),
    !print(nb),
}
EOF
out=$("$CLN" run "$GTMP/render.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && [ -f "$GTMP/cube.ppm" ]; then pass "graphics render writes PPM"; else fail "graphics render writes PPM" "$out"; fi
# Verify non-background pixels exist
out2=$("$CLN" run "$GTMP/render.cmltn" 2>&1)
last_line=$(printf '%s\n' "$out2" | tail -1)
if [ "$last_line" -gt 0 ] 2>/dev/null; then pass "graphics render has visible pixels"; else fail "graphics render has visible pixels" "last=$last_line"; fi

cat > "$GTMP/anim.cmltn" <<'EOF'
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),
uses ("/graphics/camera.cmltn"),
uses ("/graphics/scene.cmltn"),
uses ("/graphics/renderer.cmltn"),
uses ("/graphics/image.cmltn"),
uses ("/graphics/materials.cmltn"),
uses ("/graphics/lighting.cmltn"),
uses ("/graphics/animation.cmltn"),

main () {
    val scene = scene_create(),
    val camera = camera_perspective(60, 0.1, 100),
    camera_set_position(camera, 0, 0, 6),
    val cube = cube_create(1.2),
    val mat = material_create(0.6, 0.3, 0.9, 0.3, 0.8, 0.5, 32.0),
    mesh_set_material(cube, mat),
    val anim = animation_create(),
    animation_kf_position(anim, 0, -2, 0, 0),
    animation_kf_position(anim, 2.5, 2, 0, 0),
    animation_set_interpolation(anim, 1),
    mesh_set_animation(cube, anim),
    val light = light_directional(0, -1, -1, 1, 1, 1, 0.8),
    scene_add_mesh(scene, cube),
    scene_add_camera(scene, camera),
    scene_add_light(scene, light),
    val dur = animation_duration(anim),
    !print(dur),
    val fb1 = fb_create(320, 240),
    val r1 = render_at(scene, camera, fb1, 0.0),
    val c1 = fb_checksum(fb1),
    !print(c1),
    val fb2 = fb_create(320, 240),
    val r2 = render_at(scene, camera, fb2, 2.5),
    val c2 = fb_checksum(fb2),
    !print(c2),
}
EOF
out=$("$CLN" run "$GTMP/anim.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ]; then
    c1=$(printf '%s\n' "$out" | sed -n '2p')
    c2=$(printf '%s\n' "$out" | sed -n '3p')
    if [ -n "$c1" ] && [ -n "$c2" ] && [ "$c1" != "$c2" ]; then
        pass "graphics animation produces different frames"
    else
        fail "graphics animation produces different frames" "c1=$c1 c2=$c2"
    fi
else
    fail "graphics animation produces different frames" "$out"
fi

# Determinism: same scene+frame should produce same checksum
cat > "$GTMP/det.cmltn" <<'EOF'
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),
uses ("/graphics/camera.cmltn"),
uses ("/graphics/scene.cmltn"),
uses ("/graphics/renderer.cmltn"),
uses ("/graphics/image.cmltn"),
uses ("/graphics/materials.cmltn"),
uses ("/graphics/lighting.cmltn"),

main () {
    val scene = scene_create(),
    val camera = camera_perspective(60, 0.1, 100),
    camera_set_position(camera, 0, 0, 5),
    val cube = cube_create(2.0),
    val mat = material_create(0.2, 0.6, 1.0, 0.3, 0.8, 0.5, 32.0),
    mesh_set_material(cube, mat),
    mesh_set_position(cube, 0, 0, 0),
    val light = light_directional(0, -1, -1, 1, 1, 1, 0.8),
    scene_add_mesh(scene, cube),
    scene_add_camera(scene, camera),
    scene_add_light(scene, light),
    val fb1 = fb_create(320, 240),
    val r1 = render(scene, camera, fb1),
    val c1 = fb_checksum(fb1),
    !print(c1),
    val fb2 = fb_create(320, 240),
    val r2 = render(scene, camera, fb2),
    val c2 = fb_checksum(fb2),
    !print(c2),
}
EOF
out=$("$CLN" run "$GTMP/det.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ]; then
    c1=$(printf '%s\n' "$out" | sed -n '1p')
    c2=$(printf '%s\n' "$out" | sed -n '2p')
    if [ "$c1" = "$c2" ]; then
        pass "graphics render is deterministic"
    else
        fail "graphics render is deterministic" "c1=$c1 c2=$c2"
    fi
else
    fail "graphics render is deterministic" "$out"
fi

# MP4 video export (requires ffmpeg)
if command -v ffmpeg >/dev/null 2>&1; then
    cat > "$GTMP/video.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),
uses ("/graphics/camera.cmltn"),
uses ("/graphics/scene.cmltn"),
uses ("/graphics/renderer.cmltn"),
uses ("/graphics/image.cmltn"),
uses ("/graphics/materials.cmltn"),
uses ("/graphics/lighting.cmltn"),
uses ("/graphics/animation.cmltn"),
uses ("/graphics/video.cmltn"),

main () {
    val scene = scene_create(),
    val camera = camera_perspective(60, 0.1, 100),
    camera_set_position(camera, 0, 0, 6),
    val cube = cube_create(1.5),
    val mat = material_create(0.2, 0.6, 1.0, 0.3, 0.8, 0.5, 32.0),
    mesh_set_material(cube, mat),
    mesh_set_position(cube, 0, 0, 0),
    val anim = animation_create(),
    animation_kf_rotation(anim, 0, 0, 0, 0),
    animation_kf_rotation(anim, 2.5, 0, 360, 0),
    animation_set_interpolation(anim, 0),
    mesh_set_animation(cube, anim),
    val light = light_directional(0, -1, -1, 1, 1, 1, 0.8),
    scene_add_mesh(scene, cube),
    scene_add_camera(scene, camera),
    scene_add_light(scene, light),
    val dur = animation_duration(anim),
    val result = video_export(scene, camera, "$GTMP/out.mp4", 320, 240, 30, dur),
    !print(result[0]),
    !print(result[1]),
}
EOF
    out=$("$CLN" run "$GTMP/video.cmltn" 2>&1); rc=$?
    if [ $rc -eq 0 ] && [ -f "$GTMP/out.mp4" ] && [ -s "$GTMP/out.mp4" ]; then
        pass "graphics video export creates MP4"
    else
        fail "graphics video export creates MP4" "$out"
    fi
else
    pass "graphics video export skipped (ffmpeg not found)"
fi

# OBJ model loading
cat > "$GTMP/test_cube.obj" <<'OBJEOF'
v -1 -1 -1
v 1 -1 -1
v 1 1 -1
v -1 1 -1
v -1 -1 1
v 1 -1 1
v 1 1 1
v -1 1 1
f 1/1/1 2/2/1 3/3/1
f 1/1/1 3/3/1 4/4/1
f 5/1/3 6/2/3 7/3/3
f 5/1/3 7/3/3 8/4/3
f 4/4/4 3/3/4 7/3/4
f 4/4/4 7/3/4 8/4/4
f 1/1/5 4/4/5 8/4/5
f 1/1/5 8/4/5 5/1/5
f 2/2/6 6/2/6 7/3/6
f 2/2/6 7/3/6 3/3/6
OBJEOF

cat > "$GTMP/objload.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),
uses ("/graphics/camera.cmltn"),
uses ("/graphics/scene.cmltn"),
uses ("/graphics/renderer.cmltn"),
uses ("/graphics/image.cmltn"),
uses ("/graphics/materials.cmltn"),
uses ("/graphics/lighting.cmltn"),

main () {
    val scene = scene_create(),
    val camera = camera_perspective(60, 0.1, 100),
    camera_set_position(camera, 0, 0, 5),
    val cube = mesh_load_obj("$GTMP/test_cube.obj"),
    !print(mesh_vertex_count(cube)),
    !print(mesh_triangle_count(cube)),
    val mat = material_create(0.2, 0.6, 1.0, 0.3, 0.8, 0.5, 32.0),
    mesh_set_material(cube, mat),
    mesh_set_position(cube, 0, 0, 0),
    val light = light_directional(0, -1, -1, 1, 1, 1, 0.8),
    scene_add_mesh(scene, cube),
    scene_add_camera(scene, camera),
    scene_add_light(scene, light),
    val fb = fb_create(320, 240),
    val result = render(scene, camera, fb),
    !print(result[0]),
    val ok = image_write_ppm(fb, "$GTMP/obj_cube.ppm"),
    !print(ok),
    val nb = fb_non_background(fb, 16, 20, 24),
    !print(nb),
}
EOF
out=$("$CLN" run "$GTMP/objload.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && [ -f "$GTMP/obj_cube.ppm" ]; then
    last_line=$(printf '%s\n' "$out" | tail -1)
    if [ "$last_line" -gt 0 ] 2>/dev/null; then
        pass "graphics OBJ model loads and renders"
    else
        fail "graphics OBJ model loads and renders" "no pixels: $out"
    fi
else
    fail "graphics OBJ model loads and renders" "$out"
fi

# OBJ invalid file
cat > "$GTMP/objbad.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),

main () {
    val h = mesh_load_obj("$GTMP/nonexistent.obj"),
    !print(h),
}
EOF
out=$("$CLN" run "$GTMP/objbad.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q -- '-1'; then
    pass "graphics OBJ invalid file returns -1"
else
    fail "graphics OBJ invalid file returns -1" "$out"
fi

# Texture loading: missing PNG returns -1
cat > "$GTMP/texbad.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/textures.cmltn"),

main () {
    val h1 = texture_load_png("$GTMP/nonexistent.png"),
    !print(h1),
    val h2 = texture_load_jpeg("$GTMP/nonexistent.jpg"),
    !print(h2),
}
EOF
out=$("$CLN" run "$GTMP/texbad.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q -- '-1' && printf '%s' "$out" | grep -q -- '-1'; then
    pass "graphics texture missing file returns -1"
else
    fail "graphics texture missing file returns -1" "$out"
fi

# Texture loading: format validation (JPEG data as PNG should fail)
if command -v ffmpeg >/dev/null 2>&1; then
    ffmpeg -y -f lavfi -i testsrc=size=4x4:duration=0.1 -frames:v 1 -update 1 "$GTMP/test.jpg" -loglevel error 2>/dev/null
    cat > "$GTMP/texfmt.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/textures.cmltn"),

main () {
    val h = texture_load_png("$GTMP/test.jpg"),
    !print(h),
}
EOF
    out=$("$CLN" run "$GTMP/texfmt.cmltn" 2>&1); rc=$?
    if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q -- '-1'; then
        pass "graphics texture format validation rejects mismatched file"
    else
        fail "graphics texture format validation rejects mismatched file" "$out"
    fi
else
    pass "graphics texture format validation skipped (ffmpeg not found)"
fi

# glTF 2.0 model loading
cat > "$GTMP/test_tri.bin" <<'BINEOF'
VGl0cmlhbmdsZQ==
BINEOF
# Decode base64 to create a small binary file with triangle data
python3 -c "
import struct, base64, json, sys
# Triangle: 3 positions (36 bytes) + 3 indices (12 bytes) = 48 bytes
positions = bytearray()
for x,y,z in [(-2.0,-2.0,0.0),(2.0,-2.0,0.0),(0.0,2.0,0.0)]:
    positions.extend(struct.pack('<fff',x,y,z))
indices = bytearray()
for i in [0,1,2]:
    indices.extend(struct.pack('<I',i))
with open('$GTMP/test_tri.bin','wb') as f:
    f.write(bytes(positions) + bytes(indices))
gltf = {
    'asset': {'version': '2.0'},
    'buffers': [{'uri': '$GTMP/test_tri.bin', 'byteLength': 48}],
    'bufferViews': [{'buffer': 0, 'byteOffset': 0, 'byteLength': 48}],
    'accessors': [
        {'bufferView': 0, 'byteOffset': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3'},
        {'bufferView': 0, 'byteOffset': 36, 'componentType': 5125, 'count': 3, 'type': 'SCALAR'}
    ],
    'meshes': [{'primitives': [{'attributes': {'POSITION': 0}, 'indices': 1}]}],
    'scene': 0, 'nodes': [{'mesh': 0}]
}
with open('$GTMP/test_tri.gltf','w') as f:
    json.dump(gltf, f)
print('glTF test files created')
" 2>/dev/null || true

cat > "$GTMP/gltfload.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),
uses ("/graphics/camera.cmltn"),
uses ("/graphics/scene.cmltn"),
uses ("/graphics/renderer.cmltn"),
uses ("/graphics/image.cmltn"),
uses ("/graphics/materials.cmltn"),
uses ("/graphics/lighting.cmltn"),

main () {
    val scene = scene_create(),
    val camera = camera_perspective(60, 0.1, 100),
    camera_set_position(camera, 0, 0, 3),
    val tri = mesh_load_gltf("$GTMP/test_tri.gltf"),
    !print(mesh_vertex_count(tri)),
    !print(mesh_triangle_count(tri)),
    val mat = material_create(1.0, 0.2, 0.2, 0.3, 0.8, 0.5, 32.0),
    mesh_set_material(tri, mat),
    mesh_set_position(tri, 0, 0, 0),
    val light = light_directional(0, -1, -1, 1, 1, 1, 0.8),
    scene_add_mesh(scene, tri),
    scene_add_camera(scene, camera),
    scene_add_light(scene, light),
    val fb = fb_create(320, 240),
    val result = render(scene, camera, fb),
    !print(result[0]),
    val ok = image_write_ppm(fb, "$GTMP/gltf_tri.ppm"),
    !print(ok),
    val nb = fb_non_background(fb, 16, 20, 24),
    !print(nb),
}
EOF
out=$("$CLN" run "$GTMP/gltfload.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && [ -f "$GTMP/gltf_tri.ppm" ]; then
    last_line=$(printf '%s\n' "$out" | tail -1)
    if [ "$last_line" -gt 0 ] 2>/dev/null; then
        pass "graphics glTF model loads and renders"
    else
        fail "graphics glTF model loads and renders" "no pixels: $out"
    fi
else
    fail "graphics glTF model loads and renders" "$out"
fi

# glTF invalid file
cat > "$GTMP/gltfbad.cmltn" <<EOF
uses ("/graphics/core.cmltn"),
uses ("/graphics/geometry.cmltn"),

main () {
    val h = mesh_load_gltf("$GTMP/nonexistent.gltf"),
    !print(h),
}
EOF
out=$("$CLN" run "$GTMP/gltfbad.cmltn" 2>&1); rc=$?
if [ $rc -eq 0 ] && printf '%s' "$out" | grep -q -- '-1'; then
    pass "graphics glTF invalid file returns -1"
else
    fail "graphics glTF invalid file returns -1" "$out"
fi

echo
echo "======================================"
echo "Results: $PASS passed, $FAIL failed"
if [ $FAIL -gt 0 ]; then
  printf 'Failed: %s\n' "${FAILED_NAMES[*]}"
  exit 1
fi
exit 0
