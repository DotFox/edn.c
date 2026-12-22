=====
 edn
=====

-------------------------------------
 EDN reader and writer library for C
-------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-22

Synopsis
========

.. code-block:: c

   #include <edn.h>

Compile and link with the flags reported by ``pkg-config``:

.. code-block:: sh

   cc prog.c $(pkg-config --cflags --libs edn)

Quick start
===========

Save this program as ``hello.c``. It reads a single document and looks up
the keyword ``:name``. The input buffer must stay valid and unchanged while
the tree is in use. Only the root needs to be freed.

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(void)
   {
       const char *input = "{:name \"Alice\" :age 30}";
       edn_result_t r = edn_read_document(input, 0);
       if (r.error != EDN_OK) {
           edn_print_error(stderr, NULL, input, 0, &r);
           return 1;
       }

       const edn_value_t *name = edn_map_get_keyword(r.value, "name");
       size_t len;
       const char *text = edn_string_get(name, &len);
       if (text != NULL) {
           fputs("Hello, ", stdout);
           fwrite(text, 1, len, stdout);
           puts("!");
       }

       edn_free(r.value);
       return 0;
   }

With the library installed, compile and run the program to print
``Hello, Alice!``. For a build from a checkout, see **edn_build**\ (7).

.. code-block:: sh

   cc hello.c $(pkg-config --cflags --libs edn) -o hello
   ./hello

Description
===========

edn.c reads and writes EDN (Extensible Data Notation), the data format used by
Clojure.

Reader
   ``edn_read()`` parses a UTF-8 buffer into a tree of ``edn_value_t`` values.
   Use ``edn_read_path()`` for a filename or ``edn_read_file()`` for a stream.
   Accessor functions return the type of a value, its scalar contents and the
   elements of collections. The tree cannot be modified.

Event reader
   Feed chunks to ``edn_reader_feed()`` and handle values as they arrive.
   The callback can skip whole forms or the rest of a collection.

Writer
   ``edn_write()`` and related functions serialize a value tree back to EDN
   text.

Streaming emitter
   The ``edn_emit_*()`` functions produce EDN text directly from a sequence of
   calls, without a value tree.

The syntax accepted by the reader is described in **edn**\ (5).

Memory
------

Call ``edn_free()`` once on the root returned by ``edn_read()``,
``edn_read_document()``, ``edn_read_with_options()``, ``edn_read_file()`` or
``edn_read_path()``. A caller-supplied EOF value keeps its original owner.
Never free child values separately.

For repeated reads, ``edn_context_read()`` and ``edn_context_read_document()``
borrow memory from a reusable context. Its next read, reset or destruction
invalidates the entire tree. See **edn_read**\ (3).

File readers store the input in the tree's arena. Buffer readers borrow
the caller's input for the lifetime of the tree. Keep that buffer alive
and unchanged. Strings are decoded from the input on first
access, and the names of symbols, keywords and tags as well as the digits of
big numbers are returned as pointers into it. Use the lengths returned by
accessors. Views into the input can lack a final NUL byte, and a decoded
string can contain embedded NUL bytes. Copy any data you need to keep
after the tree expires.

Manual pages
============

**edn_read**\ (3)
   Reading a value, formatted diagnostics, parse options, reusable contexts, freeing.

**edn_reader_create**\ (3)
   Incremental input, events and selective reading.

**edn_type**\ (3)
   Value types, type predicates, booleans.

**edn_int64_get**\ (3)
   Integers, floats, big integers, big decimals, ratios.

**edn_string_get**\ (3)
   Strings, characters, symbols, keywords.

**edn_vector_get**\ (3)
   Lists, vectors, sets, maps, lookup and equality.

**edn_reader_register**\ (3)
   Tagged literals and custom readers.

**edn_external_create**\ (3)
   Wrapping C data in a value from a custom reader.

**edn_value_meta**\ (3)
   Metadata.

**edn_write**\ (3)
   Serializing a value tree.

**edn_emitter_create**\ (3)
   Streaming emitter.

**edn**\ (5)
   Syntax accepted by the reader.

**edn_build**\ (7)
   Building, installing, linking and benchmarking the library.

Optional features
=================

Two feature sets are selected when the library is built. Both are disabled by
default.

Clojure extension
   Built with ``make CLOJURE_EXTENSION=1`` or the CMake option
   ``EDN_ENABLE_CLOJURE_EXTENSION``. Adds ratios, hexadecimal, octal and
   arbitrary-radix integers, more string escapes and character names,
   namespaced map syntax and metadata. It also adds the functions
   ``edn_ratio_get()``, ``edn_bigratio_get()``, ``edn_value_meta()``,
   ``edn_value_has_meta()``, ``edn_emit_bigint()``, ``edn_emit_bigratio()``,
   ``edn_emit_bigdecimal()`` and ``edn_emit_meta()``.

Experimental extension
   Built with ``make EXPERIMENTAL_EXTENSION=1`` or the CMake option
   ``EDN_ENABLE_EXPERIMENTAL_EXTENSION``. Adds text blocks, underscores in
   numeric literals and ``\u`` character escapes of up to six digits.

``make ALL=1`` enables both.

The feature sets change the header as well as the library: with the Clojure
extension ``edn_type_t`` gains two enumerators, which shifts the numeric
values of the ones after them. A program must therefore be compiled with the
same settings as the library it links to. ``make install`` records the
settings in the installed ``edn.h``, so programs using the installed header
need no extra flags. When using the header from the source tree, define
``EDN_ENABLE_CLOJURE_EXTENSION`` and ``EDN_ENABLE_EXPERIMENTAL_EXTENSION``
exactly as they were defined for the library.

Versions
========

The version has the form *major.minor.release*, for example 1.12.0. The
first two numbers name the Clojure release whose reader syntax the library
follows, in full when it is built with the Clojure extension. The third
number counts the releases of edn.c for that Clojure release. A library
built without the extensions carries the same version.

The C interface is meant to stay compatible from one release to the next,
so the version says nothing about compatibility.

``edn.h`` defines the integer constants ``EDN_VERSION_MAJOR``,
``EDN_VERSION_MINOR`` and ``EDN_VERSION_PATCH`` and the string literal
``EDN_VERSION``. ``pkg-config --modversion edn`` reports the same version.

Error codes
===========

The reader reports errors in ``edn_result_t``, see **edn_read**\ (3). The
writer and the emitter return ``0`` on success and a negated ``edn_error_t``
value, for example ``-EDN_ERROR_INVALID_ARGUMENT``, on failure.

``EDN_OK``
   Success. Its value is ``0``.

``EDN_ERROR_INVALID_SYNTAX``
   Input that is not valid EDN and has no more specific code.

``EDN_ERROR_UNEXPECTED_EOF``
   The input ended where a value was expected.

``EDN_ERROR_UNTERMINATED_COLLECTION``
   The input ended inside a list, vector, map or set.

``EDN_ERROR_OUT_OF_MEMORY``
   An allocation failed.

``EDN_ERROR_INVALID_NUMBER``
   Malformed number.

``EDN_ERROR_INVALID_STRING``
   Malformed string.

``EDN_ERROR_INVALID_CHARACTER``
   Malformed character literal.

``EDN_ERROR_INVALID_DISCARD``
   ``#_`` with nothing to discard.

``EDN_ERROR_UNMATCHED_DELIMITER``
   A closing delimiter with no matching opening delimiter.

``EDN_ERROR_UNKNOWN_TAG``
   A tag with no registered reader, when the parse options ask for an error.

``EDN_ERROR_DUPLICATE_KEY``
   A map with two equal keys.

``EDN_ERROR_DUPLICATE_ELEMENT``
   A set with two equal elements.

``EDN_ERROR_MAX_DEPTH_EXCEEDED``
   Nesting deeper than the configured limit.

``EDN_ERROR_UNSUPPORTED_TYPE``
   The writer cannot serialize the value.

``EDN_ERROR_INVALID_ARGUMENT``
   An argument to a context or file read, ``edn_print_error()``, the writer
   or the emitter was invalid.

``EDN_ERROR_IO_FAILURE``
   A file operation failed.

``EDN_ERROR_INVALID_STATE``
   A context read was called recursively, or emitter calls were out of order.

Thread safety
=============

The reader keeps no global state, so different threads may parse different
inputs at the same time. Give each thread its own reader context.

A value tree must not be used by more than one thread at a time. Some
accessors store results in the tree on first use, for example
``edn_string_get()`` and the map and set lookup functions, and this is not
synchronized.

A reader registry has no locking. It may be shared by threads that only parse
with it, but must not be modified while another thread uses it.

The registry of external types, see **edn_external_create**\ (3), is global
to the process and protected by a lock. Register external types before
starting reads that depend on them.

An emitter must be used by one thread at a time.

Shared libraries
================

Public functions use ``EDN_API``. For a static library it expands to an
ordinary declaration. Define ``EDN_BUILDING_SHARED`` when compiling a shared
library to export the public API. The supplied build files set this flag
automatically.

When linking against the library built as a DLL, define ``EDN_USING_SHARED``
before including ``edn.h``, so that the functions are declared as imported.
The macro has no effect on other systems.

Examples
========

Read a map, access some of its values and write it back:

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>
   #include <stdlib.h>

   int main(void)
   {
       const char *input =
           "{:name \"Alice\" :age 30 :langs [:c :clojure]}";
       edn_result_t r = edn_read(input, 0);
       if (r.error != EDN_OK) {
           fprintf(stderr, "%zu:%zu: %s\n", r.error_start.line,
                   r.error_start.column, r.error_message);
           return 1;
       }
       const edn_value_t *map = r.value;

       const char *name =
           edn_string_get(edn_map_get_keyword(map, "name"), NULL);
       int64_t age = 0;
       edn_int64_get(edn_map_get_keyword(map, "age"), &age);
       size_t langs = edn_vector_count(edn_map_get_keyword(map, "langs"));
       if (name != NULL)
           printf("%s is %lld and knows %zu languages\n", name,
                  (long long) age, langs);

       char *text = edn_write(map);
       if (text != NULL)
           puts(text);
       free(text);

       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   Alice is 30 and knows 2 languages
   {:name "Alice", :age 30, :langs [:c :clojure]}

See also
========

**edn_read**\ (3), **edn_reader_create**\ (3), **edn_write**\ (3), **edn_emitter_create**\ (3),
**edn**\ (5)

The EDN specification: https://github.com/edn-format/edn
