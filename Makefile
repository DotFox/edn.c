# EDN.C Makefile
# Supports x86_64 (SSE2) and ARM64 (NEON) SIMD
# WebAssembly support via Emscripten

# Native build tools
CC ?= gcc
AR ?= ar

# WebAssembly build tools (Emscripten)
EMCC ?= emcc
EMAR ?= emar

# Library version: <Clojure major>.<Clojure minor>.<edn.c release>, read from the
# EDN_VERSION_* macros in include/edn.h, which are the single source for it.
ifndef VERSION
    edn_version_part = $(shell sed -n 's/^.define EDN_VERSION_$(1)  *\([0-9][0-9]*\) *$$/\1/p' include/edn.h)
    VERSION := $(call edn_version_part,MAJOR).$(call edn_version_part,MINOR).$(call edn_version_part,PATCH)
endif

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2 -fvisibility=hidden
INCLUDES = -Iinclude -Isrc
LDFLAGS =

# Detect platform
UNAME_S := $(shell uname -s)

TARGET := $(shell $(CC) -dumpmachine 2>/dev/null || uname -m)

ARCH_FLAGS ?=

# Platform-specific libraries
ifeq ($(UNAME_S),Linux)
    LDLIBS = -lm -lpthread
else
    LDLIBS = -lpthread
endif

# Debug build
DEBUG ?= 0
ifeq ($(DEBUG),1)
    CFLAGS += -g -O0 -DDEBUG
    # leak sanitizer is bundled with asan on Linux but unavailable on macOS arm64.
    SANITIZERS = address,undefined
    ifeq ($(UNAME_S),Linux)
        SANITIZERS := $(SANITIZERS),leak
    endif
    CFLAGS += -fsanitize=$(SANITIZERS)
    LDFLAGS += -fsanitize=$(SANITIZERS)
else
    CFLAGS += -DNDEBUG
endif

# Clojure extension features (disabled by default)
# Includes: map namespace syntax, extended characters, metadata, ratio, extended integers
CLOJURE_EXTENSION ?= 0
ifneq (,$(filter 1,$(CLOJURE_EXTENSION) $(ALL)))
    CFLAGS += -DEDN_ENABLE_CLOJURE_EXTENSION
endif

# Experimental extension features (disabled by default)
# Includes: text blocks, underscore in numeric literals
EXPERIMENTAL_EXTENSION ?= 0
ifneq (,$(filter 1,$(EXPERIMENTAL_EXTENSION) $(ALL)))
    CFLAGS += -DEDN_ENABLE_EXPERIMENTAL_EXTENSION
endif

# Feature-flag fingerprint: force a rebuild when feature macros (or DEBUG)
# change, so stale objects compiled with different -D flags are never reused.
FLAG_SIGNATURE := CLOJURE=$(filter 1,$(CLOJURE_EXTENSION) $(ALL))|EXPERIMENTAL=$(filter 1,$(EXPERIMENTAL_EXTENSION) $(ALL))|DEBUG=$(DEBUG)|SANITIZERS=$(SANITIZERS)
.PHONY: FORCE
FORCE:
.build-flags: FORCE
	@if [ "$$(cat $@ 2>/dev/null)" != "$(FLAG_SIGNATURE)" ]; then \
		echo "$(FLAG_SIGNATURE)" > $@; \
	fi

# Verbose mode
VERBOSE ?= 0
ifeq ($(VERBOSE),1)
    Q =
else
    Q = @
endif

# Source files
SRCS = src/edn.c src/diagnostics.c src/arena.c src/simd.c src/string.c src/number.c src/character.c src/identifier.c src/symbolic.c src/equality.c src/uniqueness.c src/collection.c src/tagged.c src/discard.c src/reader.c src/stream.c src/metadata.c src/newline_finder.c src/writer.c src/ryu/d2s.c

# Native build objects and library
OBJS = $(SRCS:.c=.o)
LIB = libedn.a

# Library headers. Every object depends on all of them, so a header-only edit
# rebuilds the library and, through $(LIB), the tests, benchmarks and examples.
HEADERS = $(wildcard include/*.h src/*.h src/ryu/*.h)

# Rebuild objects whenever the feature-flag fingerprint or a header changes.
$(OBJS): .build-flags $(HEADERS)

# Shared library
ifeq ($(UNAME_S),Darwin)
    SHARED_LIB = libedn.dylib
    SHARED_FLAGS = -dynamiclib -install_name @rpath/$(SHARED_LIB)
    FIX_INSTALL_NAME = install_name_tool -id $(LIBDIR)/$(SHARED_LIB) \
                       $(DESTDIR)$(LIBDIR)/$(SHARED_LIB)
else
    SHARED_LIB = libedn.so
    SHARED_FLAGS = -shared -fPIC
    FIX_INSTALL_NAME = :
endif

# WebAssembly build objects and outputs
WASM_SRCS = $(SRCS) bindings/wasm/wasm_edn.c
WASM_OBJS = $(WASM_SRCS:.c=.wasm.o)
$(WASM_OBJS): $(HEADERS)
WASM_LIB = libedn.wasm.a
WASM_MODULE = edn.wasm
WASM_JS = edn.js

# WebAssembly SIMD128 flags
WASM_COMPILE_FLAGS = -msimd128 -mbulk-memory
WASM_LINK_FLAGS = -msimd128 -mbulk-memory
WASM_LINK_FLAGS += -s EXPORTED_RUNTIME_METHODS=ccall,cwrap,Emval
WASM_LINK_FLAGS += -s ALLOW_MEMORY_GROWTH=1
WASM_LINK_FLAGS += -s INITIAL_MEMORY=33554432
WASM_LINK_FLAGS += -s MAXIMUM_MEMORY=4294967296
WASM_LINK_FLAGS += -s EXPORT_ALL=0
WASM_LINK_FLAGS += -lembind
WASM_LINK_FLAGS += -s STACK_SIZE=5242880

# Test files
TEST_SRCS = $(wildcard test/*.c)
TEST_BINS = $(TEST_SRCS:.c=)

# Benchmark files
BENCH_SRCS = $(wildcard bench/*.c)
BENCH_BINS = $(BENCH_SRCS:.c=)

# Example files
EXAMPLES_SRCS = $(wildcard examples/*.c)
EXAMPLES_BINS = $(EXAMPLES_SRCS:.c=)

# Default target
.PHONY: all
all: $(LIB)
	@echo "✓ Build complete: $(LIB)"
	@echo "  Run 'make test' to run tests"
	@echo "  Run 'make shared' to build shared library ($(SHARED_LIB))"
	@echo "  Run 'make info' to see build configuration"

# Build shared library target
.PHONY: shared
shared: $(SHARED_LIB)
	@echo "✓ Shared library build complete: $(SHARED_LIB)"
	@echo "  Use this for FFI bindings (Java, Python, etc.)"

.PHONY: version
version:
	@echo "$(VERSION)"

.PHONY: amalgamation
amalgamation: dist/edn.c dist/edn.h

dist/edn.c: tools/amalgamate.awk LICENSE src/ryu/LICENSE $(SRCS) $(HEADERS) Makefile
	@echo "  GEN     $@"
	$(Q)mkdir -p dist
	$(Q)awk -v version="$(VERSION)" -f tools/amalgamate.awk \
		LICENSE src/ryu/LICENSE $(SRCS) > $@.tmp && mv $@.tmp $@

dist/edn.h: include/edn.h
	@echo "  COPY    $@"
	$(Q)mkdir -p dist
	$(Q)cp $< $@

DIST_NAME = edn-amalgamation-$(VERSION)

.PHONY: dist
dist: amalgamation
	@echo "  DIST    dist/$(DIST_NAME).{tar.gz,zip}"
	$(Q)set -e; dir=$$(mktemp -d dist/.pack.XXXXXXXX); trap 'rm -rf "$$dir"' EXIT; \
		mkdir "$$dir/$(DIST_NAME)"; \
		cp dist/edn.c dist/edn.h "$$dir/$(DIST_NAME)/"; \
		(cd "$$dir" && cmake -E tar czf $(DIST_NAME).tar.gz --format=gnutar $(DIST_NAME) && \
			cmake -E tar cf $(DIST_NAME).zip --format=zip $(DIST_NAME)); \
		mv "$$dir/$(DIST_NAME).tar.gz" "$$dir/$(DIST_NAME).zip" dist/

.PHONY: test-amalgamation
test-amalgamation: amalgamation
	$(Q)cmp include/edn.h dist/edn.h
	$(Q)set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
		cp dist/edn.c dist/edn.h "$$dir/"; \
		$(CC) $(CFLAGS) $(ARCH_FLAGS) -c "$$dir/edn.c" -o "$$dir/edn.o"; \
		for src in $(TEST_SRCS); do \
			$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) "$$src" "$$dir/edn.o" \
				$(LDFLAGS) $(LDLIBS) -o "$$dir/test"; \
			"$$dir/test"; \
		done

# Build static library
$(LIB): $(OBJS)
	@echo "  AR      $@"
	$(Q)$(AR) rcs $@ $^

# Build shared library
$(SHARED_LIB): $(SRCS) $(HEADERS) .build-flags
	@echo "  CC      $@ (shared)"
	$(Q)$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) -DEDN_BUILDING_SHARED $(SHARED_FLAGS) -fPIC $(filter %.c,$^) -o $@ $(LDLIBS)

# Compile source files
%.o: %.c
	@echo "  CC      $@"
	$(Q)$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) -c $< -o $@

# Build and run tests
.PHONY: test
test: $(TEST_BINS)
	@echo "Running tests..."
	$(Q)for test in $(TEST_BINS); do \
		echo ""; \
		./$$test || exit 1; \
	done

# Build individual test
test/%: test/%.c test/test_framework.h $(LIB)
	@echo "  CC      $@"
	$(Q)$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) $< $(LIB) $(LDFLAGS) $(LDLIBS) -o $@
	@./$@

# GNU-standard alias for 'test' (used by packagers, e.g. Nixpkgs stdenv)
.PHONY: check
check: test

# Build and run quick benchmark
.PHONY: bench
bench: bench/bench_integration
	@./bench/bench_integration

# Run serially even when the binaries are built with -j.
.PHONY: bench-baseline
bench-baseline: bench/bench_memory bench/bench_lookup bench/bench_writer bench/bench_context bench/bench_stream bench/bench_integration
	$(Q)for benchmark in $^; do ./$$benchmark || exit 1; done

.PHONY: bench-memory bench-lookup bench-writer bench-context bench-stream
bench-stream: bench/bench_stream
	@./$<

bench-context: bench/bench_context
	@./$<

bench-memory: bench/bench_memory
	@./$<

bench-lookup: bench/bench_lookup
	@./$<

bench-writer: bench/bench_writer
	@./$<

# Run Clojure benchmarks (clojure.edn and fast-edn)
.PHONY: bench-clj
bench-clj:
	@clojure -M -m bench-integration

# Build and run comparison benchmarks (C, then Clojure)
.PHONY: bench-compare
bench-compare: bench bench-clj

# Build and run WebAssembly benchmarks
.PHONY: bench-wasm
bench-wasm: wasm
	@echo "Running WebAssembly benchmarks..."
	@node --expose-gc bench/bench_wasm.js

# Build and run all benchmarks (C + WASM)
.PHONY: bench-all
bench-all: $(BENCH_BINS) bench-wasm
	@echo "Running all benchmarks..."
	$(Q)for benchmark in $(BENCH_BINS); do \
		echo ""; \
		./$$benchmark || exit 1; \
	done

# Build benchmarks only
.PHONY: bench-build
bench-build: $(BENCH_BINS)

# Keep allocator instrumentation out of libedn and all timed benchmarks.
bench/bench_memory: bench/bench_memory.c bench/bench_alloc.h bench/bench_data.h $(SRCS) $(HEADERS) .build-flags
	@echo "  CC      $@"
	$(Q)$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) -include bench/bench_alloc.h $< $(SRCS) $(LDFLAGS) $(LDLIBS) -o $@

bench/%: bench/%.c $(wildcard bench/*.h) $(LIB)
	@echo "  CC      $@"
	$(Q)$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) -D_POSIX_C_SOURCE=200809L -O3 $< $(LIB) $(LDFLAGS) $(LDLIBS) -o $@

# Build examples
.PHONY: examples
examples: $(EXAMPLES_BINS)

examples/%: examples/%.c $(LIB)
	@echo "  CC      $@"
	$(Q)$(CC) $(CFLAGS) $(ARCH_FLAGS) $(INCLUDES) $< $(LIB) $(LDFLAGS) $(LDLIBS) -o $@

# Build CLI tool
.PHONY: cli
cli: examples/edn_cli

# Build TUI tool
.PHONY: tui
tui: examples/edn_tui

# Debug build
.PHONY: debug
debug:
	$(MAKE) DEBUG=1

# libFuzzer harness (requires clang)
.PHONY: fuzz
fuzz:
	@echo "  CC      fuzz_edn (clang + libFuzzer)"
	$(Q)clang -std=c11 -g -O1 -fsanitize=fuzzer,address,undefined \
		-DEDN_ENABLE_CLOJURE_EXTENSION -DEDN_ENABLE_EXPERIMENTAL_EXTENSION \
		$(ARCH_FLAGS) $(INCLUDES) \
		fuzz/fuzz_edn.c $(SRCS) -o fuzz_edn -lpthread $(if $(filter Linux,$(UNAME_S)),-lm)
	@echo "✓ Fuzzer built: ./fuzz_edn"
	@echo "  Run: ./fuzz_edn -max_len=65536 corpus/"

# WebAssembly targets
.PHONY: wasm
wasm: $(WASM_MODULE)
	@echo "✓ WebAssembly build complete: $(WASM_MODULE), $(WASM_JS)"
	@echo "  SIMD128 support enabled"
	@echo ""
	@echo "Files created in project root:"
	@echo "  - edn.wasm (WebAssembly module)"
	@echo "  - edn.js (JavaScript loader)"
	@echo ""
	@echo "To test in Node.js, run:"
	@echo "  node examples/wasm_example.js"

# Build WebAssembly module with JavaScript glue code
$(WASM_MODULE): $(WASM_OBJS)
	@echo "  EMCC    $@"
	$(Q)$(EMCC) -std=gnu11 -O2 $(WASM_LINK_FLAGS) $(INCLUDES) $(WASM_OBJS) -o $(WASM_JS)

# Build WebAssembly static library
$(WASM_LIB): $(WASM_OBJS)
	@echo "  EMAR    $@"
	$(Q)$(EMAR) rcs $@ $^

# Compile WebAssembly object files
%.wasm.o: %.c
	@echo "  EMCC    $@"
	$(Q)$(EMCC) -std=gnu11 -Wall -Wextra -Wpedantic -O2 \
		-Wno-dollar-in-identifier-extension \
		-Wno-gnu-zero-variadic-macro-arguments \
		$(filter -D%, $(CFLAGS)) $(WASM_COMPILE_FLAGS) $(INCLUDES) -c $< -o $@

# Clean build artifacts
.PHONY: clean
clean:
	@echo "  CLEAN"
	$(Q)rm -f $(OBJS) $(LIB) $(SHARED_LIB)
	$(Q)rm -f $(WASM_OBJS) $(WASM_LIB) $(WASM_MODULE) $(WASM_JS) edn.wasm.map
	$(Q)rm -f $(TEST_BINS)
	$(Q)rm -f $(BENCH_BINS)
	$(Q)rm -f $(EXAMPLES_BINS)
	$(Q)rm -rf *.dSYM test/*.dSYM bench/*.dSYM
	$(Q)rm -rf profile_*.trace
	$(Q)rm -f .build-flags
	$(Q)rm -f dist/edn.c dist/edn.c.tmp dist/edn.h
	$(Q)rm -f dist/edn-amalgamation-*.tar.gz dist/edn-amalgamation-*.zip

# Man pages
# The sources are man/*.rst.
# Run 'make man' after editing a source and commit both files.
RST2MAN ?= rst2man
RST2MAN_FLAGS ?= --strict --syntax-highlight=none
# man/<name>.<section>.rst generates man/<name>.<section>
MAN_SRCS  = $(wildcard man/*.[0-9].rst)
MAN_PAGES = $(MAN_SRCS:.rst=)

# - drops the Docutils version comment;
# - puts the library version in the page footer;
# - turns hyphenation off;
MAN_FIXUP = /^\.\\" by the Docutils .* manpage writer\.$$/ { next } \
            /^\.TH / { sub(/"edn\.c"/, "\"edn.c $(VERSION)\"") } \
            { print } \
            /^\.TH / { print ".nr HY 0"; print ".nh" }

.PHONY: man
man:
	@command -v $(RST2MAN) >/dev/null 2>&1 || { \
		echo "Error: '$(RST2MAN)' not found. Install Docutils to regenerate man pages."; \
		exit 1; \
	}
	$(Q)for src in $(MAN_SRCS); do \
		page=$${src%.rst}; \
		echo "  MAN     $$page"; \
		$(RST2MAN) $(RST2MAN_FLAGS) $$src $$page.tmp \
			&& awk '$(MAN_FIXUP)' $$page.tmp > $$page \
			&& rm -f $$page.tmp \
			|| { rm -f $$page.tmp; exit 1; }; \
	done

# Installation
PREFIX       ?= /usr/local
LIBDIR       ?= $(PREFIX)/lib
INCLUDEDIR   ?= $(PREFIX)/include
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig
MANDIR       ?= $(PREFIX)/share/man
INSTALL      ?= install

# Feature macros baked into the installed header
FEATURE_MACROS := $(patsubst -D%,%,$(filter -DEDN_ENABLE_%,$(CFLAGS)))

.PHONY: install
install: $(LIB) $(SHARED_LIB)
	$(INSTALL) -d $(DESTDIR)$(LIBDIR) $(DESTDIR)$(INCLUDEDIR) $(DESTDIR)$(PKGCONFIGDIR)
	$(INSTALL) -m 644 $(LIB) $(DESTDIR)$(LIBDIR)/
	$(INSTALL) -m 755 $(SHARED_LIB) $(DESTDIR)$(LIBDIR)/
	for page in $(MAN_PAGES); do \
		dir=$(DESTDIR)$(MANDIR)/man$${page##*.}; \
		$(INSTALL) -d $$dir && $(INSTALL) -m 644 $$page $$dir/ || exit 1; \
	done
	$(FIX_INSTALL_NAME)
	awk -v defs="$(FEATURE_MACROS)" '{ print } /^#define EDN_H$$/ { \
		n = split(defs, d, " "); \
		for (i = 1; i <= n; i++) print "#ifndef " d[i] "\n#define " d[i] "\n#endif" }' \
		include/edn.h > $(DESTDIR)$(INCLUDEDIR)/edn.h
	chmod 644 $(DESTDIR)$(INCLUDEDIR)/edn.h
	printf '%s\n' 'prefix=$(PREFIX)' 'libdir=$(LIBDIR)' 'includedir=$(INCLUDEDIR)' '' \
		'Name: edn' 'Description: Fast zero-dependency EDN reader/writer' \
		'Version: $(VERSION)' 'Cflags: -I$${includedir}' \
		'Libs: -L$${libdir} -ledn' 'Libs.private: $(LDLIBS)' \
		> $(DESTDIR)$(PKGCONFIGDIR)/edn.pc

.PHONY: uninstall
uninstall:
	rm -f $(DESTDIR)$(LIBDIR)/$(LIB) $(DESTDIR)$(LIBDIR)/$(SHARED_LIB) \
		  $(DESTDIR)$(INCLUDEDIR)/edn.h $(DESTDIR)$(PKGCONFIGDIR)/edn.pc \
		  $(foreach page,$(MAN_PAGES),$(DESTDIR)$(MANDIR)/man$(subst .,,$(suffix $(page)))/$(notdir $(page)))

# Print configuration
.PHONY: info
info:
	@echo "EDN.C Build Configuration"
	@echo "========================="
	@echo "Version:      $(VERSION)"
	@echo "Target:       $(TARGET)"
	@echo "Compiler:     $(CC)"
	@echo "CFLAGS:       $(CFLAGS) $(ARCH_FLAGS)"
	@echo "Debug:        $(DEBUG)"
	@echo "Sources:      $(SRCS)"
	@echo "Tests:        $(TEST_SRCS)"
	@echo "Benchmarks:   $(BENCH_SRCS)"
	@echo ""
	@echo "WebAssembly Configuration"
	@echo "========================="
	@echo "Compiler:     $(EMCC)"
	@echo "CFLAGS:       $(CFLAGS) $(WASM_FLAGS)"
	@echo "WASM Sources: $(WASM_SRCS)"

.PHONY: info-wasm
info-wasm:
	@echo "EDN.C WebAssembly Build Configuration"
	@echo "======================================"
	@echo "Compiler:     $(EMCC)"
	@echo "CFLAGS:       $(CFLAGS) $(WASM_FLAGS)"
	@echo "SIMD:         SIMD128 enabled"
	@echo "Sources:      $(WASM_SRCS)"
	@echo ""
	@echo "Optional features:"
	@echo "  CLOJURE_EXTENSION:        $(CLOJURE_EXTENSION)"
	@echo "  EXPERIMENTAL_EXTENSION:   $(EXPERIMENTAL_EXTENSION)"

# Help
# Vendored third-party trees that must NOT be reformatted (keep upstream style).
FORMAT_EXCLUDES = -not -path 'src/ryu/*'

# Format all source files with clang-format
.PHONY: format
format:
	@echo "  FORMAT  all C files"
	$(Q)find src include test bench examples bindings -name '*.[ch]' $(FORMAT_EXCLUDES) -exec clang-format -i {} +

# Check formatting without modifying files
.PHONY: format-check
format-check:
	@echo "  FORMAT-CHECK"
	$(Q)find src include test bench examples bindings -name '*.[ch]' $(FORMAT_EXCLUDES) -exec clang-format --dry-run -Werror {} +

# Generate compile_commands.json and .clangd for LSP
.PHONY: compile-commands
compile-commands: clean
	@echo "  GEN     compile_commands.json + .clangd"
	@if command -v bear >/dev/null 2>&1; then \
		bear -- $(MAKE) all test; \
	elif command -v compiledb >/dev/null 2>&1; then \
		compiledb make all test; \
	else \
		echo "Error: Please install 'bear' or 'compiledb' to generate compile_commands.json"; \
		echo "  macOS: brew install bear"; \
		echo "  Linux: apt-get install bear (or pip install compiledb)"; \
		exit 1; \
	fi
	@./generate_clangd.sh

# Generate .clangd configuration with auto-detected Emscripten paths
.PHONY: clangd
clangd:
	@./generate_clangd.sh

.PHONY: help
help:
	@echo "EDN.C Makefile targets:"
	@echo ""
	@echo "Native builds:"
	@echo "  make                  - Build static library ($(LIB))"
	@echo "  make shared           - Build shared library ($(SHARED_LIB)) for FFI"
	@echo "  make version          - Print the library version"
	@echo "  make amalgamation     - Generate dist/edn.c and dist/edn.h"
	@echo "  make dist             - Package the two-file distribution as tar.gz and ZIP (requires CMake)"
	@echo "  make test-amalgamation - Run all tests against the two-file distribution"
	@echo "  make test             - Build and run all tests"
	@echo "  make check            - Alias for 'make test'"
	@echo "  make install          - Install lib, header, edn.pc, man pages (PREFIX=/usr/local, DESTDIR=)"
	@echo "  make uninstall        - Remove installed files"
	@echo "  make cli              - Build CLI tool (examples/edn_cli)"
	@echo "  make tui              - Build TUI viewer (examples/edn_tui)"
	@echo "  make examples         - Build all example programs"
	@echo "  make bench            - Build and run quick benchmark (C integration)"
	@echo "  make bench-baseline   - Run memory, lookup, writer, context and parser benchmarks"
	@echo "  make bench-context    - Compare fresh and reusable readers"
	@echo "  make bench-memory     - Measure reader allocations and arena usage"
	@echo "  make bench-lookup     - Measure first and repeated keyword lookups"
	@echo "  make bench-writer     - Measure serialization throughput"
	@echo "  make bench-clj        - Run Clojure benchmarks (clojure.edn and fast-edn)"
	@echo "  make bench-compare    - Run C and Clojure benchmarks for comparison"
	@echo "  make bench-all        - Build and run all benchmarks (C + WASM)"
	@echo "  make bench-build      - Build benchmarks only (don't run)"
	@echo "  make debug            - Build with debug symbols and sanitizers"
	@echo ""
	@echo "WebAssembly builds:"
	@echo "  make wasm             - Build WebAssembly module ($(WASM_MODULE))"
	@echo "  make bench-wasm       - Build and run WebAssembly benchmarks"
	@echo "  make info-wasm        - Print WebAssembly build configuration"
	@echo ""
	@echo "Development tools:"
	@echo "  make format           - Format all C files with clang-format"
	@echo "  make format-check     - Check formatting without modifying files"
	@echo "  make man              - Regenerate man pages from man/*.rst (requires rst2man)"
	@echo "  make compile-commands - Generate compile_commands.json + .clangd for LSP"
	@echo "  make clangd           - Regenerate .clangd configuration only"
	@echo "  make clean            - Remove all build artifacts"
	@echo "  make info             - Print build configuration (native + WASM)"
	@echo "  make help             - Show this help message"
	@echo ""
	@echo "Options (apply to both native and WASM builds):"
	@echo "  CLOJURE_EXTENSION=1        - Enable Clojure extensions (ratio, extended integers, metadata, etc.)"
	@echo "  EXPERIMENTAL_EXTENSION=1   - Enable experimental features (text blocks, underscores in numbers)"
	@echo "  ALL=1                       - Enable all features at once"
	@echo "  VERBOSE=1                   - Show full compiler commands"
	@echo "  DEBUG=1                     - Enable debug build (native only)"
	@echo ""
	@echo "WebAssembly requirements:"
	@echo "  - Emscripten SDK (https://emscripten.org/)"
	@echo "  - Node.js with WASM SIMD support (v16.4+ or use --experimental-wasm-simd)"

.DEFAULT_GOAL := all
