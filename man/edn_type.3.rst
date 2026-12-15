==========
 edn_type
==========

----------------------------------------
 type of an EDN value, type predicates
----------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-14

Synopsis
========

.. code-block:: c

   #include <edn.h>

   edn_type_t edn_type(const edn_value_t *value);

   bool edn_is_nil(const edn_value_t *value);
   bool edn_is_string(const edn_value_t *value);
   bool edn_is_number(const edn_value_t *value);
   bool edn_is_integer(const edn_value_t *value);
   bool edn_is_collection(const edn_value_t *value);

   bool edn_bool_get(const edn_value_t *value, bool *out);

Description
===========

``edn_type()`` returns the type of ``value``, one of:

``EDN_TYPE_NIL``
   ``nil``.

``EDN_TYPE_BOOL``
   ``true`` or ``false``. Read it with ``edn_bool_get()``.

``EDN_TYPE_INT``
   An integer that fits in ``int64_t``. See **edn_int64_get**\ (3) for this
   and the other number types.

``EDN_TYPE_BIGINT``
   An integer outside the ``int64_t`` range, or any integer written with the
   ``N`` suffix.

``EDN_TYPE_FLOAT``
   A floating point number, held as a ``double``. This includes ``##Inf``,
   ``##-Inf`` and ``##NaN``.

``EDN_TYPE_BIGDEC``
   A decimal number written with the ``M`` suffix.

``EDN_TYPE_RATIO``
   A ratio of two integers that fit in ``int64_t``. Only with the Clojure
   extension.

``EDN_TYPE_BIGRATIO``
   A ratio whose numerator or denominator does not fit in ``int64_t``. Only
   with the Clojure extension.

``EDN_TYPE_CHARACTER``
   A character literal. See **edn_string_get**\ (3) for this and the next
   three types.

``EDN_TYPE_STRING``
   A string.

``EDN_TYPE_SYMBOL``
   A symbol.

``EDN_TYPE_KEYWORD``
   A keyword.

``EDN_TYPE_LIST``, ``EDN_TYPE_VECTOR``, ``EDN_TYPE_MAP``, ``EDN_TYPE_SET``
   Collections. See **edn_vector_get**\ (3).

``EDN_TYPE_TAGGED``
   A tagged literal that no custom reader has handled. See
   **edn_reader_register**\ (3).

``EDN_TYPE_EXTERNAL``
   A value created by a custom reader to hold C data. See
   **edn_external_create**\ (3).

``EDN_TYPE_RATIO`` and ``EDN_TYPE_BIGRATIO`` are only declared when the
library was built with the Clojure extension, and their presence changes the
numeric values of the enumerators after them. Do not store or exchange the
numeric values.

The predicates test for groups of types:

``edn_is_nil()``
   ``EDN_TYPE_NIL``.

``edn_is_string()``
   ``EDN_TYPE_STRING``.

``edn_is_number()``
   ``EDN_TYPE_INT``, ``EDN_TYPE_BIGINT``, ``EDN_TYPE_FLOAT``,
   ``EDN_TYPE_BIGDEC`` or ``EDN_TYPE_RATIO``. ``EDN_TYPE_BIGRATIO`` is not
   included.

``edn_is_integer()``
   ``EDN_TYPE_INT`` or ``EDN_TYPE_BIGINT``.

``edn_is_collection()``
   ``EDN_TYPE_LIST``, ``EDN_TYPE_VECTOR``, ``EDN_TYPE_MAP`` or
   ``EDN_TYPE_SET``.

``edn_bool_get()`` stores the value of a boolean in ``*out``.

Return value
============

``edn_type()`` returns the type. For a ``NULL`` pointer it returns
``EDN_TYPE_NIL``.

The predicates return ``true`` if the value has one of the listed types, and
``false`` otherwise, including for a ``NULL`` pointer.

``edn_bool_get()`` returns ``true`` on success. It returns ``false`` and
leaves ``*out`` unchanged if ``value`` is ``NULL`` or not a boolean, or if
``out`` is ``NULL``.

Notes
=====

Accessors such as ``edn_map_lookup()`` and ``edn_vector_get()`` return
``NULL`` when there is no such element. ``edn_type()`` cannot tell that case
from an element that is ``nil``, because it returns ``EDN_TYPE_NIL`` for
both. Test the pointer, or use ``edn_is_nil()``, which is ``false`` for
``NULL``.

Examples
========

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   static const char *describe(const edn_value_t *value)
   {
       if (value == NULL)
           return "missing";
       switch (edn_type(value)) {
       case EDN_TYPE_NIL:
           return "nil";
       case EDN_TYPE_BOOL:
           return "boolean";
       case EDN_TYPE_STRING:
           return "string";
       case EDN_TYPE_KEYWORD:
           return "keyword";
       default:
           if (edn_is_number(value))
               return "number";
           if (edn_is_collection(value))
               return "collection";
           return "something else";
       }
   }

   int main(void)
   {
       edn_result_t r = edn_read("[nil true 42 1.5 \"s\" :k [1] sym]", 0);
       if (r.error != EDN_OK)
           return 1;
       for (size_t i = 0; i <= edn_vector_count(r.value); i++)
           printf("%zu: %s\n", i, describe(edn_vector_get(r.value, i)));
       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   0: nil
   1: boolean
   2: number
   3: number
   4: string
   5: keyword
   6: collection
   7: something else
   8: missing

See also
========

**edn**\ (3), **edn_read**\ (3), **edn_int64_get**\ (3),
**edn_string_get**\ (3), **edn_vector_get**\ (3)
