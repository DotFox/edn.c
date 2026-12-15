================
 edn_value_meta
================

------------------------------------
 get the metadata of an EDN value
------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-15

Synopsis
========

.. code-block:: c

   #include <edn.h>

   /* Only with the Clojure extension: */
   edn_value_t *edn_value_meta(const edn_value_t *value);
   bool edn_value_has_meta(const edn_value_t *value);

Description
===========

These functions are only available when the library was built with the
Clojure extension, see **edn**\ (3). Without it the reader does not treat
``^`` specially.

Metadata is a map attached to a value with the ``^`` prefix, as in
``^{:doc "origin"} [0 0]``. It does not change the value: the type is that
of the value itself, and metadata is ignored when values are compared.

``edn_value_meta()`` returns the metadata map of ``value``. The map belongs
to the same value tree as ``value`` and must not be freed separately.

``edn_value_has_meta()`` tells whether ``value`` has metadata.

Metadata forms
--------------

The form after ``^`` is turned into a map:

``^{:a 1} value``
   A map is used as it is.

``^:key value``
   A keyword becomes ``{:key true}``.

``^Sym value``, ``^"str" value``
   A symbol or a string becomes ``{:tag Sym}`` or ``{:tag "str"}``.

``^[a b] value``
   A vector becomes ``{:param-tags [a b]}``.

Any other form is an error.

Several metadata forms in front of one value are merged into one map. When
two of them set the same key, the leftmost one wins:
``^{:a 1} ^{:a 2 :b 3} [0]`` has the metadata ``{:a 1, :b 3}``.

Metadata can be attached to lists, vectors, maps, sets, tagged literals and
symbols. Attaching it to any other value is an error.

Return value
============

``edn_value_meta()`` returns the metadata map, or ``NULL`` if ``value`` has
no metadata or is ``NULL``.

``edn_value_has_meta()`` returns ``true`` if ``value`` has metadata, and
``false`` otherwise.

Errors
======

The reader fails with ``EDN_ERROR_INVALID_SYNTAX`` if the form after ``^``
is not a map, keyword, symbol, string or vector, or if the value that
follows it cannot carry metadata. It also fails if a closing delimiter
comes where the form or the value is expected, as in ``[^:private]``.

Notes
=====

The writer leaves metadata out unless the ``emit_metadata`` option is set,
see **edn_write**\ (3).

Examples
========

This program needs a library built with the Clojure extension:

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>
   #include <stdlib.h>

   int main(void)
   {
       edn_result_t r = edn_read("^:private ^{:doc \"origin\"} [0 0]", 0);
       if (r.error != EDN_OK)
           return 1;

       if (edn_value_has_meta(r.value)) {
           const edn_value_t *meta = edn_value_meta(r.value);
           const char *doc =
               edn_string_get(edn_map_get_keyword(meta, "doc"), NULL);
           char *text = edn_write(meta);
           if (doc != NULL && text != NULL)
               printf("doc: %s\nmetadata: %s\n", doc, text);
           free(text);
       }

       edn_write_options_t opts = {0};
       opts.struct_size = sizeof(opts);
       opts.emit_metadata = true;
       char *text = edn_write_string(r.value, &opts, NULL);
       if (text != NULL)
           puts(text);
       free(text);

       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   doc: origin
   metadata: {:private true, :doc "origin"}
   ^{:private true, :doc "origin"} [0 0]

See also
========

**edn**\ (3), **edn_write**\ (3), **edn_emitter_create**\ (3), **edn**\ (5)
