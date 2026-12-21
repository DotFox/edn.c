==========
 edn_read
==========

-----------------------------------
 read an EDN value from a buffer
-----------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-15

Synopsis
========

.. code-block:: c

   #include <edn.h>

   edn_result_t edn_read(const char *input, size_t length);
   edn_result_t edn_read_document(const char *input, size_t length);
   edn_result_t edn_read_with_options(const char *input, size_t length,
                                      const edn_parse_options_t *options);
   void edn_free(edn_value_t *value);
   bool edn_source_position(const edn_value_t *value,
                            size_t *start, size_t *end);

Description
===========

``edn_read()`` parses one EDN value from ``input`` and returns it together
with error information. ``edn_read_with_options()`` does the same with
non-default settings; passing ``NULL`` for ``options`` is equivalent to
``edn_read()``.

``input``
   The text to parse, encoded as UTF-8. The reader does not copy it, and
   values keep pointing into it: it must stay valid and unmodified until the
   result is freed.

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

edn_free()
----------

Frees a value returned by the reader together with everything it contains.
``value`` may be ``NULL``.

All values of one parse share one allocation, so freeing any of them
releases the whole tree. Call ``edn_free()`` exactly once per successful
parse, on ``result.value``, and never on a value obtained from an accessor.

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

``edn_read()`` and ``edn_read_with_options()`` return an ``edn_result_t`` as
described above.

``edn_source_position()`` returns ``true``, or ``false`` if ``value`` is
``NULL``.

Errors
======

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

Report a syntax error with its position:

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(void)
   {
       const char *input = "{:a 1\n :b [2 3}";
       edn_result_t r = edn_read(input, 0);
       if (r.error != EDN_OK) {
           printf("line %zu, column %zu: %s\n", r.error_start.line,
                  r.error_start.column, r.error_message);
           printf("bytes %zu to %zu\n", r.error_start.offset,
                  r.error_end.offset);
           return 1;
       }
       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   line 2, column 5: Mismatched closing delimiter in vector
   bytes 10 to 15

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

See also
========

**edn**\ (3), **edn_type**\ (3), **edn_reader_register**\ (3),
**edn_write**\ (3), **edn**\ (5)
