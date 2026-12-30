#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build/selfhost"
mkdir -p "$BUILD"
cd "$ROOT"

CC="${CC:-clang}"
CFLAGS=(-Wall -Wextra -std=gnu17 -O2)
RTFLAGS=(-Wall -Wextra -std=gnu17 -O2)

printf '[1/9] Building stage0 Syger interpreter...\n'
"$CC" "${CFLAGS[@]}" compiler/*.c -o "$BUILD/Syger-stage0" -lm

printf '[2/9] Running stage0 regression suite...\n'
"$BUILD/Syger-stage0" examples/hello.sg > "$BUILD/hello.stage0.out"
grep -q '=== ALL TESTS COMPLETE ===' "$BUILD/hello.stage0.out"
if "$BUILD/Syger-stage0" tests > /dev/null 2> "$BUILD/folder.err"; then
    echo "Syger accepted a folder as a program unexpectedly." >&2
    exit 1
fi
if ! grep -qF 'error[E0001]: Could not read file: tests' "$BUILD/folder.err"; then
    echo "Wrong error for a folder given as a program:" >&2
    cat "$BUILD/folder.err" >&2
    exit 1
fi

printf '[3/9] Testing self-hosting primitives...\n'
"$BUILD/Syger-stage0" tests/selfhost/primitives.sg "$BUILD/primitives.stage0.txt" > "$BUILD/primitives.stage0.out"
cmp tests/selfhost/primitives.expected.txt "$BUILD/primitives.stage0.out"
if "$BUILD/Syger-stage0" selfhost/compiler.sg tests/selfhost/invalid.sg "$BUILD/invalid.c" > /dev/null 2>&1; then
    echo "Self-hosted compiler accepted an invalid program unexpectedly." >&2
    exit 1
fi

printf '[4/9] Stage0 compiling the Syger-written compiler...\n'
"$BUILD/Syger-stage0" selfhost/compiler.sg "$ROOT/selfhost/compiler.sg" "$BUILD/SygerCompiler-stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/SygerCompiler-stage1.c" selfhost/native_runtime.c -o "$BUILD/SygerCompiler-stage1" -lm

printf '[5/9] Compiling and testing source programs with stage1...\n'
"$BUILD/SygerCompiler-stage1" examples/hello.sg "$BUILD/hello.stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/hello.stage1.c" selfhost/native_runtime.c -o "$BUILD/hello.stage1" -lm
"$BUILD/SygerCompiler-stage1" tests/selfhost/compiler_smoke.sg "$BUILD/smoke.stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/smoke.stage1.c" selfhost/native_runtime.c -o "$BUILD/smoke.stage1" -lm
"$BUILD/SygerCompiler-stage1" tests/selfhost/primitives.sg "$BUILD/primitives.stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/primitives.stage1.c" selfhost/native_runtime.c -o "$BUILD/primitives.stage1" -lm
"$BUILD/Syger-stage0" examples/hello.sg > "$BUILD/hello.interpreter.out"
"$BUILD/hello.stage1" > "$BUILD/hello.native.out"
cmp "$BUILD/hello.interpreter.out" "$BUILD/hello.native.out"
"$BUILD/Syger-stage0" tests/selfhost/compiler_smoke.sg > "$BUILD/smoke.interpreter.out"
"$BUILD/smoke.stage1" > "$BUILD/smoke.native.out"
cmp "$BUILD/smoke.interpreter.out" "$BUILD/smoke.native.out"
"$BUILD/primitives.stage1" "$BUILD/primitives.stage1.txt" > "$BUILD/primitives.native.out"
cmp tests/selfhost/primitives.expected.txt "$BUILD/primitives.native.out"
SYGER_BOOTSTRAP="$BUILD/Syger-stage0" "$ROOT/scripts/sygerc" tests/selfhost/compiler_smoke.sg -o "$BUILD/smoke.wrapper"
"$BUILD/smoke.wrapper" > "$BUILD/smoke.wrapper.out"
cmp "$BUILD/smoke.interpreter.out" "$BUILD/smoke.wrapper.out"

"$BUILD/SygerCompiler-stage1" tests/selfhost/semantics.sg "$BUILD/semantics.stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/semantics.stage1.c" selfhost/native_runtime.c -o "$BUILD/semantics.stage1" -lm
"$BUILD/Syger-stage0" tests/selfhost/semantics.sg | cmp tests/selfhost/semantics.expected.txt -
"$BUILD/semantics.stage1" | cmp tests/selfhost/semantics.expected.txt -
"$BUILD/SygerCompiler-stage1" tests/selfhost/features.sg "$BUILD/features.stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/features.stage1.c" selfhost/native_runtime.c -o "$BUILD/features.stage1" -lm
"$BUILD/Syger-stage0" tests/selfhost/features.sg | cmp tests/selfhost/features.expected.txt -
"$BUILD/features.stage1" | cmp tests/selfhost/features.expected.txt -
"$BUILD/SygerCompiler-stage1" tests/selfhost/modules.sg "$BUILD/modules.stage1.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/modules.stage1.c" selfhost/native_runtime.c -o "$BUILD/modules.stage1" -lm
"$BUILD/Syger-stage0" tests/selfhost/modules.sg | cmp tests/selfhost/modules.expected.txt -
"$BUILD/modules.stage1" | cmp tests/selfhost/modules.expected.txt -

CC="$CC" tests/run-error-tests.sh "$BUILD/Syger-stage0" "$BUILD/SygerCompiler-stage1"

printf '[6/9] Stage1 compiling itself to stage2...\n'
"$BUILD/SygerCompiler-stage1" selfhost/compiler.sg "$BUILD/SygerCompiler-stage2.c" > /dev/null
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/SygerCompiler-stage2.c" selfhost/native_runtime.c -o "$BUILD/SygerCompiler-stage2" -lm

printf '[7/9] Stage2 compiling itself to stage3...\n'
"$BUILD/SygerCompiler-stage2" selfhost/compiler.sg "$BUILD/SygerCompiler-stage3.c" > /dev/null
cmp "$BUILD/SygerCompiler-stage2.c" "$BUILD/SygerCompiler-stage3.c"
"$CC" "${RTFLAGS[@]}" -I selfhost "$BUILD/SygerCompiler-stage3.c" selfhost/native_runtime.c -o "$BUILD/SygerCompiler-stage3" -lm

printf '[8/9] Checking stage1/stage2 output stability...\n'
"$BUILD/SygerCompiler-stage2" examples/hello.sg "$BUILD/hello.stage2.c" > /dev/null
cmp "$BUILD/hello.stage1.c" "$BUILD/hello.stage2.c"
"$BUILD/SygerCompiler-stage2" examples/hello.sg "$BUILD/hello.stage3.c" > /dev/null
cmp "$BUILD/hello.stage2.c" "$BUILD/hello.stage3.c"

scripts/syger tests/selfhost/features.sg | cmp tests/selfhost/features.expected.txt -
scripts/syger build tests/selfhost/features.sg -o "$BUILD/features.command" > /dev/null
"$BUILD/features.command" | cmp tests/selfhost/features.expected.txt -

printf '[9/9] Wrapper and native-output verification passed.\n'
printf '\nSelf-host bootstrap passed. Stage2 and stage3 compiler C output is identical.\n'
printf 'Build artifacts: %s\n' "$BUILD"
