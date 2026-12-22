===================
 edn_reader_create
===================

-------------------------------------------------
 read EDN incrementally and skip unwanted forms
-------------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-22

Synopsis
========

.. code-block:: c

   #include <edn.h>

   typedef edn_reader_action_t (*edn_event_fn)(const edn_event_t *event,
                                               void *context);

   edn_reader_t *edn_reader_create(edn_event_fn callback, void *context,
                                   size_t max_depth);
   edn_reader_t *edn_reader_create_with_options(
       edn_event_fn callback, void *context, const edn_reader_options_t *options);
   edn_result_t edn_reader_feed(edn_reader_t *reader, const char *input,
                                size_t length);
   edn_result_t edn_reader_finish(edn_reader_t *reader);
   void edn_reader_destroy(edn_reader_t *reader);

Description
===========

Use this reader to process zero or more EDN forms as bytes arrive.
The reader calls ``callback(event, context)`` synchronously, including
inside collections that are still open. It builds no collection tree.

For additional options, zero-initialize an ``edn_reader_options_t``, set
``struct_size`` to its size in bytes and pass it to
``edn_reader_create_with_options()``. The reader copies the settings.
A NULL options pointer selects the defaults. The ``max_depth`` field
has the same meaning as the argument to ``edn_reader_create()``.

Pass each chunk once to ``edn_reader_feed()``. The length is an exact byte
count. A zero-length feed does nothing. Chunks can end anywhere, even
inside a UTF-8 character or an escape. The caller can reuse the chunk
as soon as the call returns.

Call ``edn_reader_finish()`` at end of input. It delivers a pending token
such as an integer without a trailing delimiter and reports incomplete
forms. Call ``edn_reader_destroy()`` after success, failure or early exit.
Do not feed, finish or destroy the same reader from its callback.

Events
======

The ``kind`` field of ``edn_event_t`` identifies the event.

``EDN_EVENT_VALUE``
   A scalar. Inspect ``type`` and use the usual accessors on ``value``.

``EDN_EVENT_BEGIN``, ``EDN_EVENT_END``
   A collection opens or closes. The ``type`` field identifies a list,
   vector, map or set. The ``value`` field is NULL.

``EDN_EVENT_TAG``
   A tag followed by one form. The value is the tag symbol without
   the leading hash. Registered tag readers are never invoked.

``EDN_EVENT_META``, ``EDN_EVENT_NAMESPACE``
   With the Clojure extension, a caret introduces two forms, the metadata
   and its target. The caret event has type ``EDN_TYPE_NIL`` and a NULL
   value. A map namespace event carries the namespace keyword. Its map
   follows with keys as written. The reader leaves metadata attachment
   and namespace expansion to the caller.

``EDN_EVENT_SKIPPED``
   Set ``options.report_skips`` to true to receive a single event for each
   form skipped by ``EDN_READER_SKIP_NEXT`` or ``EDN_READER_SKIP_REST``.
   Nested contents and ``#_`` discards produce no events. The type is
   ``EDN_TYPE_NIL`` and the value is NULL. A skip of the remaining collection
   stays in effect until the collection closes. Returning
   ``EDN_READER_SKIP_REST`` on a caret reports the annotated form once,
   including its metadata.

The event, its value and all views into that value are borrowed for
the callback only. Copy any data you want to keep. Never free the value.

``depth`` counts enclosing collections. A matching pair of begin and end
events has the same depth. Top-level events have depth zero.
``is_map_key`` is true on the event that completes a map key, including
the end event for a collection key.

``start`` and ``end`` delimit the event's token in the stream. The end
position is exclusive. Offsets count bytes from zero. Lines and byte
columns start at one. Only LF advances the line number.

For ``EDN_EVENT_VALUE``, ``EDN_EVENT_END`` and ``EDN_EVENT_SKIPPED``,
the range from ``form_start`` to ``end`` covers the complete form, including
any tag, namespace or metadata prefixes. For example, on the closing
bracket of ``#point [1 2]``, ``start`` points at the bracket and
``form_start`` points at the hash. On skipped events both start positions
refer to the whole form, even when a prefix has already been delivered.
To extract the bytes, retain the corresponding input or seek back to
``form_start.offset`` in the source.

Callback actions
================

``EDN_READER_CONTINUE``
   Deliver the next event.

``EDN_READER_SKIP_NEXT``
   Skip one complete form, including its prefixes and nested contents.
   Return this from a begin event to skip the first element, from a tag
   to skip its payload, or from a map key to skip its value. Comments
   and discarded forms (``#_``) do not consume the skip. A pending skip
   expires at the end of the current collection or stream.

``EDN_READER_SKIP_REST``
   Skip to the end of the innermost open collection. The callback still
   receives its end event. Returning this from an end event skips the
   rest of the parent collection. Outside a collection it skips the
   remaining input.

``EDN_READER_ABORT``
   Stop immediately and return ``EDN_ERROR_ABORTED``.

Memory and validation
=====================

The reader validates scalars in discarded forms (``#_``) without delivering
events for them. This includes discards before a pending
``EDN_READER_SKIP_NEXT``. An explicit callback skip scans the skipped input,
including any nested discards, without buffering scalars, converting
numbers or checking escape syntax.

Two options control token memory in bytes.

``max_token_size``
   Limit the source length of each validated scalar, tag or map namespace,
   including quotes, escape sequences and the leading hash of a tag or
   namespace. The limit applies even when the token fits in one chunk.
   A token over the limit produces ``EDN_ERROR_TOKEN_TOO_LARGE`` with a
   range through the first excess byte. Zero sets no application limit.
   Explicit skips, comments and collection delimiters are exempt.

``retention_limit``
   Limit the combined capacity of the split-token buffer and scalar arena
   between tokens. Zero selects 1 MiB. The minimum is 16 KiB for the
   initial arena. A large token can temporarily use more memory until
   the callback returns. The nesting stack and allocator overhead are
   separate.

The reader checks balanced delimiters, complete strings, map parity,
prefix operands and the depth limit. The limit includes collections, tags,
metadata and discards. A zero limit selects 1024.

Visible scalars use the tree reader's syntax checks. The event reader
reports repeated map keys and set elements in order and leaves metadata
type checks to the caller. For full document validation, use
``edn_read_document()`` from **edn_read**\ (3). A later error cannot undo
callbacks already delivered.

Return values
=============

Creation returns NULL for a NULL callback or allocation failure.
Feed and finish return an ``edn_result_t`` with a NULL value. Check
``error`` for ``EDN_OK``. On failure the message and positions can be
passed to ``edn_print_error()`` with a NULL input buffer. After a parse
error, callback abort or finish, further calls return
``EDN_ERROR_INVALID_STATE``.

Examples
========

Read an ordinary map from standard input and print the integer values of
``:id`` and ``:age``. Ignore tagged keys and values. The callback chooses
which values to skip before their first byte is processed.

.. code-block:: c

   #include <edn.h>
   #include <string.h>

   static edn_reader_action_t visit(const edn_event_t *e, void *ctx)
   {
       static const char *keys[] = {"id", "age"};
       (void)ctx;
       if (e->depth != 1)
           return EDN_READER_CONTINUE;

       bool plain = e->kind == EDN_EVENT_VALUE &&
                    e->start.offset == e->form_start.offset;
       if (e->is_map_key) {
           const char *ns, *name;
           size_t len;
           if (plain && edn_keyword_get(e->value, &ns, NULL, &name, &len) && !ns) {
               for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
                   if (strlen(keys[i]) == len && !memcmp(name, keys[i], len))
                       return EDN_READER_CONTINUE;
           }
           return EDN_READER_SKIP_NEXT;
       }

       int64_t n;
       if (plain && edn_int64_get(e->value, &n))
           printf("%lld\n", (long long)n);
       return EDN_READER_CONTINUE;
   }

   int main(void)
   {
       edn_reader_t *reader = edn_reader_create(visit, NULL, 0);
       if (!reader)
           return 1;
       char buf[4096];
       size_t n;
       edn_result_t r = {0};
       while ((n = fread(buf, 1, sizeof(buf), stdin)) != 0) {
           r = edn_reader_feed(reader, buf, n);
           if (r.error)
               break;
       }
       if (!r.error && !ferror(stdin))
           r = edn_reader_finish(reader);
       if (r.error)
           edn_print_error(stderr, "stdin", NULL, 0, &r);
       edn_reader_destroy(reader);
       return r.error != EDN_OK || ferror(stdin);
   }

See also
========

**edn**\ (3), **edn_read**\ (3), **edn_type**\ (3), **edn_emitter_create**\ (3)
