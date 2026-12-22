# EDN.C

A fast, zero-copy EDN (Extensible Data Notation) reader and writer written in C11 with SIMD acceleration. Ships with a value-tree writer (compact + pretty-print) and a YAJL-style streaming emitter.

[![CI](https://github.com/DotFox/edn.c/workflows/CI/badge.svg)](https://github.com/DotFox/edn.c/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](https://opensource.org/licenses/MIT)

## Quick Start

[Build the library](#installation), then save this as `hello.c` in the repository root.

```c
#include <edn.h>
#include <stdio.h>

int main(void) {
    const char *input = "{:name \"Alice\" :age 30}";
    edn_result_t result = edn_read_document(input, 0);
    if (result.error != EDN_OK) {
        fprintf(stderr, "Line %zu, column %zu: %s\n",
                result.error_start.line, result.error_start.column, result.error_message);
        return 1;
    }

    edn_value_t *name = edn_map_get_keyword(result.value, "name");
    size_t len;
    const char *text = edn_string_get(name, &len);
    if (text) {
        printf("Hello, %.*s!\n", (int)len, text);
    }

    edn_free(result.value);
    return 0;
}
```

On Linux or macOS, run these commands to print `Hello, Alice!`.

```sh
make
cc -std=c11 -Iinclude hello.c libedn.a -lm -pthread -o hello
./hello
```

Use `edn_read_document()` for a single document. It allows trailing whitespace,
comments and complete `#_` discards. Use `edn_read()` to read the first value
and leave subsequent input unchecked. Pass the buffer length in bytes, or
pass zero for a NUL-terminated string.

### Ownership and lifetimes

- Keep the input buffer alive and unchanged until you free the parsed tree.
- Call `edn_free(result.value)` once on the root. Child values such as `name`
  belong to the tree. Freeing a child can invalidate the entire tree.
- String and identifier accessors return borrowed data. Use the returned
  lengths because views into the input can lack a NUL terminator and decoded
  strings can contain embedded NUL bytes. Copy any data you need after cleanup.

## What is EDN?

**[EDN (Extensible Data Notation)](https://github.com/edn-format/edn)** is a data format similar to JSON, but richer and more extensible. Think of it as "JSON with superpowers":

- **JSON-like foundation**: Maps `{:key value}`, vectors `[1 2 3]`, strings, numbers, booleans, null (`nil`)
- **Additional built-in types**: Sets `#{:a :b}`, keywords `:keyword`, symbols `my-symbol`, characters `\newline`, lists `(1 2 3)`
- **Extensible via tagged literals**: `#inst "2024-01-01"`, `#uuid "..."`—transform data at parse time with custom readers
- **Human-friendly**: Comments, flexible whitespace, designed to be readable and writable by both humans and programs
- **Language-agnostic**: Originally from Clojure, but useful anywhere you need rich, extensible data interchange

**Why EDN over JSON?** More expressive types (keywords, symbols, sets), native extensibility through tags (no more `{"__type": "Date", "value": "..."}` hacks), and better support for configuration files and data interchange in functional programming environments.

**Learn more:** [Official EDN specification](https://github.com/edn-format/edn)

## Features

- **🚀 Fast**: SIMD-accelerated parsing with NEON (ARM64), SSE2 (x86_64) and SIMD128 (WebAssembly) support
- **🌐 WebAssembly**: Full WASM SIMD128 support for high-performance parsing in browsers and Node.js
- **💾 Zero-copy**: Minimal allocations, references input data where possible
- **🎯 Simple API**: Easy-to-use interface with comprehensive type support
- **🧹 Memory-safe**: Arena allocator for efficient cleanup - single `edn_free()` call
- **🔧 Zero Dependencies**: Pure C11 with standard library only
- **✅ Fully Tested**: 2000+ tests across 40+ test suites
- **📖 UTF-8 Native**: All string inputs and outputs are UTF-8 encoded
- **🏷️ Tagged Literals**: Extensible data types with custom reader support
- **✍️ Writer**: Serialize `edn_value_t` to string, buffer, FILE, or callback with Ryū-accurate doubles, sortable map/set output, and round-trip fidelity
- **🎨 Pretty-print**: Clojure pprint-style indentation (default-dispatch shape, always-break)
- **📡 Streaming emitter**: YAJL-style push API (`edn_emitter_*` / `edn_emit_*`) that produces EDN incrementally without building a value tree
- **🗺️ Map Namespace Syntax**: Clojure-compatible `#:ns{...}` syntax (optional, disabled by default)
- **🔤 Extended Characters**: `\formfeed`, `\backspace`, and octal `\oNNN` literals (optional, disabled by default)
- **📝 Metadata**: Clojure-style metadata `^{...}` syntax (optional, disabled by default)
- **📄 Text Blocks**: Java-style multi-line text blocks `"""\n...\n"""` (experimental, disabled by default)
- **🔢 Ratio Numbers**: Clojure-compatible ratio literals `22/7` (optional, disabled by default)
- **🔣 Extended Integers**: Hex (`0xFF`), octal (`0777`), binary (`2r1010`), and arbitrary radix (`36rZZ`) formats (optional, disabled by default)
- **🔢 Underscore in Numeric Literals**: Visual grouping with underscores `1_000_000`, `3.14_15_92`, `0xDE_AD_BE_EF` (optional, disabled by default)

## Table of Contents

- [Installation](#installation)
- [Quick Start](#quick-start)
- [Whitespace and Control Characters](#whitespace-and-control-characters)
- [API Reference](#api-reference)
- [Examples](#examples)
- [Building](#building)
- [Performance](#performance)
- [Contributing](#contributing)
- [License](#license)

## Installation

### Requirements

- C11 compatible compiler (GCC 4.9+, Clang 3.1+, MSVC 2015+)
- Make (Unix/macOS) or CMake (Windows/cross-platform)
- Supported platforms:
  - **macOS** (Apple Silicon M1/M2/M3, Intel) - NEON/SSE2 SIMD
  - **Linux** (ARM64, x86_64) - NEON/SSE2 SIMD
  - **Windows** (x86_64, ARM64) - NEON/SSE2 SIMD via MSVC/MinGW/Clang
  - **FreeBSD/OpenBSD** (amd64, arm64) - NEON/SSE2 SIMD; build with GNU make (`gmake`); not covered by CI
  - **WebAssembly** - SIMD128 support for browsers and Node.js

### Build Library

**Unix/macOS/Linux:**
```bash
# Clone the repository
git clone https://github.com/DotFox/edn.c.git
cd edn.c

# Build static library (libedn.a)
make

# Run tests to verify build
make test
```

**Windows:**
```powershell
# Clone the repository
git clone https://github.com/DotFox/edn.c.git
cd edn.c

# Build with CMake (works with MSVC, MinGW, Clang)
.\build.bat

# Or use PowerShell script
.\build.ps1 -Test
```

See **[docs/WINDOWS.md](docs/WINDOWS.md)** for detailed Windows build instructions.

### Install System-Wide

**Unix/macOS/Linux:**
```bash
# Install libedn.a, the shared library, edn.h, edn.pc and man pages under /usr/local
sudo make install

# Custom prefix (no sudo needed)
make PREFIX=$HOME/.local install

# Install with optional features enabled
make ALL=1 install

# Staged install for packagers
make PREFIX=/usr DESTDIR=/tmp/stage install

# Remove installed files (use the same PREFIX/DESTDIR as for install)
sudo make uninstall
```

This installs:
- `$(PREFIX)/lib/libedn.a` and `libedn.so` / `libedn.dylib`
- `$(PREFIX)/include/edn.h`
- `$(PREFIX)/lib/pkgconfig/edn.pc`
- man pages under `$(PREFIX)/share/man` (start with `man edn`)

The installed `edn.h` records the feature flags the library was built with (`CLOJURE_EXTENSION`,
`EXPERIMENTAL_EXTENSION`, `ALL`). Programs compiled against it get the matching declarations
without passing any `-DEDN_ENABLE_*` flags themselves. On macOS the installed `libedn.dylib`
records its absolute install path, so linked programs find it without extra `rpath` setup.

**Windows:** use CMake's install step (`cmake --install build --prefix <dir>`).

### Integrate Into Your Project

### CMake

To install just the library and its CMake package, run

```sh
cmake -S . -B build -DEDN_BUILD_TESTS=OFF -DEDN_BUILD_BENCHMARKS=OFF -DEDN_BUILD_EXAMPLES=OFF
cmake --build build --config Release
cmake --install build --config Release --prefix "$HOME/.local"
```

In your application's CMakeLists.txt, use the installed package.
Set `CMAKE_PREFIX_PATH` to the install prefix if CMake cannot locate it.

```cmake
find_package(edn CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE edn::edn)
```

To build from a checkout inside your application, use

```cmake
add_subdirectory(external/edn.c)
target_link_libraries(myapp PRIVATE edn::edn)
```

Both forms propagate the include path and enabled extension flags.
Standalone static builds include tests, benchmarks and examples by default.
Embedded and shared builds default to the library alone. Some developer
targets use private symbols and require a static build.

### pkg-config

```bash
gcc -o myapp myapp.c $(pkg-config --cflags --libs edn)
```

If you installed to a custom prefix, point `pkg-config` at it:
`export PKG_CONFIG_PATH=$HOME/.local/lib/pkgconfig`.

### Static library from the build tree

```bash
# Compile your code
cc -o myapp myapp.c -I/path/to/edn.c/include /path/to/edn.c/libedn.a -lm -pthread

# Or add to your Makefile
CFLAGS += -I/path/to/edn.c/include
LDLIBS += /path/to/edn.c/libedn.a -lm -pthread
```

### Include source directly

Copy `include/edn.h` and all files from `src/` into your project and compile them together.

## Whitespace and Control Characters

EDN.C follows Clojure's exact behavior for whitespace and control character handling:

### Whitespace Characters

The following characters act as **whitespace delimiters** (separate tokens):

| Character | Hex  | Name                 | Common Use          |
|-----------|------|----------------------|---------------------|
| ` `       | 0x20 | Space                | Standard spacing    |
| `\t`      | 0x09 | Tab                  | Indentation         |
| `\n`      | 0x0A | Line Feed (LF)       | Unix line ending    |
| `\r`      | 0x0D | Carriage Return (CR) | Windows line ending |
| `\f`      | 0x0C | Form Feed            | Page break          |
| `\v`      | 0x0B | Vertical Tab         | Vertical spacing    |
| `,`       | 0x2C | Comma                | Optional separator  |
| FS        | 0x1C | File Separator       | Data separation     |
| GS        | 0x1D | Group Separator      | Data separation     |
| RS        | 0x1E | Record Separator     | Data separation     |
| US        | 0x1F | Unit Separator       | Data separation     |

**Examples:**
```c
// All of these parse as vectors with 3 elements:
edn_read("[1 2 3]", 0);          // spaces
edn_read("[1,2,3]", 0);          // commas
edn_read("[1\t2\n3]", 0);        // tabs and newlines
edn_read("[1\f2\x1C3]", 0);      // formfeed and file separator
```

### Control Characters in Identifiers

Control characters `0x00-0x1F` (except whitespace delimiters) and `0x7F` are **valid in identifiers** (symbols and keywords):

**Valid identifier characters:**
- `0x00` - `0x08`: NUL, SOH, STX, ETX, EOT, ENQ, ACK, BEL, Backspace
- `0x0E` - `0x1B`: Shift Out through Escape
- `0x7F`: Delete

**Examples:**
```c
// Backspace in symbol - valid!
edn_result_t r = edn_read("[\bfoo]", 0);  // 1-element vector
edn_vector_count(r.value);  // Returns 1
edn_free(r.value);

// Control characters in middle of identifier
const char input[] = {'[', 'f', 'o', 'o', 0x08, 'b', 'a', 'r', ']', 0};
r = edn_read(input, sizeof(input) - 1);
edn_vector_count(r.value);  // Returns 1 (symbol: "foo\bbar")
edn_free(r.value);

// Versus whitespace - separates into 2 elements
edn_result_t r2 = edn_read("[foo\tbar]", 0);  // Tab is whitespace
edn_vector_count(r2.value);  // Returns 2 (symbols: "foo" and "bar")
edn_free(r2.value);
```

**Note on null bytes (`0x00`):** When using string literals with `strlen()`, null bytes will truncate the string. Always pass explicit length for data containing null bytes:

```c
const char data[] = {'[', 'a', 0x00, 'b', ']', 0};
edn_result_t r = edn_read(data, 5);  // Pass exact length: 5 bytes (excluding terminator)
```

### Other Characters in Identifiers

- `#` is valid inside a symbol or keyword, but not as its first character: `a#` and `:kw#kw` are single tokens. A leading `#` starts a dispatch form (`#{`, `#_`, `##Inf`, `#tag`).
- `@`, `` ` `` and `~` are not valid in symbols and keywords: `a~b` and `@sym` are errors.
- A token is never cut short at an invalid character: `1#foo`, `\a#` and `##NaN123` are errors, not a value followed by leftover input.

## API Reference

The API is documented in man pages. After `make install`, start with `man edn`; from a checkout, use `man ./man/edn.3`. The sources in [`man/`](man/) can also be read on GitHub:

| Page | Contents |
|------|----------|
| [edn(3)](man/edn.3.rst) | Overview: memory rules, optional features, error codes, thread safety |
| [edn_read(3)](man/edn_read.3.rst) | Reading a value, error positions, parse options, `edn_free()` |
| [edn_type(3)](man/edn_type.3.rst) | Value types and type predicates |
| [edn_int64_get(3)](man/edn_int64_get.3.rst) | Integers, floats, big numbers, ratios |
| [edn_string_get(3)](man/edn_string_get.3.rst) | Strings, characters, symbols, keywords |
| [edn_vector_get(3)](man/edn_vector_get.3.rst) | Lists, vectors, sets, maps, lookup and equality |
| [edn_reader_register(3)](man/edn_reader_register.3.rst) | Tagged literals and custom readers |
| [edn_external_create(3)](man/edn_external_create.3.rst) | External values created by custom readers |
| [edn_value_meta(3)](man/edn_value_meta.3.rst) | Metadata |
| [edn_write(3)](man/edn_write.3.rst) | Writer |
| [edn_emitter_create(3)](man/edn_emitter_create.3.rst) | Streaming emitter |
| [edn(5)](man/edn.5.rst) | Syntax accepted by the reader, including the optional extensions |

## Examples

### Interactive TUI Viewer

EDN.C includes an interactive terminal viewer for exploring EDN data:

```bash
# Build the TUI
make tui

# Explore data interactively
./examples/edn_tui data.edn

# Use arrow keys to navigate, Enter/Space to expand/collapse, q to quit
```

### CLI Tool

EDN.C includes a command-line tool for parsing and pretty-printing EDN files:

```bash
# Build the CLI
make cli

# Parse and pretty-print a file
./examples/edn_cli data.edn

# Or from stdin
echo '{:name "Alice" :age 30}' | ./examples/edn_cli
```

### Complete Working Example

```c
#include "edn.h"
#include <stdio.h>
#include <string.h>

void print_value(edn_value_t *val, int indent) {
    for (int i = 0; i < indent; i++) printf("  ");
    
    switch (edn_type(val)) {
        case EDN_TYPE_NIL:
            printf("nil\n");
            break;
        case EDN_TYPE_BOOL:
            // Note: Use internal API or add edn_bool_get() to public API
            printf("bool\n");
            break;
        case EDN_TYPE_INT: {
            int64_t num;
            edn_int64_get(val, &num);
            printf("%lld\n", (long long)num);
            break;
        }
        case EDN_TYPE_FLOAT: {
            double num;
            edn_double_get(val, &num);
            printf("%g\n", num);
            break;
        }
        case EDN_TYPE_STRING: {
            size_t len;
            const char *str = edn_string_get(val, &len);
            printf("\"%.*s\"\n", (int)len, str);
            break;
        }
        case EDN_TYPE_KEYWORD: {
            const char *name;
            size_t len;
            edn_keyword_get(val, NULL, NULL, &name, &len);
            printf(":%.*s\n", (int)len, name);
            break;
        }
        case EDN_TYPE_VECTOR: {
            printf("[\n");
            size_t count = edn_vector_count(val);
            for (size_t i = 0; i < count; i++) {
                print_value(edn_vector_get(val, i), indent + 1);
            }
            for (int i = 0; i < indent; i++) printf("  ");
            printf("]\n");
            break;
        }
        case EDN_TYPE_MAP: {
            printf("{\n");
            size_t count = edn_map_count(val);
            for (size_t i = 0; i < count; i++) {
                print_value(edn_map_get_key(val, i), indent + 1);
                print_value(edn_map_get_value(val, i), indent + 1);
            }
            for (int i = 0; i < indent; i++) printf("  ");
            printf("}\n");
            break;
        }
        default:
            printf("<other type>\n");
    }
}

int main(void) {
    const char *edn = 
        "{:users [{:name \"Alice\" :age 30}\n"
        "         {:name \"Bob\" :age 25}]\n"
        " :status :active}";
    
    edn_result_t result = edn_read(edn, 0);
    
    if (result.error != EDN_OK) {
        fprintf(stderr, "Error at %zu:%zu - %s\n",
                result.error_start.line, result.error_start.column, result.error_message);
        return 1;
    }
    
    printf("Parsed EDN structure:\n");
    print_value(result.value, 0);
    
    edn_free(result.value);
    return 0;
}
```

More examples available in the `examples/` directory.

## Building

### Standard Build (Unix/macOS/Linux)

```bash
# Build library (libedn.a)
make

# Build and run all tests
make check

# Build and run single test
make test/test_numbers
./test/test_numbers

# Build with debug symbols and sanitizers (ASAN/UBSAN)
make DEBUG=1

# Run benchmarks
make bench          # Quick benchmark
make bench-all      # All benchmarks

# Install / uninstall (PREFIX=/usr/local by default, see Install System-Wide)
make install
make uninstall

# Verify install end to end (staged install, pkg-config consumer, uninstall)
sh test/install_check.sh            # or: sh test/install_check.sh ALL=1

# Clean build artifacts
make clean

# Show build configuration
make info
```

### WebAssembly Build

EDN.C builds to a WebAssembly module via Emscripten, with SIMD128 enabled, embind bindings, and a JS bridge for custom tagged-literal readers (in `bindings/wasm/wasm_edn.c`).

**Prerequisites:**
- [Emscripten](https://emscripten.org/) (`emcc` on PATH)
- Node.js 16.4+ for running the output (older versions need `--experimental-wasm-simd`)

**Build:**
```bash
# Builds edn.wasm + edn.js
make wasm

# Run the WASM example
node examples/wasm_example.js

# Build and run WASM benchmarks
make bench-wasm

# Inspect WASM build config
make info-wasm
```

The output (`edn.wasm`, `edn.js`) can be loaded directly from a browser or Node.js; `examples/wasm_example.js` shows the basic load + parse path.

### Windows Build

EDN.C fully supports Windows with MSVC, MinGW, and Clang. Choose your preferred method:

**Quick Start (CMake - Recommended):**
```powershell
# Using the provided build script
.\build.bat

# Or with PowerShell
.\build.ps1 -Test
```

**Manual CMake Build:**
```powershell
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . --config Release
ctest -C Release
```

**Visual Studio:**
- Open `CMakeLists.txt` in Visual Studio 2019+
- Build → Build All (Ctrl+Shift+B)

For detailed Windows build instructions, see **[docs/WINDOWS.md](docs/WINDOWS.md)**.

### Build Options

**Standard options:**
- `DEBUG=1` - Enable debug symbols, ASAN, and UBSAN
- `SANITIZE=1` - Enable sanitizers without full debug build
- `OPTIMIZE=0` - Disable optimizations
- `VERBOSE=1` - Show full compiler commands

**Optional EDN features (disabled by default):**
- `CLOJURE_EXTENSION=1` - Enable Clojure extensions (ratio, extended integers, metadata, map namespace syntax, extended characters, `\uXXXX`/`\f`/`\b`/octal string escapes)
- `EXPERIMENTAL_EXTENSION=1` - Enable experimental features (text blocks, underscores in numeric literals)
- `ALL=1` - Enable all optional features

**Example:**
```bash
# Build with all Clojure extensions
make CLOJURE_EXTENSION=1
```

**Install options** (for `make install` / `make uninstall`):
- `PREFIX` - Installation prefix (default `/usr/local`)
- `DESTDIR` - Staging directory prepended to all install paths (default empty)
- `LIBDIR`, `INCLUDEDIR`, `PKGCONFIGDIR`, `MANDIR` - Override individual directories
  (default `$(PREFIX)/lib`, `$(PREFIX)/include`, `$(LIBDIR)/pkgconfig`, `$(PREFIX)/share/man`)
- `VERSION` - Version written to `edn.pc`

### Code Formatting

```bash
# Auto-format all C files (run before committing!)
make format

# Check if formatting is needed without modifying
make format-check
```

### Man Pages

Man pages are written in reStructuredText (`man/*.rst`). The roff pages generated from them are
committed next to the sources, so building and installing never needs the generator.

```bash
# Regenerate all pages after editing a source (requires rst2man from Docutils)
make man

# Preview a page without installing it
man ./man/edn_read.3
```

Commit the source and the generated page together. CI regenerates the pages and fails if they
differ from the committed ones.

### LSP Support

```bash
# Generate compile_commands.json for LSP (requires bear or compiledb)
make compile-commands
```

## Performance

EDN.C is designed for high performance with several optimizations:

- **SIMD acceleration**: Vectorized whitespace scanning, comment skipping, and identifier parsing
- **Zero-copy strings**: String values without escapes point directly into input buffer
- **Lazy decoding**: Escape sequences are validated at read time but decoded only when accessed via `edn_string_get()`
- **Arena allocation**: The reader allocates values in blocks and stores each collection with its final pointer arrays in one arena allocation
- **Efficient collections**: Maps and sets with more than 16 entries reuse the hash index built during duplicate detection for lookups and equality, preserving iteration order. Small collections, collections with external keys or elements (including nested ones), and allocation failures use linear scans. The decoded-string convenience lookup `edn_map_get_string_key()` also uses a linear scan.

**Typical performance on Apple M1** (from microbenchmarks):
- Whitespace skipping: 1-5 ns per operation
- Number parsing: 10-30 ns per number
- String parsing: 15-50 ns per string
- Identifier parsing: 10-25 ns per symbol/keyword

### Benchmarks

Run `make bench-baseline` from the repository root to measure all four workloads
in sequence. For comparisons, use the same machine, compiler and feature flags.
The individual targets are

| Command | Measurement |
|---|---|
| `make bench-memory` | Heap requests and arena usage per document, including maps before and after the first lookup |
| `make bench-lookup` | Nanoseconds per `edn_map_get_keyword()` call for 4, 16, 17, 256 and 4096 entries |
| `make bench-writer` | Time and GiB/s of serialized output for compact, pretty and sorted EDN |
| `make bench` | Parse time and input throughput with and without `edn_free()` |

**Memory.** A separate build counts successful `malloc`, `calloc` and `realloc`
calls made by the library. Requested bytes include each new allocation size
in full. `Req/B` divides that total by input bytes. Peak is the maximum sum of
live requests. Retained is the sum just before `edn_free()`. Arena used includes
alignment padding and any extra pages used to build collections. The first
256 temporary pointers live on the parser's stack. These figures exclude
stack space, the input buffer, allocator overhead and OS memory use.
The benchmark fails if any tracked bytes remain after cleanup.

**Lookup.** The first lookup uses a freshly parsed map for every call.
Index construction during parsing is excluded. Warm runs reuse one map for repeated last-key hits,
a deterministic mix of hits or missing keys. Timing excludes parsing, key
generation, result checks and cleanup. Each timed batch contains 16 first
lookups or 256 warm lookups.

**Writer.** Each case reuses a parsed tree. Buffer runs reuse a preallocated
destination. The compact string run includes allocation and `free()`.
The benchmark compares the two outputs before timing. Throughput uses the
output length in bytes, excluding the NUL terminator.

With CMake, enable `EDN_BUILD_BENCHMARKS` and run `bench_memory`,
`bench_lookup`, `bench_writer` or `bench_integration` from the repository root
so the programs can find `bench/data/`.

## Project Status

**Versioning**: `<Clojure major>.<Clojure minor>.<edn.c release>`. The first two numbers name the
Clojure release whose reader syntax the library follows (in full with `CLOJURE_EXTENSION=1`); the
third counts edn.c releases for that Clojure release. The version is defined once, by the
`EDN_VERSION_*` macros in `include/edn.h`; the build files, `edn.pc` and the man pages take it
from there. The C API is meant to stay compatible across releases.

✅ **Complete features:**
- Full EDN specification support (reader + writer)
- All scalar types (nil, bool, int, bigint, float, character, string, symbol, keyword)
- All collection types (lists, vectors, maps, sets)
- Tagged literals with custom reader support
- Discard forms `#_`
- Comments (`;` line comments)
- Duplicate detection for maps/sets
- Deep structural equality, comparison, and hashing
- SIMD optimization for ARM64 (NEON) and x86_64 (SSE2, the x86-64 baseline: no special CPU flags required)
- Cross-platform support (Unix, macOS, Linux, Windows)
- Writer: value-tree serializer to string/buffer/FILE/callback with Ryū doubles, sortable map/set output, and round-trip fidelity
- Pretty-print: Clojure pprint-style default-dispatch indentation
- Streaming emitter: YAJL-style push API (`edn_emitter_*` / `edn_emit_*`) with state-machine validation and embed-value escape hatch
- Optional Clojure extensions (disabled by default):
  - Map namespace syntax `#:ns{...}`
  - Extended character literals (`\formfeed`, `\backspace`, `\oNNN`)
  - Metadata `^{...}` syntax
  - BigInt / BigRatio / BigDecimal read and write

✅ **Testing:**
- 2000+ tests across 40+ test suites
- Memory safety verified with ASAN/UBSAN
- Edge case coverage (empty collections, deeply nested structures, Unicode, abort-cleanup paths, round-trip corpus, etc.)

📋 **Roadmap:**
- Performance profiling and further optimization
- Extended documentation and tutorials
- Streaming/incremental reader (push-style parser to complement the streaming emitter)
- Additional SIMD Platform Support:
  - 32-bit x86 (i386/i686) `__i386__, _M_IX86. mostly the same as x86-64`
  - 32-bit ARM (ARMv7) `__arm__, _M_ARM. mostly the same as ARM64 NEON`
  - RISC-V Vector Extension (RVV) `__riscv, __riscv_vector. uses <riscv_vector.h>`
- Extra features:
  - float trailing dot ("1." => 1.0, "1.M" => 1.0M)
  - octal escape ("\"\\176\"" => "~")

## Notes

### Thread safety

- `edn_value_t` trees, `edn_emitter_t` instances, and `edn_reader_registry_t` instances are **not** thread-safe. Use one per thread, or guard with external synchronization.
- The process-global external-type registry (`edn_external_register_type` / `edn_external_unregister_type`) serializes its internal mutations, but callers must still order registration relative to any concurrent parsing — a reader cannot see a type registered mid-parse.
- Direct type, count, and positional accessors can be shared across threads while the tree remains alive and unchanged. String decoding, associative lookups, equality, and hashing can populate internal caches; synchronize these operations when sharing a tree.

### Symbol visibility (`EDN_API`)

Public functions are decorated with `EDN_API`. By default it expands to a plain declaration suitable for static-library builds. For shared-library builds, define one of these at compile time:

- `-DEDN_BUILDING_SHARED` when compiling the library itself (emits the exported attribute on Unix-likes and `__declspec(dllexport)` on Windows).
- `-DEDN_USING_SHARED` when compiling a consumer that links against a Windows DLL (emits `__declspec(dllimport)`).

On Unix-likes the import side is a no-op, so consumers don't need to define anything.

## Contributing

Contributions are welcome! Please:

1. Run `make format` before committing (auto-formats with clang-format)
2. Ensure all tests pass with `make check`
3. Add tests for new features
4. Follow the existing code style (K&R, 4 spaces, C11, see `.clang-format`)
5. Run `make man` after editing `man/*.rst` and commit the regenerated pages

## Documentation

- [man/](man/) - API reference as man pages, start with [edn(3)](man/edn.3.rst); the accepted syntax is in [edn(5)](man/edn.5.rst)
- [docs/DESIGN.md](docs/DESIGN.md) - Architecture and design philosophy
- [docs/READER_DESIGN.md](docs/READER_DESIGN.md) - Custom reader implementation

## License

MIT License

Copyright (c) 2025 [Kirill Chernyshov]

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Acknowledgments

- EDN specification: https://github.com/edn-format/edn
- Inspired by Clojure's EDN implementation
- Benchmark files from [fast-edn](https://github.com/tonsky/fast-edn)
- SWAR (SIMD Within A Register) digit parsing technique from [simdjson](https://github.com/simdjson/simdjson)
- Fast double parsing using Clinger's algorithm (William D. Clinger, 1990) - "How to Read Floating Point Numbers Accurately"
- SIMD optimization patterns from high-performance JSON parsers (simdjson, yyjson)

---

**Questions or issues?** Please open an issue on GitHub or consult the documentation in the `docs/` directory.
