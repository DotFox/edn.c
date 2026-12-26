===========
 edn_build
===========

---------------------------------------
 build, install and benchmark edn.c
---------------------------------------

:Manual section: 7
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-22

Description
===========

Use a C11 compiler and either GNU Make or CMake. The library has no
third-party runtime dependencies. Run the commands below from the root of
a source checkout. See **edn**\ (3) for a first program and **edn**\ (5)
for the syntax the reader accepts.

Two-file distribution
=====================

To embed edn.c in a project, unpack the ``edn-amalgamation`` archive from
a GitHub release and copy ``edn.c`` and ``edn.h`` together. The C file
includes the private headers, the Ryū conversion code and the license
texts. The public header is a copy of ``include/edn.h``.

To generate the same files from a source checkout, run ``make amalgamation``
with GNU Make and awk. The files are written to ``dist/``.

Compile ``edn.c`` once as C11. Include only ``edn.h`` in application code.
For example, save the quick start from **edn**\ (3) as ``hello.c`` next to
the two files. On Linux and macOS, build and run it with

.. code-block:: sh

   cc -std=c11 -O2 -I. hello.c edn.c -lm -pthread -o hello
   ./hello

The same files work with either or both optional extensions. Define
``EDN_ENABLE_CLOJURE_EXTENSION`` or ``EDN_ENABLE_EXPERIMENTAL_EXTENSION``
when compiling both the application and ``edn.c``. The Make feature flags
do not change the generated files.

Run ``make test-amalgamation`` to compile the pair in a temporary directory
and run the test suite against it. Use ``make test-amalgamation ALL=1``
to check both extensions together.

Release archives
----------------

``make dist`` uses CMake's archive tools to package the two files as
``dist/edn-amalgamation-VERSION.tar.gz`` and ``dist/edn-amalgamation-VERSION.zip``.
Each archive contains a directory named ``edn-amalgamation-VERSION``.
``make version`` prints the version from ``include/edn.h``.

Pushing a new tag of the form ``MAJOR.MINOR.PATCH`` (without a leading
``v``) triggers the GitHub release workflow. The tag must match the header
version. The workflow tests the two files with the default settings and
with both extensions enabled, then publishes a release with generated
notes and both archives.

GNU Make
========

On Linux and macOS, build the static library and run the test suite with

.. code-block:: sh

   make
   make test

On FreeBSD and OpenBSD use ``gmake``. To compile the quick start from
**edn**\ (3) against the default build, save it as ``hello.c`` and run

.. code-block:: sh

   cc -std=c11 -Iinclude hello.c libedn.a -lm -pthread -o hello
   ./hello

Installation
------------

The default prefix is ``/usr/local``. To install under your home directory
and compile the same program using the installed package, run

.. code-block:: sh

   make PREFIX="$HOME/.local" install
   export PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig:$PKG_CONFIG_PATH"
   cc hello.c $(pkg-config --cflags --libs edn) -o hello

The installation includes the static and shared libraries, ``edn.h``,
``edn.pc`` and the manual pages. On Linux, if the loader cannot find the
shared library, run ``LD_LIBRARY_PATH="$HOME/.local/lib" ./hello``. On
macOS the installed library records its absolute install name.

Open the installed API overview with ``man 3 edn``. From a checkout, use
``man ./man/edn.3``.

Use ``PREFIX`` to select the final location and ``DESTDIR`` to stage a package.
These commands install into a staging directory and then remove those files.

.. code-block:: sh

   make PREFIX=/usr DESTDIR=/tmp/stage install
   make PREFIX=/usr DESTDIR=/tmp/stage uninstall

Use the same directory settings for installation and removal. Individual
paths can be overridden with ``LIBDIR`` (default ``$(PREFIX)/lib``),
``INCLUDEDIR`` (``$(PREFIX)/include``), ``PKGCONFIGDIR`` (``$(LIBDIR)/pkgconfig``)
and ``MANDIR`` (``$(PREFIX)/share/man``). ``VERSION`` sets the version in
``edn.pc``.

Feature flags
-------------

Use ``make CLOJURE_EXTENSION=1``, ``make EXPERIMENTAL_EXTENSION=1`` or
``make ALL=1`` for both. Pass the same options to ``make test`` and
``make install``. The installed header records these settings. When
compiling against the source tree, match the library's feature macros
as described in **edn**\ (3).

CMake
=====

For a standalone static build, CMake includes tests, benchmarks and
examples by default. To install just the library, header and CMake
package, run

.. code-block:: sh

   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
       -DEDN_BUILD_TESTS=OFF \
       -DEDN_BUILD_BENCHMARKS=OFF -DEDN_BUILD_EXAMPLES=OFF
   cmake --build build --config Release
   cmake --install build --config Release --prefix "$HOME/.local"

Keep the configuration consistent across all three commands. Single-config
generators use ``CMAKE_BUILD_TYPE``, while multi-config generators select
the configuration at build and install time.

In a consuming project's ``CMakeLists.txt``, link the installed target.

.. code-block:: cmake

   find_package(edn CONFIG REQUIRED)
   target_link_libraries(myapp PRIVATE edn::edn)

If CMake cannot locate the package, set ``CMAKE_PREFIX_PATH`` to the install
prefix. To build from a checkout inside the application instead, use

.. code-block:: cmake

   add_subdirectory(external/edn.c)
   target_link_libraries(myapp PRIVATE edn::edn)

Both forms propagate the include path and the enabled feature definitions.
Use ``EDN_ENABLE_CLOJURE_EXTENSION`` and ``EDN_ENABLE_EXPERIMENTAL_EXTENSION``
to select features. Set ``EDN_BUILD_SHARED=ON`` for a shared library.
Embedded and shared builds default to the library alone. Some tests and
benchmarks use private symbols and require a static build.

Windows
-------

Use CMake with MSVC, MinGW or Clang. Visual Studio can open
``CMakeLists.txt`` directly. From a developer shell, run ``.\build.bat``
or ``.\build.ps1 -Test``. To select a toolchain explicitly, run one of
these commands from the checkout root:

.. code-block:: bat

   cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
   cmake -S . -B build-mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release

For MinGW, put ``gcc`` and ``mingw32-make`` on the search path first.
Build and test from the selected build directory. For example, with MSVC:

.. code-block:: bat

   cd build-msvc
   cmake --build . --config Release
   ctest -C Release --output-on-failure

WebAssembly
===========

With Emscripten's ``emcc`` on the search path, ``make wasm`` produces
``edn.wasm`` and ``edn.js`` with SIMD128 enabled. The JavaScript bridge for
tagged literals lives in ``bindings/wasm/wasm_edn.c``. Use a browser or
Node.js with WebAssembly SIMD support.

.. code-block:: sh

   make wasm
   node examples/wasm_example.js
   make bench-wasm
   make info-wasm

Example programs
================

Use the command-line formatter with a file or standard input.

.. code-block:: sh

   make cli
   ./examples/edn_cli docs/showcase_simple.edn
   echo '{:name "Alice" :age 30}' | ./examples/edn_cli

To explore the same file interactively, run

.. code-block:: sh

   make tui
   ./examples/edn_tui docs/showcase_simple.edn

Use the arrow keys to navigate, Enter or Space to expand or collapse a
value, and ``q`` to quit.

Benchmarks
==========

Run ``make bench-baseline`` to measure the following workloads in sequence.
Use the same machine, compiler and feature flags when comparing builds.

``make bench-memory``
   Count successful library calls to ``malloc``, ``calloc`` and ``realloc``.
   Requested bytes include each new allocation size in full. ``Req/B``
   divides that total by input bytes. Peak is the maximum sum of live
   requests. Retained is the sum just before ``edn_free()``. Arena used
   includes alignment padding and extra pages used to build collections.
   These figures exclude the stack, input buffer, allocator overhead and
   OS memory use. The first 256 temporary pointers live on the parser's
   stack.

   ``Warm calls`` counts heap requests on the second read of the same
   document with a reusable context. The other columns describe a fresh
   read. Map cases include measurements before and after the first lookup.
   The event reader table shows live bytes after creation, peak bytes
   and live bytes after reading or skipping a 128 KiB string.
   The benchmark fails if tracked bytes remain after cleanup.

``make bench-lookup``
   Measure ``edn_map_get_keyword()`` in nanoseconds for maps with 4, 16, 17,
   256 and 4096 entries. Each first lookup uses a fresh map. Parsing,
   including index construction, is outside the timed interval. Warm runs
   reuse one map for repeated last-key hits, a deterministic mix of hits
   or missing keys. Each batch contains 16 first lookups or 256 warm
   lookups. Timing excludes key generation, result checks and cleanup.

``make bench-writer``
   Serialize a tree as compact, pretty or sorted EDN. Buffer cases reuse
   a preallocated destination. The compact string case includes allocation
   and ``free()``. The benchmark compares the string and buffer outputs
   before timing. Throughput uses the output length excluding the final NUL.

``make bench-context``
   Compare repeated reads followed by ``edn_free()`` with reads that reset
   and reuse one context. Context creation and destruction are excluded.

``make bench-stream``
   Compare ``edn_read_document()`` and ``edn_free()`` with full event
   delivery from one buffer or in 4096-byte chunks. The callback counts
   events. A fourth run skips the first form in 4096-byte chunks.
   All runs read the same two-element vector, check its final integer
   and include creation and cleanup. The tree run includes duplicate
   checks. The event runs leave those checks to the caller. Input preparation
   and file I/O are outside the timed interval.

``make bench``
   Measure parse time and input throughput with and without ``edn_free()``.

With CMake, enable ``EDN_BUILD_BENCHMARKS`` and run ``bench_memory``,
``bench_lookup``, ``bench_writer``, ``bench_context``, ``bench_stream`` or ``bench_integration``
from the repository root so they can find ``bench/data/``. The Make target
``bench-all`` also runs WebAssembly benchmarks.

Source overview
===============

The tree reader in ``src/edn.c`` allocates values in an arena
(``src/arena.c``). Unescaped strings can refer directly to the input
buffer, so keep it unchanged until the tree is freed. See **edn_read(3)**
for ownership rules.

In ``src/collection.c``, nested collections share a stack of pending items.
Each closing delimiter gives the reader the final item count, so it can
allocate the collection once and reuse stack pages for later collections.
Maps store keys and values in parallel arrays. For duplicate checks and
map and set lookups, see ``src/uniqueness.c`` and ``src/equality.c``.

Tagged literals are parsed in ``src/tagged.c``. The registry in
``src/reader.c`` maps tags to application callbacks described in
**edn_reader_register(3)**. The streaming event reader lives in
``src/stream.c``.

Development
===========

Follow the existing C11 style and add tests for new behavior.
``make check`` runs the full suite. For a single suite, build and run
the corresponding executable, for example ``make test/test_basic`` and
``./test/test_basic``. Run ``sh test/install_check.sh`` to check a staged
install, compilation with pkg-config and removal.

``make DEBUG=1 test`` enables debug symbols and sanitizers. Use
``VERBOSE=1`` to see compiler commands, ``make info`` to inspect build
settings and ``make clean`` to remove build products. ``make compile-commands``
uses Bear or compiledb to generate ``compile_commands.json`` and ``.clangd``.

Run ``make format`` to apply the project's clang-format style or
``make format-check`` to check it without editing files.

Edit manual pages in ``man/*.rst``. Run ``make man`` with Docutils'
``rst2man`` installed, and commit the generated pages with their sources.
Preview a page with ``man ./man/edn.3``. Building and installing the
library use the committed pages and do not require Docutils.

See also
========

**edn**\ (3), **edn_read**\ (3), **edn**\ (5)
