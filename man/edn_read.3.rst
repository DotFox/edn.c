==========
 edn_read
==========

-------------------------------------------
 read an EDN value from a buffer or file
-------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-22

Synopsis
========

.. code-block:: c

   #include <edn.h>

   edn_result_t edn_read(const char *input, size_t length);
   edn_result_t edn_read_document(const char *input, size_t length);
   edn_result_t edn_read_with_options(const char *input, size_t length,
                                      const edn_parse_options_t *options);
   edn_result_t edn_read_file(FILE *stream, const edn_parse_options_t *options);
   edn_result_t edn_read_path(const char *path, const edn_parse_options_t *options);

   int edn_print_error(FILE *stream, const char *source,
                       const char *input, size_t length,
                       const edn_result_t *result);
   void edn_free(edn_value_t *value);
   bool edn_source_position(const edn_value_t *value,
                            size_t *start, size_t *end);

   edn_context_t *edn_context_create(void);
   void edn_context_destroy(edn_context_t *ctx);
   void edn_context_reset(edn_context_t *ctx);
   void edn_context_set_retention_limit(edn_context_t *ctx, size_t bytes);
   edn_result_t edn_context_read(edn_context_t *ctx, const char *input,
                                 size_t length, const edn_parse_options_t *options);
   edn_result_t edn_context_read_document(edn_context_t *ctx, const char *input,
                                          size_t length, const edn_parse_options_t *options);

Description
===========

``edn_read()`` parses one EDN value from ``input`` and returns it together
with error information. ``edn_read_with_options()`` does the same with
non-default settings; passing ``NULL`` for ``options`` is equivalent to
``edn_read()``.

``input``
   The text to parse, encoded as UTF-8. The reader does not copy it, and
   values keep pointing into it: it must stay valid and unmodified until the
   tree is freed or its context is reset or destroyed.

``length``
   Number of bytes to parse. If it is ``0`` the input must be NUL-terminated
   and its length is taken with ``strlen()``. Otherwise the input does not
   need a terminator.

By default only the first value in the input is read. Whatever follows it is not
examined, so ``1 2`` reads as ``1``. To read several values from one buffer,
see `Examples`_.

Use ``edn_read_document()`` to require exactly one value. Only whitespace,
comments and complete ``#_`` discards may follow it. Empty input and input
containing only discarded forms are errors.

Files and streams
-----------------

``edn_read_path()`` opens ``path`` in binary mode and closes the file before
returning, including on error. Use ``edn_read_file()`` for an open stream
such as ``stdin``. It reads from the current position through EOF without
seeking. The caller owns the stream and may close it immediately after
the call. Source offsets and line numbers start at the first byte read.

Both functions buffer the entire input in memory before parsing it.
They require exactly one value, with the same rules as
``edn_read_document()``. Pass ``NULL`` for default options. Empty input
is an error even when ``eof_value`` is set.

On success, ``edn_free(result.value)`` releases both the input and the
tree. On failure, the reader releases the input before returning. Pass
``NULL`` and 0 as the input and length to ``edn_print_error()`` to print
the location and message. To include a source excerpt, keep your own
buffer and use ``edn_read_document()``.

Result
------

.. code-block:: c

   typedef struct {
       size_t offset;
       size_t line;
       size_t column;
   } edn_error_position_t;

   typedef struct {
       edn_value_t *value;
       edn_error_t error;
       edn_error_position_t error_start;
       edn_error_position_t error_end;
       const char *error_message;
   } edn_result_t;

On success ``error`` is ``EDN_OK``, ``error_message`` is ``NULL`` and
``value`` is the parsed value.

On failure ``value`` is ``NULL``, ``error`` is one of the codes listed under
`Errors`_ and ``error_message`` describes the problem in English. The message
has static storage duration and must not be freed. ``error_start`` and
``error_end`` delimit the offending input: ``error_start`` is its first byte
and ``error_end`` is one past its last byte.

In a position, ``offset`` is a byte offset from the start of the input,
starting at 0. ``line`` and ``column`` start at 1. ``column`` counts bytes,
not characters, and only a line feed starts a new line.

Diagnostics
-----------

``edn_print_error()`` writes a reader error to ``stream``. Pass a filename
or other label as ``source``, or ``NULL`` for ``<input>``. Pass the same
input and length used for the read. To print just the diagnostic header,
pass ``NULL`` for ``input``. Errors without a source position omit the line,
column and excerpt.

The caret marks the start of the error and tildes underline the rest of
the range on that line. For a mismatched delimiter the caret points to
the incorrect closer and shows which delimiter was expected. For an
unterminated collection it points to the end of input. The original
positions in ``result`` remain unchanged.

The excerpt includes the preceding line when available and shows at most
120 input bytes per line. Tabs expand to four spaces. Control bytes and
invalid UTF-8 bytes appear as hexadecimal escapes. The marker counts each
printed Unicode code point as one column, so wide or combining characters
may affect alignment. The header always uses byte columns.

Options
-------

.. code-block:: c

   typedef struct {
       size_t struct_size;
       edn_reader_registry_t *reader_registry;
       edn_value_t *eof_value;
       edn_default_reader_mode_t default_reader_mode;
       size_t max_depth;
   } edn_parse_options_t;

Initialize the structure to zero, set ``struct_size`` and then the fields
that should differ from the defaults.

``struct_size``
   Must be ``sizeof(edn_parse_options_t)``. Fields that lie beyond
   ``struct_size`` are not read and keep their defaults, which lets programs
   compiled against an older header work with a newer library. A value of 0
   is treated as the full size.

``reader_registry``
   Custom readers for tagged literals, or ``NULL``. See
   **edn_reader_register**\ (3).

``eof_value``
   Value to return when the input contains no value at all: it is empty or
   consists only of whitespace, comments and discarded forms. The result then
   has ``error`` set to ``EDN_OK`` and ``value`` set to this very pointer, not
   to a copy. Without it, such input fails with ``EDN_ERROR_UNEXPECTED_EOF``.
   Input that ends in the middle of a form is an error in both cases. The
   value still belongs to the caller, typically to another result: do not
   free it through the result that returned it.

``default_reader_mode``
   What to do with a tagged literal that has no registered reader. The
   default is ``EDN_DEFAULT_READER_PASSTHROUGH``. See
   **edn_reader_register**\ (3).

``max_depth``
   Maximum nesting depth. ``0`` selects the default of 1024. Each open list,
   vector, map and set counts as one level, and so does each tagged literal,
   each ``#_`` discard and each metadata form while its value is being read.
   Deeper input fails with ``EDN_ERROR_MAX_DEPTH_EXCEEDED``.

Reusable contexts
-----------------

Use ``edn_context_create()`` to reuse memory across reads of independent
documents. It returns ``NULL`` on allocation failure. Each context holds one
tree at a time. Use separate contexts for concurrent or recursive reads.

``edn_context_read()`` reads the first value, like ``edn_read_with_options()``.
``edn_context_read_document()`` requires exactly one value and reports empty
input as ``EDN_ERROR_UNEXPECTED_EOF`` even if ``eof_value`` is set. Both
accept ``NULL`` for the default options.

The context owns all parsed values and views. Each read resets the context
before parsing, invalidating the previous tree even if the new read fails.
Copy anything you need to keep. A supplied ``eof_value`` stays with its owner
and must remain valid across the reset.

``edn_context_reset()`` discards the tree and keeps up to 1 MiB of arena
capacity by default. Change this budget with ``edn_context_set_retention_limit()``.
The new limit applies at the next reset or read. The initial 16 KiB block
is always retained. A single parse can grow beyond the budget.
``edn_context_destroy()`` releases the context and all its blocks.

edn_free()
----------

Frees a value returned by the reader together with everything it contains.
``value`` may be ``NULL``.

Call ``edn_free()`` once on the root of an independently owned tree. Never
free a child, a borrowed context result or a returned EOF sentinel.

edn_source_position()
---------------------

Stores the byte range of the input that ``value`` was parsed from: ``start``
is the offset of its first byte and ``end`` is one past its last byte. Either
pointer may be ``NULL``. For a collection the range runs from the opening to
the closing delimiter. For a tagged literal, and for a value produced from
one by a custom reader, it runs from the ``#`` to the end of the tagged
value.

Return value
============

All read functions return an ``edn_result_t`` as described above.

``edn_print_error()`` returns 0 on success. A result with ``EDN_OK``
produces no output. A ``NULL`` stream or result returns
``-EDN_ERROR_INVALID_ARGUMENT``. A write failure returns
``-EDN_ERROR_IO_FAILURE``. The caller owns and flushes the stream.

``edn_source_position()`` returns ``true``, or ``false`` if ``value`` is
``NULL``.

Errors
======

``EDN_ERROR_INVALID_ARGUMENT``
   The context, file stream or path was ``NULL``.

``EDN_ERROR_IO_FAILURE``
   Opening, reading or closing the input file failed.

``EDN_ERROR_INVALID_STATE``
   A custom reader tried to read recursively with the active context.

``EDN_ERROR_INVALID_SYNTAX``
   ``input`` is ``NULL``; an invalid symbol or keyword; a map with an odd
   number of forms; a malformed tag; a symbolic value other than ``##Inf``,
   ``##-Inf`` and ``##NaN``; a custom reader that reported an error, in which
   case ``error_message`` is the reader's message. With the Clojure
   extension also malformed metadata, see **edn_value_meta**\ (3), and a
   malformed namespaced map.

``EDN_ERROR_UNEXPECTED_EOF``
   The input contains no value, or ends right after a tag, a ``#`` or a
   ``#_``.

``EDN_ERROR_UNTERMINATED_COLLECTION``
   The input ends inside a collection.

``EDN_ERROR_OUT_OF_MEMORY``
   An allocation failed.

``EDN_ERROR_INVALID_NUMBER``
   A malformed number, including a number directly followed by a character
   that cannot end it, as in ``12abc``.

``EDN_ERROR_INVALID_STRING``
   An unterminated string or an escape sequence that is not supported.

``EDN_ERROR_INVALID_CHARACTER``
   A malformed character literal.

``EDN_ERROR_INVALID_DISCARD``
   ``#_`` directly followed by a closing delimiter.

``EDN_ERROR_UNMATCHED_DELIMITER``
   A closing delimiter outside any collection, or of the wrong kind for the
   collection it closes.

``EDN_ERROR_UNKNOWN_TAG``
   A tag has no reader and ``default_reader_mode`` is
   ``EDN_DEFAULT_READER_ERROR``.

``EDN_ERROR_DUPLICATE_KEY``, ``EDN_ERROR_DUPLICATE_ELEMENT``
   A map has two equal keys, or a set has two equal elements. The error
   range covers the whole collection. Equality is described in
   **edn_vector_get**\ (3).

``EDN_ERROR_MAX_DEPTH_EXCEEDED``
   The input nests deeper than ``max_depth``.

Examples
========

Read one document from a file named on the command line or from standard
input. For a configuration such as ``{:port 8080}``, this prints ``8080``.

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(int argc, char **argv)
   {
       const char *path = argc > 1 ? argv[1] : NULL;
       edn_result_t r = path ? edn_read_path(path, NULL)
                             : edn_read_file(stdin, NULL);
       if (r.error != EDN_OK) {
           edn_print_error(stderr, path ? path : "<stdin>", NULL, 0, &r);
           return 1;
       }

       int64_t port = edn_get_int_or(r.value, "port", 80);
       edn_free(r.value);
       printf("%lld\n", (long long) port);
       return 0;
   }

Report a mismatched delimiter in a configuration file.

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(void)
   {
       const char *input = "{:host \"localhost\"\n :ports [8080 8081}";
       edn_result_t r = edn_read_document(input, 0);
       if (r.error != EDN_OK) {
           edn_print_error(stderr, "config.edn", input, 0, &r);
           return 1;
       }
       edn_free(r.value);
       return 0;
   }

The program writes the following diagnostic to standard error.

.. code-block:: text

   config.edn:2:19: error: Mismatched closing delimiter in vector
   1 | {:host "localhost"
   2 |  :ports [8080 8081}
     |                   ^ expected ']'

Read every value in a buffer. ``eof_value`` marks the end of the input, and
``edn_source_position()`` tells where the next value starts:

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>
   #include <stdlib.h>

   int main(void)
   {
       const char *input = "1 [2 3] ; comment\n :four";
       edn_result_t eof = edn_read(":eof", 0);
       edn_parse_options_t opts = {0};
       opts.struct_size = sizeof(opts);
       opts.eof_value = eof.value;

       for (;;) {
           edn_result_t r = edn_read_with_options(input, 0, &opts);
           if (r.error != EDN_OK) {
               fprintf(stderr, "error: %s\n", r.error_message);
               break;
           }
           if (r.value == eof.value)
               break;

           char *text = edn_write(r.value);
           if (text != NULL)
               puts(text);
           free(text);

           size_t end;
           edn_source_position(r.value, NULL, &end);
           input += end;
           edn_free(r.value);
       }

       edn_free(eof.value);
       return 0;
   }

This prints:

.. code-block:: text

   1
   [2 3]
   :four

Read several documents with one context. Finish using each vector before
the next call to ``edn_context_read_document()``. This program prints
``2 items`` and ``3 items`` on separate lines.

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(void)
   {
       const char *docs[] = {"[1 2]", "[3 4 5]"};
       edn_context_t *ctx = edn_context_create();
       if (ctx == NULL)
           return 1;

       int status = 0;
       for (size_t i = 0; i < sizeof(docs) / sizeof(docs[0]); i++) {
           edn_result_t r = edn_context_read_document(ctx, docs[i], 0, NULL);
           if (r.error != EDN_OK) {
               fprintf(stderr, "%s\n", r.error_message);
               status = 1;
               continue;
           }
           printf("%zu items\n", edn_vector_count(r.value));
       }

       edn_context_destroy(ctx);
       return status;
   }

See also
========

**edn**\ (3), **edn_type**\ (3), **edn_reader_register**\ (3),
**edn_write**\ (3), **edn**\ (5)
