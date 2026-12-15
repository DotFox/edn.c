================
 edn_string_get
================

--------------------------------------------------------
 get strings, characters, symbols and keywords from EDN
--------------------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-14

Synopsis
========

.. code-block:: c

   #include <edn.h>

   const char *edn_string_get(const edn_value_t *value, size_t *length);
   bool edn_string_equals(const edn_value_t *value, const char *str);

   bool edn_character_get(const edn_value_t *value, uint32_t *out);

   bool edn_symbol_get(const edn_value_t *value,
                       const char **ns, size_t *ns_length,
                       const char **name, size_t *name_length);
   bool edn_keyword_get(const edn_value_t *value,
                        const char **ns, size_t *ns_length,
                        const char **name, size_t *name_length);

Description
===========

Strings
-------

``edn_string_get()`` returns the contents of an ``EDN_TYPE_STRING`` with all
escape sequences decoded, and stores the length in bytes in ``*length`` if
``length`` is not ``NULL``. The returned string is NUL-terminated.

The string is decoded from the input buffer on the first call and kept in the
value tree, so later calls return the same pointer. The pointer is valid
until the tree is freed with ``edn_free()``.

The length is needed for strings that contain a NUL byte, which can come from
the input itself or, with the Clojure extension, from an escape such as
``\u0000``. The reader does not check that strings are valid UTF-8.

``edn_string_equals()`` compares the decoded contents of an
``EDN_TYPE_STRING`` with the NUL-terminated string ``str``.

Characters
----------

``edn_character_get()`` stores the Unicode code point of an
``EDN_TYPE_CHARACTER`` in ``*out``.

Symbols and keywords
--------------------

``edn_symbol_get()`` and ``edn_keyword_get()`` return the two parts of an
``EDN_TYPE_SYMBOL`` or ``EDN_TYPE_KEYWORD``: the namespace before the first
``/`` and the name after it.

``ns``, ``ns_length``
   Receive the namespace and its length. For a symbol or keyword without a
   namespace they are set to ``NULL`` and 0. Either may be ``NULL``.

``name``, ``name_length``
   Receive the name and its length. ``name`` is required. ``name_length``
   may be ``NULL``, but the name cannot be used safely without it.

The leading ``:`` of a keyword is not part of its namespace or name:
``:db/id`` has the namespace ``db`` and the name ``id``. Only the first ``/``
separates, so ``a/b/c`` has the namespace ``a`` and the name ``b/c``. The
symbol ``/`` has no namespace and the name ``/``.

The returned strings are **not** NUL-terminated. They point into the input
buffer that was given to the reader, where the name is followed by the rest
of the input. Always use the lengths. The buffer must still be valid, and the
pointers become invalid when the value is freed.

Return value
============

``edn_string_get()`` returns the string. If ``value`` is ``NULL`` or not a
string it returns ``NULL`` and sets ``*length`` to 0. It also returns
``NULL`` if memory for the decoded string cannot be allocated.

``edn_string_equals()`` returns ``true`` if the contents are equal. It
returns ``false`` if they differ, if ``value`` is ``NULL`` or not a string,
or if ``str`` is ``NULL``.

``edn_character_get()``, ``edn_symbol_get()`` and ``edn_keyword_get()``
return ``true`` on success. They return ``false`` and store nothing if
``value`` is ``NULL`` or does not have the required type, or if ``out`` or
``name`` is ``NULL``.

Examples
========

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(void)
   {
       const char *input =
           "{:user/name \"Ada \\\"Countess\\\" Lovelace\" :initial \\A}";
       edn_result_t r = edn_read(input, 0);
       if (r.error != EDN_OK)
           return 1;

       const edn_value_t *key = edn_map_get_key(r.value, 0);
       const char *ns, *name;
       size_t ns_len, name_len;
       if (edn_keyword_get(key, &ns, &ns_len, &name, &name_len))
           printf("namespace '%.*s', name '%.*s'\n", (int) ns_len, ns,
                  (int) name_len, name);

       size_t len;
       const char *s = edn_string_get(edn_map_get_value(r.value, 0), &len);
       if (s != NULL)
           printf("%zu bytes: %s\n", len, s);

       uint32_t c;
       if (edn_character_get(edn_map_get_keyword(r.value, "initial"), &c))
           printf("U+%04X\n", (unsigned) c);

       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   namespace 'user', name 'name'
   23 bytes: Ada "Countess" Lovelace
   U+0041

See also
========

**edn**\ (3), **edn_type**\ (3), **edn_vector_get**\ (3), **edn**\ (5)
