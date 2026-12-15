====================
 edn_emitter_create
====================

------------------------------------------------
 write EDN text from a sequence of calls
------------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-15

Synopsis
========

.. code-block:: c

   #include <edn.h>

   edn_emitter_t *edn_emitter_create(edn_writer_callback_fn cb, void *ctx,
                                     const edn_write_options_t *options);
   int edn_emitter_finish(edn_emitter_t *emitter);
   void edn_emitter_destroy(edn_emitter_t *emitter);

   int edn_emit_nil(edn_emitter_t *emitter);
   int edn_emit_bool(edn_emitter_t *emitter, bool value);
   int edn_emit_int(edn_emitter_t *emitter, int64_t value);
   int edn_emit_double(edn_emitter_t *emitter, double value);
   int edn_emit_string(edn_emitter_t *emitter, const char *s, size_t len);
   int edn_emit_character(edn_emitter_t *emitter, uint32_t codepoint);

   int edn_emit_keyword(edn_emitter_t *emitter, const char *name);
   int edn_emit_keyword_ns(edn_emitter_t *emitter, const char *ns,
                           const char *name);
   int edn_emit_symbol(edn_emitter_t *emitter, const char *name);
   int edn_emit_symbol_ns(edn_emitter_t *emitter, const char *ns,
                          const char *name);

   int edn_emit_begin_list(edn_emitter_t *emitter);
   int edn_emit_end_list(edn_emitter_t *emitter);
   int edn_emit_begin_vector(edn_emitter_t *emitter);
   int edn_emit_end_vector(edn_emitter_t *emitter);
   int edn_emit_begin_set(edn_emitter_t *emitter);
   int edn_emit_end_set(edn_emitter_t *emitter);
   int edn_emit_begin_map(edn_emitter_t *emitter);
   int edn_emit_end_map(edn_emitter_t *emitter);

   int edn_emit_tag(edn_emitter_t *emitter, const char *tag);
   int edn_emit_value(edn_emitter_t *emitter, const edn_value_t *value);

   /* Only with the Clojure extension: */
   int edn_emit_bigint(edn_emitter_t *emitter, const char *digits,
                       int radix);
   int edn_emit_bigratio(edn_emitter_t *emitter, const char *numerator,
                         const char *denominator);
   int edn_emit_bigdecimal(edn_emitter_t *emitter, const char *digits);
   int edn_emit_meta(edn_emitter_t *emitter);

Description
===========

An emitter writes one EDN value without a value tree: the program calls one
function per scalar and a pair of functions around the elements of each
collection, and the emitter produces the text, including separators and
indentation. The text has the format described in **edn_write**\ (3).

``edn_emitter_create()``
   Returns a new emitter that passes its output to the callback ``cb``
   along with ``ctx``. The callback is the one used by
   ``edn_write_stream()``, see **edn_write**\ (3); it is called as text
   becomes available, several times per value. ``options`` may be ``NULL``
   for the defaults. It is copied, and takes the same fields as for the
   writer with two differences: ``sort_unordered`` cannot be used, and
   ``writer_registry`` must be ``NULL``.

``edn_emitter_finish()``
   Checks that the output is complete: exactly one value has been emitted
   at the top level, every collection has been closed, and no tag or
   metadata is waiting for its value. It writes the final line feed if
   ``newline_at_end`` is set. After a successful call nothing more can be
   emitted.

``edn_emitter_destroy()``
   Frees the emitter. ``emitter`` may be ``NULL``. It writes nothing, and
   may be called whether or not the emitter was finished.

Scalars
-------

``edn_emit_nil()``, ``edn_emit_bool()``, ``edn_emit_int()`` and
``edn_emit_double()`` emit ``nil``, a boolean, an integer and a float.

``edn_emit_string()``
   Emits the ``len`` bytes at ``s`` as a string. If ``len`` is
   ``(size_t) -1`` the string is NUL-terminated and its length is taken
   with ``strlen()``. ``s`` holds the contents of the string, not EDN
   source: the emitter adds the quotes and escapes ``"`` and ``\``. All
   other bytes, including line feeds and tabs, are written as they are, or
   as ``\uXXXX`` under the ``escape_unicode`` option. The contents must be
   valid UTF-8.

``edn_emit_character()``
   Emits a character literal for a Unicode code point. Surrogates and
   values above U+10FFFF are rejected. Code points above U+FFFF can only be
   emitted by a library built with the experimental extension.

``edn_emit_keyword()``, ``edn_emit_symbol()``
   Emit a keyword or a symbol without a namespace. ``name`` is given
   without the leading ``:`` of a keyword.

``edn_emit_keyword_ns()``, ``edn_emit_symbol_ns()``
   Emit a keyword or a symbol with the namespace ``ns``.

Names and namespaces are checked. They must not be empty and must not
contain ``/``, ``::``, whitespace, commas or any of the characters
``" ( ) [ ] { } ; \ @ ` ~``. A symbol name and any namespace must also
not start with ``:``, ``#`` or a digit, nor with ``+`` or ``-`` followed by
a digit. As an exception the name ``/`` is accepted for a symbol and for a
namespaced symbol or keyword, giving ``/``, ``ns//`` and ``:ns//``. A
symbol without a namespace cannot be named ``nil``, ``true`` or ``false``,
because it would read back as ``nil`` or a boolean; with a namespace, and
for keywords, these names are accepted.

Big numbers
-----------

These functions are only available with the Clojure extension.

``edn_emit_bigint()``
   Emits a big integer from its digits in base ``radix``, which must be
   between 2 and 36. ``digits`` may start with ``-`` or ``+`` and must
   otherwise consist of digits valid in that base. Base 10 is written as
   ``123N``, base 16 as ``0xffN``, base 8 as ``017N`` and any other base in
   the form ``2r101``.

``edn_emit_bigratio()``
   Emits a ratio. ``numerator`` may start with ``-`` or ``+``;
   ``denominator`` consists of decimal digits only, and must not be zero
   or start with a zero.

``edn_emit_bigdecimal()``
   Emits a big decimal with the ``M`` suffix. ``digits`` is a decimal
   number with an optional sign, an optional fraction and an optional
   exponent, such as ``-3.14`` or ``1e10``.

Collections
-----------

A collection is emitted by calling its begin function, emitting its
elements, and calling its end function. The pairs are
``edn_emit_begin_list()`` and ``edn_emit_end_list()``,
``edn_emit_begin_vector()`` and ``edn_emit_end_vector()``,
``edn_emit_begin_set()`` and ``edn_emit_end_set()``, and
``edn_emit_begin_map()`` and ``edn_emit_end_map()``.

Inside a map the values emitted are taken alternately as keys and values,
and the map must be ended after a value.

The emitter does not check for duplicate map keys or set elements. Output
with duplicates cannot be read back with ``edn_read()``.

Collections can be nested up to 1024 levels deep.

Tags and metadata
-----------------

``edn_emit_tag()``
   Makes the next emitted value a tagged literal with the given ``tag``,
   which is given without the ``#`` and is copied. Nothing is written
   until that value is emitted. Calling it more than once before the value
   nests the tags in call order, as in ``#a #b 1``. The tag must start with
   a letter and follow the rules for symbols, including the one about
   ``nil``, ``true`` and ``false``; it may have a namespace.

``edn_emit_meta()``
   Is only available with the Clojure extension and requires the
   ``emit_metadata`` option. It declares that the next emitted value is
   metadata for the value emitted after it. The metadata value must be a
   keyword, a symbol, a map or a vector, and is written as given after a
   ``^``. For example ``edn_emit_meta()``, ``edn_emit_keyword()`` with
   ``"private"`` and ``edn_emit_symbol()`` with ``"x"`` produce
   ``^:private x``.

Embedding values
----------------

``edn_emit_value()`` emits a whole value tree, for example one returned by
``edn_read()``, as a single value at the current position. A ``NULL``
``value`` is emitted as ``nil``.

Return value
============

``edn_emitter_create()`` returns the emitter. It returns ``NULL`` if ``cb``
is ``NULL``, if ``options`` is invalid as described in **edn_write**\ (3),
sets ``sort_unordered`` or ``writer_registry``, or sets ``emit_metadata``
in a library built without the Clojure extension, or if memory cannot be
allocated.

All other functions except ``edn_emitter_destroy()`` return 0 on success
and a negative number on failure: the negated error code, for example
``-EDN_ERROR_INVALID_STATE``.

Errors
======

``EDN_ERROR_INVALID_ARGUMENT``
   ``emitter`` or a string argument is ``NULL``, or an argument fails the
   checks described above. Nothing is written.

``EDN_ERROR_INVALID_STATE``
   The call is not allowed at this point: an end function that does not
   match the open collection, the end of a map after a key, a second value
   at the top level, an end function right after ``edn_emit_tag()``, a
   metadata value of the wrong type, ``edn_emit_meta()`` without the
   ``emit_metadata`` option, or any call after a successful
   ``edn_emitter_finish()``. ``edn_emitter_finish()`` returns this code if
   the output is not complete.

``EDN_ERROR_MAX_DEPTH_EXCEEDED``
   Collections are nested more than 1024 levels deep.

``EDN_ERROR_UNSUPPORTED_TYPE``
   ``edn_emit_value()`` was given a tree that contains an external value,
   or ``edn_emit_character()`` a code point above U+FFFF in a library built
   without the experimental extension.

``EDN_ERROR_OUT_OF_MEMORY``
   An allocation failed.

If the callback returns a number other than 0, the function that caused the
call fails. It returns that number if it is negative, and ``-n`` if the
callback returned a positive ``n``.

After ``EDN_ERROR_INVALID_ARGUMENT``, and after an unsuccessful
``edn_emitter_finish()``, the emitter can still be used. A program should
treat every other failure, including a failure of the callback, as final:
the emitter usually becomes unusable, and all further calls then return
``-EDN_ERROR_INVALID_STATE``. Part of the output may already have been
passed to the callback. The emitter must still be destroyed.

Examples
========

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   static int to_stdout(const char *buf, size_t len, void *ctx)
   {
       (void) ctx;
       return fwrite(buf, 1, len, stdout) == len ? 0 : -1;
   }

   int main(void)
   {
       edn_write_options_t opts = {0};
       opts.struct_size = sizeof(opts);
       opts.newline_at_end = true;

       edn_emitter_t *e = edn_emitter_create(to_stdout, NULL, &opts);
       if (e == NULL)
           return 1;

       int rc = edn_emit_begin_map(e);
       if (rc == 0) rc = edn_emit_keyword(e, "name");
       if (rc == 0) rc = edn_emit_string(e, "say \"hi\"", (size_t) -1);
       if (rc == 0) rc = edn_emit_keyword_ns(e, "geo", "pos");
       if (rc == 0) rc = edn_emit_begin_vector(e);
       if (rc == 0) rc = edn_emit_double(e, 1.5);
       if (rc == 0) rc = edn_emit_int(e, -2);
       if (rc == 0) rc = edn_emit_end_vector(e);
       if (rc == 0) rc = edn_emit_keyword(e, "since");
       if (rc == 0) rc = edn_emit_tag(e, "inst");
       if (rc == 0) rc = edn_emit_string(e, "2024-01-01", (size_t) -1);
       if (rc == 0) rc = edn_emit_end_map(e);
       if (rc == 0) rc = edn_emitter_finish(e);

       edn_emitter_destroy(e);
       if (rc != 0) {
           fprintf(stderr, "emit failed: %d\n", rc);
           return 1;
       }
       return 0;
   }

This prints:

.. code-block:: text

   {:name "say \"hi\"", :geo/pos [1.5 -2], :since #inst "2024-01-01"}

See also
========

**edn**\ (3), **edn_write**\ (3), **edn_value_meta**\ (3)
