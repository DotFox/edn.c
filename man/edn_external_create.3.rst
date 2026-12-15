=====================
 edn_external_create
=====================

-----------------------------------------
 EDN values that hold application data
-----------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-14

Synopsis
========

.. code-block:: c

   #include <edn.h>

   void *edn_arena_alloc(edn_arena_t *arena, size_t size);
   edn_value_t *edn_external_create(edn_arena_t *arena, void *data,
                                    uint32_t type_id);

   bool edn_external_get(const edn_value_t *value, void **data,
                         uint32_t *type_id);
   bool edn_external_is_type(const edn_value_t *value, uint32_t type_id);

   typedef bool (*edn_external_equal_fn)(const void *a, const void *b);
   typedef uint64_t (*edn_external_hash_fn)(const void *data);

   bool edn_external_register_type(uint32_t type_id,
                                   edn_external_equal_fn equal_fn,
                                   edn_external_hash_fn hash_fn);
   void edn_external_unregister_type(uint32_t type_id);

Description
===========

An external value, of type ``EDN_TYPE_EXTERNAL``, carries a pointer to
application data and a number that identifies the kind of data. External
values are created by custom reader functions, see
**edn_reader_register**\ (3), to turn a tagged literal into a C structure.

Creating
--------

``edn_arena_alloc()`` and ``edn_external_create()`` need the ``arena`` that
a reader function receives as an argument. There is no other way to obtain
one, so both can only be called from a reader function.

``edn_arena_alloc()``
   Allocates ``size`` bytes that are freed together with the value tree. The
   memory is not initialized. Sizes are rounded up to a multiple of 8, and
   on 64-bit systems the memory is aligned to 8 bytes, which is not enough
   for types that need a larger alignment such as ``long double``.

``edn_external_create()``
   Returns a new external value holding ``data`` and ``type_id``. The
   pointer is stored as it is: the data is not copied, and the library never
   frees it. Data allocated with ``edn_arena_alloc()`` is released with the
   tree; data obtained elsewhere remains the responsibility of the
   application. ``type_id`` is chosen by the application, and no value is
   reserved.

Reading
-------

``edn_external_get()``
   Stores the data pointer in ``*data`` and the type identifier in
   ``*type_id``. Either pointer may be ``NULL``.

``edn_external_is_type()``
   Tells whether ``value`` is an external value with the given ``type_id``.

Equality
--------

External values can be elements of sets and keys of maps, where they have to
be compared with each other, see **edn_vector_get**\ (3). Two external
values with different type identifiers are never equal. Two with the same
identifier are equal if their data pointers are the same, unless the
application has registered a comparison for that identifier:

``edn_external_register_type()``
   Registers ``equal_fn`` to compare the data of two external values of type
   ``type_id``, and optionally ``hash_fn`` to hash such data. ``hash_fn``
   may be ``NULL``; if given, it must return the same hash for data that
   ``equal_fn`` considers equal. Registering a type again replaces both
   functions.

``edn_external_unregister_type()``
   Removes the functions registered for ``type_id``, if any.

The registration is global to the process and applies to all value trees.
The functions may be called while a parse checks a set or a map for
duplicates and during later lookups, so register them before parsing.

Return value
============

``edn_arena_alloc()`` returns the memory, or ``NULL`` if ``arena`` is
``NULL`` or the allocation fails.

``edn_external_create()`` returns the value, or ``NULL`` if ``arena`` is
``NULL`` or the allocation fails.

``edn_external_get()`` returns ``true`` on success. It returns ``false``
and stores nothing if ``value`` is ``NULL`` or not an external value.

``edn_external_is_type()`` returns ``true`` if ``value`` is an external
value of that type, and ``false`` otherwise.

``edn_external_register_type()`` returns ``true`` on success. It returns
``false`` if ``equal_fn`` is ``NULL`` or memory cannot be allocated.

Notes
=====

The writer cannot serialize external values: ``edn_write()`` and the related
functions fail with ``EDN_ERROR_UNSUPPORTED_TYPE`` for a tree that contains
one, see **edn_write**\ (3).

The registry of external types is protected by a lock and may be used from
several threads. The registered functions are called without the lock held.

Examples
========

Read ``#point [x y]`` into a C structure:

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   #define POINT_TYPE 1

   typedef struct {
       double x, y;
   } point_t;

   static edn_value_t *point_reader(edn_value_t *value, edn_arena_t *arena,
                                    const char **error_message)
   {
       double x, y;
       if (edn_vector_count(value) != 2 ||
           !edn_number_as_double(edn_vector_get(value, 0), &x) ||
           !edn_number_as_double(edn_vector_get(value, 1), &y)) {
           *error_message = "#point requires a vector of two numbers";
           return NULL;
       }

       point_t *point = edn_arena_alloc(arena, sizeof(*point));
       if (point == NULL) {
           *error_message = "out of memory";
           return NULL;
       }
       point->x = x;
       point->y = y;
       return edn_external_create(arena, point, POINT_TYPE);
   }

   static bool point_equal(const void *a, const void *b)
   {
       const point_t *p = a, *q = b;
       return p->x == q->x && p->y == q->y;
   }

   int main(void)
   {
       edn_reader_registry_t *registry = edn_reader_registry_create();
       if (registry == NULL ||
           !edn_reader_register(registry, "point", point_reader) ||
           !edn_external_register_type(POINT_TYPE, point_equal, NULL))
           return 1;

       edn_parse_options_t opts = {0};
       opts.struct_size = sizeof(opts);
       opts.reader_registry = registry;

       edn_result_t r = edn_read_with_options("#point [3 4.5]", 0, &opts);
       void *data;
       if (r.error == EDN_OK &&
           edn_external_is_type(r.value, POINT_TYPE) &&
           edn_external_get(r.value, &data, NULL)) {
           const point_t *point = data;
           printf("point %g, %g\n", point->x, point->y);
       }
       edn_free(r.value);

       r = edn_read_with_options("#{#point [1 2] #point [1 2]}", 0, &opts);
       if (r.error != EDN_OK)
           printf("%s\n", r.error_message);
       edn_free(r.value);

       edn_external_unregister_type(POINT_TYPE);
       edn_reader_registry_destroy(registry);
       return 0;
   }

This prints:

.. code-block:: text

   point 3, 4.5
   Set contains duplicate elements

See also
========

**edn**\ (3), **edn_reader_register**\ (3), **edn_vector_get**\ (3),
**edn_write**\ (3)
