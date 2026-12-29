# Syger self-hosting compiler

Syger now has a first self-hosted compiler pipeline. `selfhost/compiler.sg` is
written in Syger. It tokenizes and parses a `.sg` program and emits C that
implements the program directly using `selfhost/native_runtime.c`.

`compiler.sg` is a short driver. The compiler itself is split into files in
`selfhost/compiler/`, each importing only files listed above it:

| File | What it does |
| --- | --- |
| `strings.sg` | character checks, quoting, name suggestions |
| `files.sg` | loaded source files, import paths, compile errors |
| `builtins.sg` | table of built-in functions |
| `naming.sg` | private prefixes for names in imported files |
| `lexer.sg` | text to tokens |
| `parser.sg` | tokens to a syntax tree, loading imports |
| `scopes.sg` | functions, globals and local variables |
| `expressions.sg` | C code for expressions |
| `statements.sg` | C code for statements |
| `program.sg` | C code for functions and the whole program |

The existing C executable remains the **stage0 bootstrap interpreter**. It is
needed to execute the Syger-written compiler for the first time. The resulting
native compiler is stage1; it compiles `selfhost/compiler.sg` again to produce
stage2. Stage2 compiles the same compiler source to stage3, and the generated
stage2 and stage3 C files must be byte-for-byte identical.

This is a C-backend compiler: generated programs are compiled by Clang and link
the Syger native runtime. The compiler frontend and code generator are Syger
source; the runtime remains C. More advanced source-mapped diagnostics and
additional backends are separate future work.

## Build and bootstrap test

From the Syger repository root, run:

```bash
./scripts/bootstrap-selfhost.sh
```

The script builds stage0, compiles the Syger-written compiler into stage1,
then performs stage1 → stage2 → stage3 bootstrap verification. It also compiles
`examples/hello.sg` and a compiler smoke test to native executables and compares
their output against the stage0 interpreter, tests the host primitives, checks
that invalid syntax is rejected, and tests the `sygerc` wrapper.

## Manual commands

Build the bootstrap interpreter:

```bash
clang -Wall -Wextra -std=gnu17 compiler/*.c -o Syger -lm
```

Run the complete language regression suite:

```bash
./Syger examples/hello.sg
```

Compile a Syger file into a native executable:

```bash
./scripts/sygerc examples/hello.sg -o build/hello
```

Run it:

```bash
./build/hello
```

To inspect the generated C as well, set `SYGER_KEEP_C=1` when invoking
`scripts/sygerc`; it prints the temporary directory containing `program.c`.

The CLI accepts arguments after the `.sg` script path; `args()` returns those
arguments. The compiler is an ordinary Syger program, so it can only use what
the stage0 interpreter supports: `for` loops, arrays, and builtins such as
`read_file`, `write_file`, `char_at`, `substring`, `replace`, `starts_with`,
`load_error`, `eprint` and `exit`. Any feature added to the language has to
work in the interpreter before the compiler can use it.

`import` is compiled by reading and checking the data file at compile time
and embedding its text in the generated C; the program parses it with the same
parsers as the interpreter (`compiler/data.c`, included by the runtime).

Importing a `.sg` file compiles it into the same C file. While parsing, the
compiler and the interpreter both give every name in an imported file a private
prefix (`2:area`, shown as `area` in errors), so files can't clash and the rest
of the compiler treats the program as one. The imported file's top-level code is
placed where it is first imported.
