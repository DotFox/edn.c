================
 edn_vector_get
================

-------------------------------------------------
 access EDN lists, vectors, sets and maps
-------------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-22

Synopsis
========

.. code-block:: c

   #include <edn.h>

   size_t edn_list_count(const edn_value_t *value);
   edn_value_t *edn_list_get(const edn_value_t *value, size_t index);

   size_t edn_vector_count(const edn_value_t *value);
   edn_value_t *edn_vector_get(const edn_value_t *value, size_t index);

   size_t edn_set_count(const edn_value_t *value);
   edn_value_t *edn_set_get(const edn_value_t *value, size_t index);
   bool edn_set_contains(const edn_value_t *value,
                         const edn_value_t *element);

   size_t edn_map_count(const edn_value_t *value);
   edn_value_t *edn_map_get_key(const edn_value_t *value, size_t index);
   edn_value_t *edn_map_get_value(const edn_value_t *value, size_t index);
   edn_value_t *edn_map_lookup(const edn_value_t *value,
                               const edn_value_t *key);
   bool edn_map_contains_key(const edn_value_t *value,
                             const edn_value_t *key);

   edn_value_t *edn_map_get_keyword(const edn_value_t *map,
                                    const char *keyword);
   edn_value_t *edn_map_get_namespaced_keyword(const edn_value_t *map,
                                               const char *ns,
                                               const char *name);
   edn_value_t *edn_map_get_string_key(const edn_value_t *map,
                                       const char *key);

   bool edn_get_int(const edn_value_t *map, const char *keyword,
                    int64_t *out);
   bool edn_get_bool(const edn_value_t *map, const char *keyword,
                     bool *out);
   bool edn_get_double(const edn_value_t *map, const char *keyword,
                       double *out);

   int64_t edn_get_int_or(const edn_value_t *map, const char *keyword,
                          int64_t fallback);
   bool edn_get_bool_or(const edn_value_t *map, const char *keyword,
                        bool fallback);
   double edn_get_double_or(const edn_value_t *map, const char *keyword,
                            double fallback);

Description
===========

Each function works on one collection type only. Called with a value of
another type, for example ``edn_vector_count()`` with a list, it behaves as
if the collection were empty.

Returned ``edn_value_t`` pointers belong to the collection's tree. They
remain valid for the lifetime of the tree and must not be passed to
``edn_free()``.

Counting and indexing
---------------------

``edn_list_count()``, ``edn_vector_count()``, ``edn_set_count()`` and
``edn_map_count()`` return the number of elements. For a map this is the
number of key and value pairs.

``edn_list_get()``, ``edn_vector_get()`` and ``edn_set_get()`` return the
element at ``index``, counting from 0. ``edn_map_get_key()`` and
``edn_map_get_value()`` return the key and the value of the pair at
``index``. All of them take constant time, including for lists.

Sets and maps are unordered collections, and the index only serves to
iterate over them. Elements are stored in the order in which they were read.

Lookup
------

``edn_set_contains()`` tells whether a set has an element equal to
``element``. ``edn_map_lookup()`` returns the value stored under a key equal
to ``key``, and ``edn_map_contains_key()`` tells whether there is one. The
element or key may come from any value tree, for example from a separate
call to ``edn_read()``.

Three functions look up common kinds of map keys without a key value:

``edn_map_get_keyword()``
   Looks up the keyword without a namespace whose name is ``keyword``, given
   without the leading ``:``. The whole string is the name: a ``/`` in it
   does not separate a namespace.

``edn_map_get_namespaced_keyword()``
   Looks up the keyword with namespace ``ns`` and name ``name``. For example,
   ``"db"`` and ``"id"`` find ``:db/id``.

``edn_map_get_string_key()``
   Looks up the string key whose decoded contents equal ``key``.

Collections with up to 16 elements are searched linearly. Larger maps and
sets reuse the hash index built during duplicate detection when possible.
Lookups use a linear scan if the keys or set elements contain external
values or if the index cannot be allocated. ``edn_map_get_string_key()``
always uses a linear scan.

Typed keyword lookups
---------------------

Use ``edn_get_int()``, ``edn_get_bool()`` or ``edn_get_double()`` to look
up a keyword and check its value in one call. Pass the name without the
leading colon. As with ``edn_map_get_keyword()``, ``"port"`` finds ``:port``
and skips both the string key ``"port"`` and the namespaced keyword
``:server/port``.

The functions accept only ``EDN_TYPE_INT``, ``EDN_TYPE_BOOL`` and
``EDN_TYPE_FLOAT``, respectively. For example, ``edn_get_double()`` accepts
``2.0`` and rejects ``2``. To convert other numeric types, pass the result
of ``edn_map_get_keyword()`` to ``edn_number_as_double()``.

Use the checked forms for required fields. The ``_or`` forms are useful
when a missing field and a field of the wrong type should both select
the same default.

Equality
--------

Lookups, and the reader when it checks sets and maps for duplicates, compare
values as follows:

- Values of different types are not equal, with one exception: a list and a
  vector are equal if they have equal elements in the same order.
- Numbers are equal only if they have the same type: ``1``, ``1.0`` and
  ``1N`` are three different values.
- Floats compare by value, except that ``##NaN`` equals ``##NaN``. ``0.0``
  equals ``-0.0``.
- Big integers compare by sign and digits in the same radix. The sign of
  zero is ignored for both big integers and big decimals.
- Big decimals must have the same value and scale. The scale is the number
  of fractional digits minus the exponent. ``1M``, ``1.0M`` and ``1.00M``
  are distinct. ``1.20e1M``, ``1.20E+01M`` and ``12.0M`` are equal.
  These comparisons are exact even for very long exponents.
- Big ratios compare by sign, numerator and denominator without reducing
  the fraction. Digit grouping is ignored, so ``1_0/9223372036854775808``
  and ``10/9223372036854775808`` are equal.
- Ordinary strings compare by their spelling in the input. A text block
  compares as the ordinary string that ``edn_write()`` produces from its
  contents. The writer escapes double quotes and backslashes and leaves
  tabs and newlines literal. For example,
  a block containing ``a"b`` equals ``"a\"b"``. A literal tab remains distinct
  from the escape ``\t``. ``edn_map_get_string_key()`` and ``edn_string_equals()``
  compare decoded contents.
- Symbols and keywords are equal if namespace and name are equal.
- Sets are equal if they have equal elements, and maps if they have equal
  entries, in any order.
- Tagged literals are equal if tag and value are equal.
- External values are compared as described in
  **edn_external_create**\ (3).
- Metadata is ignored.

The same rules apply at every nesting depth accepted by the reader.

Return value
============

The count functions return the number of elements, or 0 if ``value`` is
``NULL`` or of another type.

Functions returning ``edn_value_t *`` return ``NULL`` if ``index`` is out of
range, no key matches, an argument is ``NULL`` or the collection is of
another type.

``edn_set_contains()`` and ``edn_map_contains_key()`` return ``true`` if a
matching element or key exists, and ``false`` otherwise.

The checked typed lookups write to ``*out`` and return ``true`` on success.
They return ``false`` without changing the output if an argument is
``NULL``, the collection is not a map, the key is absent or the value
is ``nil`` or has the wrong type.

``edn_get_int_or()``, ``edn_get_bool_or()`` and ``edn_get_double_or()``
return the stored scalar on success and ``fallback`` on failure.
Stored values of ``false``, ``0`` and ``0.0`` are preserved.

Notes
=====

For a valid map and key, ``edn_map_lookup()`` returns ``NULL`` if the key
is absent. A key with the value ``nil`` yields a non-``NULL`` value of type
``EDN_TYPE_NIL``. Because ``edn_type()`` returns ``EDN_TYPE_NIL`` for a
``NULL`` pointer as well, compare the pointer with ``NULL`` to tell the two
cases apart.

Examples
========

Read a required port and two optional settings. The stored ``false``
disables debugging and the missing timeout defaults to five seconds.

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   int main(void)
   {
       edn_result_t r = edn_read_document("{:port 8080 :debug false}", 0);
       if (r.error != EDN_OK)
           return 1;

       int64_t port;
       if (!edn_get_int(r.value, "port", &port)) {
           fputs("Expected an integer for :port\n", stderr);
           edn_free(r.value);
           return 1;
       }
       bool debug = edn_get_bool_or(r.value, "debug", true);
       double timeout = edn_get_double_or(r.value, "timeout", 5.0);
       edn_free(r.value);

       printf("port=%lld debug=%s timeout=%.1f\n", (long long) port,
              debug ? "on" : "off", timeout);
       return 0;
   }

Iterate over a map and look up different kinds of keys.

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>
   #include <stdlib.h>

   int main(void)
   {
       const char *input =
           "{:id 7 :tags #{:a :b} :db/pos (1.5 2.5) \"note\" nil}";
       edn_result_t r = edn_read(input, 0);
       if (r.error != EDN_OK)
           return 1;
       const edn_value_t *map = r.value;

       for (size_t i = 0; i < edn_map_count(map); i++) {
           char *key = edn_write(edn_map_get_key(map, i));
           char *value = edn_write(edn_map_get_value(map, i));
           if (key != NULL && value != NULL)
               printf("%s => %s\n", key, value);
           free(key);
           free(value);
       }

       edn_result_t b = edn_read(":b", 0);
       const edn_value_t *tags = edn_map_get_keyword(map, "tags");
       printf("tags has :b: %s\n",
              edn_set_contains(tags, b.value) ? "yes" : "no");
       edn_free(b.value);

       const edn_value_t *pos =
           edn_map_get_namespaced_keyword(map, "db", "pos");
       printf("pos has %zu elements\n", edn_list_count(pos));

       const edn_value_t *note = edn_map_get_string_key(map, "note");
       const edn_value_t *none = edn_map_get_keyword(map, "none");
       printf("note: %s, none: %s\n",
              edn_is_nil(note) ? "nil" : "other",
              none == NULL ? "absent" : "present");

       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   :id => 7
   :tags => #{:a :b}
   :db/pos => (1.5 2.5)
   "note" => nil
   tags has :b: yes
   pos has 2 elements
   note: nil, none: absent

To visit a nested tree, walk the keys and values of each map in pairs
and the elements of each vector by position. This example writes one
leaf per line and delegates formatting of other types to **edn_write**\ (3).

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   static void visit(const edn_value_t *value, int depth)
   {
       switch (edn_type(value)) {
       case EDN_TYPE_MAP:
           for (size_t i = 0; i < edn_map_count(value); i++) {
               visit(edn_map_get_key(value, i), depth);
               visit(edn_map_get_value(value, i), depth + 1);
           }
           break;
       case EDN_TYPE_VECTOR:
           for (size_t i = 0; i < edn_vector_count(value); i++)
               visit(edn_vector_get(value, i), depth + 1);
           break;
       default:
           printf("%*s", depth * 2, "");
           edn_write_file(value, stdout, NULL);
           putchar('\n');
       }
   }

   int main(void)
   {
       const char *input =
           "{:users [{:name \"Alice\" :age 30} {:name \"Bob\" :age 25}]"
           " :status :active}";
       edn_result_t r = edn_read_document(input, 0);
       if (r.error != EDN_OK) {
           fprintf(stderr, "%s\n", r.error_message);
           return 1;
       }
       visit(r.value, 0);
       edn_free(r.value);
       return 0;
   }

See also
========

**edn**\ (3), **edn_type**\ (3), **edn_int64_get**\ (3),
**edn_string_get**\ (3), **edn_external_create**\ (3)
