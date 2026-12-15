=====================
 edn_reader_register
=====================

-------------------------------------------------
 tagged literals and custom readers for EDN
-------------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-14

Synopsis
========

.. code-block:: c

   #include <edn.h>

   bool edn_tagged_get(const edn_value_t *value, const char **tag,
                       size_t *tag_length, edn_value_t **tagged_value);

   typedef edn_value_t *(*edn_reader_fn)(edn_value_t *value,
                                         edn_arena_t *arena,
                                         const char **error_message);

   edn_reader_registry_t *edn_reader_registry_create(void);
   void edn_reader_registry_destroy(edn_reader_registry_t *registry);
   bool edn_reader_register(edn_reader_registry_t *registry,
                            const char *tag, edn_reader_fn reader);
   void edn_reader_unregister(edn_reader_registry_t *registry,
                              const char *tag);
   edn_reader_fn edn_reader_lookup(const edn_reader_registry_t *registry,
                                   const char *tag);

Description
===========

A tagged literal is a tag followed by a value, for example
``#inst "2024-01-01"``. By default the reader returns it as a value of type
``EDN_TYPE_TAGGED``. No tag has a built-in meaning: ``#inst`` and ``#uuid``
are returned like any other. A program can register reader functions that
replace tagged literals with other values while the input is parsed.

edn_tagged_get()
----------------

Stores the tag of an ``EDN_TYPE_TAGGED`` value in ``*tag``, its length in
``*tag_length`` and the tagged value in ``*tagged_value``. ``tag`` and
``tagged_value`` are required; ``tag_length`` may be ``NULL``, but the tag
cannot be used safely without it.

The tag does not include the ``#``. It is **not** NUL-terminated: it points
into the input buffer that was given to the reader, so that buffer must
still be valid, and the tag is followed there by the rest of the input.

Registry
--------

A registry maps tags to reader functions.

``edn_reader_registry_create()``
   Returns a new, empty registry.

``edn_reader_registry_destroy()``
   Frees a registry. ``registry`` may be ``NULL``.

``edn_reader_register()``
   Registers ``reader`` for ``tag``, replacing any reader registered for
   that tag. ``tag`` is given without the ``#``, for example ``"inst"`` or
   ``"myapp/point"``. It is copied.

``edn_reader_unregister()``
   Removes the reader for ``tag``, if there is one.

``edn_reader_lookup()``
   Returns the reader registered for ``tag``.

A registry takes effect when it is passed to ``edn_read_with_options()`` in
the ``reader_registry`` field of the parse options, see **edn_read**\ (3).
It can be used for any number of parses and may be destroyed while values
read with it are still in use.

Reader functions
----------------

The reader calls a reader function once the value after the tag has been
parsed. For nested tagged literals the innermost one is handled first.

``value``
   The parsed value that follows the tag.

``arena``
   The allocator of the value tree being built, for use with
   **edn_external_create**\ (3) and ``edn_arena_alloc()``.

``error_message``
   Points to a ``NULL`` pointer. To fail, the function stores a message in
   it and returns ``NULL``.

On success the function returns the value that replaces the tagged literal.
It must belong to the tree being built. That leaves three possibilities:
``value`` itself, a value contained in it, or a new external value made with
``edn_external_create()``. There are no public functions to create values
of other types.

On failure the function returns ``NULL``. The parse then fails with
``EDN_ERROR_INVALID_SYNTAX``, the error range covers the tagged literal and
``error_message`` in the result is the message the function stored, or
``Reader function failed`` if it stored none. The message must have static
storage duration; it must not be allocated from ``arena``, which is freed
when the parse fails.

Reader functions are not called for tagged literals inside a form that is
discarded with ``#_``.

``edn_source_position()`` reports the range of the whole tagged literal for
a value returned by a reader function.

Tags without a reader
---------------------

The ``default_reader_mode`` field of the parse options selects what happens
to a tagged literal whose tag has no reader, including when there is no
registry:

``EDN_DEFAULT_READER_PASSTHROUGH``
   Return an ``EDN_TYPE_TAGGED`` value. This is the default.

``EDN_DEFAULT_READER_UNWRAP``
   Return the tagged value and drop the tag.

``EDN_DEFAULT_READER_ERROR``
   Fail with ``EDN_ERROR_UNKNOWN_TAG``.

The mode does not apply inside discarded forms.

Return value
============

``edn_tagged_get()`` returns ``true`` on success. It returns ``false`` and
stores nothing if ``value`` is ``NULL`` or not a tagged literal, or if
``tag`` or ``tagged_value`` is ``NULL``.

``edn_reader_registry_create()`` returns the registry, or ``NULL`` if memory
cannot be allocated.

``edn_reader_register()`` returns ``true`` on success. It returns ``false``
if an argument is ``NULL`` or memory cannot be allocated.

``edn_reader_lookup()`` returns the reader function, or ``NULL`` if none is
registered for ``tag`` or an argument is ``NULL``.

Notes
=====

A registry has no locking. Threads may parse with the same registry at the
same time, but it must not be modified while a parse is using it.

Examples
========

A reader that validates ``#uuid`` literals and replaces them with their
string, while every other tag is rejected:

.. code-block:: c

   #include <edn.h>
   #include <stdio.h>

   static edn_value_t *uuid_reader(edn_value_t *value, edn_arena_t *arena,
                                   const char **error_message)
   {
       size_t len;
       (void) arena;
       if (edn_string_get(value, &len) == NULL || len != 36) {
           *error_message = "#uuid requires a 36-character string";
           return NULL;
       }
       return value;
   }

   static void try_read(const char *input, const edn_parse_options_t *opts)
   {
       edn_result_t r = edn_read_with_options(input, 0, opts);
       if (r.error != EDN_OK) {
           printf("error %d: %s\n", (int) r.error, r.error_message);
           return;
       }
       printf("ok: %s\n", edn_string_get(r.value, NULL));
       edn_free(r.value);
   }

   int main(void)
   {
       edn_reader_registry_t *registry = edn_reader_registry_create();
       if (registry == NULL ||
           !edn_reader_register(registry, "uuid", uuid_reader))
           return 1;

       edn_parse_options_t opts = {0};
       opts.struct_size = sizeof(opts);
       opts.reader_registry = registry;
       opts.default_reader_mode = EDN_DEFAULT_READER_ERROR;

       try_read("#uuid \"f81d4fae-7dec-11d0-a765-00a0c91e6bf6\"", &opts);
       try_read("#uuid \"not-a-uuid\"", &opts);
       try_read("#inst \"2024-01-01\"", &opts);

       edn_reader_registry_destroy(registry);
       return 0;
   }

This prints:

.. code-block:: text

   ok: f81d4fae-7dec-11d0-a765-00a0c91e6bf6
   error 1: #uuid requires a 36-character string
   error 10: No reader registered for tag

See also
========

**edn**\ (3), **edn_read**\ (3), **edn_external_create**\ (3), **edn**\ (5)
