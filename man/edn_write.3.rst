===========
 edn_write
===========

--------------------------------------
 serialize an EDN value tree to text
--------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-15

Synopsis
========

.. code-block:: c

   #include <edn.h>

   char *edn_write(const edn_value_t *value);
   char *edn_write_string(const edn_value_t *value,
                          const edn_write_options_t *options,
                          size_t *out_len);
   size_t edn_write_buffer(const edn_value_t *value, char *buf, size_t cap,
                           const edn_write_options_t *options);
   int edn_write_file(const edn_value_t *value, FILE *fp,
                      const edn_write_options_t *options);

   typedef int (*edn_writer_callback_fn)(const char *buf, size_t len,
                                         void *ctx);
   int edn_write_stream(const edn_value_t *value,
                        edn_writer_callback_fn cb, void *ctx,
                        const edn_write_options_t *options);

   edn_writer_registry_t *edn_writer_registry_create(void);
   void edn_writer_registry_destroy(edn_writer_registry_t *registry);

Description
===========

These functions write ``value`` and everything it contains as EDN text.
They differ in where the text goes. In all of them ``options`` may be
``NULL`` for the defaults, and a ``NULL`` ``value`` is written as ``nil``.

``edn_write_string()``
   Returns the text as a newly allocated, NUL-terminated string, which the
   caller releases with ``free()``. If ``out_len`` is not ``NULL`` it
   receives the length of the text, not counting the terminator.

``edn_write()``
   Is ``edn_write_string()`` with default options and no ``out_len``.

``edn_write_buffer()``
   Writes into the caller's buffer ``buf`` of ``cap`` bytes, in the manner
   of ``snprintf()``: at most ``cap - 1`` bytes of text are stored, followed
   by a NUL byte, and the return value is the length of the complete text.
   A return value of ``cap`` or more means that the text was truncated. If
   ``cap`` is 0 nothing is stored and ``buf`` may be ``NULL``, which serves
   to measure the text.

``edn_write_file()``
   Writes the text to the stream ``fp``. It does not flush the stream.

``edn_write_stream()``
   Passes the text piece by piece to the callback ``cb``, along with
   ``ctx``. The callback receives ``len`` bytes at ``buf``, which are not
   NUL-terminated, and returns 0 to continue. Any other return value stops
   the writer; the callback is then not called again.

Options
-------

.. code-block:: c

   typedef struct {
       size_t struct_size;
       size_t indent;
       bool sort_unordered;
       bool emit_metadata;
       bool escape_unicode;
       bool newline_at_end;
       edn_writer_registry_t *writer_registry;
   } edn_write_options_t;

Initialize the structure to zero, set ``struct_size`` and then the fields
that should differ from the defaults.

``struct_size``
   Must be ``sizeof(edn_write_options_t)``. A smaller value other than zero
   is rejected. If the field is left at zero the whole structure is ignored
   and the defaults are used.

``indent``
   If non-zero, break collections over several lines as described under
   `Output format`_. Only zero and non-zero are distinguished; the number is
   not used as a width.

``sort_unordered``
   Write the entries of maps sorted by key and the elements of sets sorted,
   so that equal values always produce the same text. The order is that of
   the bytes of the written keys and elements. Without this option entries
   and elements are written in the order in which they are stored, which
   for parsed values is the order of the input.

``emit_metadata``
   Write metadata in front of the values that have it, see
   **edn_value_meta**\ (3). By default metadata is left out. The option
   requires a library built with the Clojure extension; otherwise writing
   fails with ``EDN_ERROR_UNSUPPORTED_TYPE``.

``escape_unicode``
   In strings, write each non-ASCII character up to U+FFFF as a ``\uXXXX``
   escape. Characters above U+FFFF are still written as UTF-8. Symbols,
   keywords and character literals are not affected. Such strings can only
   be read back by a library built with the Clojure extension.

``newline_at_end``
   Write a line feed after the value.

``writer_registry``
   Reserved; it is not used. ``edn_writer_registry_create()`` and
   ``edn_writer_registry_destroy()`` create and free the object this field
   points to, but a registry has no effect on the output yet.

Output format
-------------

By default the text is compact: the elements of a collection are separated
by one space, and the entries of a map by a comma and a space.

.. code-block:: text

   {:a [1 2], :b 3}

With ``indent``, the first element of a collection stays on the line of the
opening delimiter and every further element starts a new line, aligned with
the first. A map has one entry per line and no commas. Collections with
fewer than two elements stay on one line.

.. code-block:: text

   {:a [1
        2]
    :b 3}

Values are written as follows:

- Integers in decimal. Big integers with the ``N`` suffix and big decimals
  with the ``M`` suffix, with their digits as they were read. With the
  Clojure extension a big integer keeps the hexadecimal, octal or radix
  notation it was read in.
- Floats with the shortest digits that read back as the same value, always
  with a decimal point or an exponent: ``1.0``, ``0.1``, ``1E21``,
  ``1.5E-7``. The special values are ``##Inf``, ``##-Inf`` and ``##NaN``.
- Characters as ``\newline``, ``\return``, ``\space`` and ``\tab``, as the
  character itself for other printable ASCII characters, and as ``\uXXXX``
  for everything else. With the Clojure extension ``\formfeed`` and
  ``\backspace`` are written by name as well.
- Strings, symbols, keywords and tags with the bytes they had in the input.
  Escape sequences in strings are preserved as written, not decoded and
  encoded again. A string that was read from a text block is written as an
  ordinary string, with ``"`` and ``\`` escaped.
- Maps that were read from namespaced map syntax as ordinary maps with full
  keys.

Return value
============

``edn_write()`` and ``edn_write_string()`` return the text, or ``NULL`` on
failure, in which case ``*out_len`` is set to 0. The error code is not
available.

``edn_write_buffer()`` returns the length of the complete text, not counting
the terminator, or ``(size_t) -1`` on failure. After a failure the contents
of ``buf`` are unspecified and may lack a terminator.

``edn_write_file()`` and ``edn_write_stream()`` return 0 on success and a
negative number on failure: the negated error code, for example
``-EDN_ERROR_UNSUPPORTED_TYPE``. If the callback of ``edn_write_stream()``
returns a negative number, that number is returned unchanged; if it returns
a positive number ``n``, ``-n`` is returned. Text written before a failure
is not taken back.

``edn_writer_registry_create()`` returns the registry, or ``NULL`` if memory
cannot be allocated.

Errors
======

``EDN_ERROR_INVALID_ARGUMENT``
   ``cb`` or ``fp`` is ``NULL``, ``buf`` is ``NULL`` while ``cap`` is not 0,
   or ``struct_size`` is neither zero nor at least the size of the
   structure.

``EDN_ERROR_UNSUPPORTED_TYPE``
   The tree contains an external value; ``emit_metadata`` is set in a
   library built without the Clojure extension; or the tree contains a
   character above U+FFFF in a library built without the experimental
   extension.

``EDN_ERROR_INVALID_STRING``
   ``escape_unicode`` is set and a string is not valid UTF-8.

``EDN_ERROR_IO_FAILURE``
   ``edn_write_file()`` could not write to the stream.

``EDN_ERROR_OUT_OF_MEMORY``
   An allocation failed.

Notes
=====

Metadata is lost unless ``emit_metadata`` is set, and external values cannot
be written at all.

The writer does not limit the nesting depth.

Examples
========

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>
   #include <stdlib.h>

   static int to_stdout(const char *buf, size_t len, void *ctx)
   {
       (void) ctx;
       return fwrite(buf, 1, len, stdout) == len ? 0 : -1;
   }

   int main(void)
   {
       edn_result_t r = edn_read("{:b [1 2] :a #{3}}", 0);
       if (r.error != EDN_OK)
           return 1;

       /* Compact, into an allocated string. */
       char *text = edn_write(r.value);
       if (text != NULL)
           puts(text);
       free(text);

       /* Sorted and indented. */
       edn_write_options_t opts = {0};
       opts.struct_size = sizeof(opts);
       opts.indent = 1;
       opts.sort_unordered = true;
       text = edn_write_string(r.value, &opts, NULL);
       if (text != NULL)
           puts(text);
       free(text);

       /* Into a buffer of exactly the right size. */
       size_t len = edn_write_buffer(r.value, NULL, 0, NULL);
       if (len != (size_t) -1) {
           char *buf = malloc(len + 1);
           if (buf != NULL) {
               edn_write_buffer(r.value, buf, len + 1, NULL);
               printf("%zu bytes: %s\n", len, buf);
           }
           free(buf);
       }

       /* Through a callback. */
       opts.indent = 0;
       opts.newline_at_end = true;
       if (edn_write_stream(r.value, to_stdout, NULL, &opts) != 0)
           return 1;

       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   {:b [1 2], :a #{3}}
   {:a #{3}
    :b [1
        2]}
   19 bytes: {:b [1 2], :a #{3}}
   {:a #{3}, :b [1 2]}

See also
========

**edn**\ (3), **edn_read**\ (3), **edn_emitter_create**\ (3),
**edn_value_meta**\ (3)
