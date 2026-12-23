=====
 edn
=====

------------------------------------------
 EDN syntax as read by the edn.c library
------------------------------------------

:Manual section: 5
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-14

Description
===========

This page describes the text accepted by ``edn_read()``, see
**edn_read**\ (3). It covers EDN (Extensible Data Notation) and the syntax
added by the two optional feature sets of the library. A construct marked
*Clojure extension* or *experimental extension* is only accepted by a
library built with that feature set, see **edn**\ (3); other builds report
an error for it unless noted otherwise.

Input is a sequence of bytes. It is expected to be UTF-8, but this is not
verified.

Whitespace and comments
=======================

Space, tab, line feed, vertical tab, form feed, carriage return, the control
characters U+001C to U+001F and the comma separate values and are otherwise
ignored. Commas may be used freely: ``[1, 2, 3]`` is the same as ``[1 2 3]``.

A ``;`` starts a comment that extends to the next line feed or to the end
of the input.

``#_`` discards the value that follows it. The discarded value must still
be well formed. Several ``#_`` in a row discard that many values, so
``[1 #_ #_ 2 3 4]`` is ``[1 4]``.

Nil and booleans
================

``nil``, ``true`` and ``false``, in lower case exactly.

Numbers
=======

A token that starts with a digit, or with ``+`` or ``-`` followed by a
digit, is a number.

Integers
--------

Decimal digits with an optional sign: ``42``, ``-7``, ``+5``. Leading zeros
are not allowed. An integer that fits in a signed 64-bit integer has the
type ``EDN_TYPE_INT``; a larger one becomes an ``EDN_TYPE_BIGINT``. The
suffix ``N``, as in ``42N``, always produces an ``EDN_TYPE_BIGINT``.

*Clojure extension:* integers can also be written in other bases, with an
optional sign and an optional ``N`` suffix for hexadecimal and octal:

``0x2A``, ``0X2a``
   Hexadecimal.

``0777``
   Octal: a leading zero followed by octal digits.

``2r1010``, ``36rZZ``
   Any base from 2 to 36, written in decimal before an ``r`` or ``R``.
   Letters stand for the digits from 10 and may be in either case.

Floats
------

A number with a fraction, an exponent or both is an ``EDN_TYPE_FLOAT``:
``1.5``, ``1e10``, ``2.5E-3``. A decimal point in a number requires at least
one digit on each side. A number too large for a ``double`` reads as
infinity.

*Clojure extension:* digits after the decimal point may be omitted, as in
``1.``, ``1.e3`` and ``1.M``.

``##Inf``, ``##-Inf`` and ``##NaN`` are positive infinity, negative
infinity and not-a-number.

Big decimals
------------

A decimal integer or float with the suffix ``M`` is an ``EDN_TYPE_BIGDEC``:
``1.50M``, ``42M``, ``1e3M``. Its text is kept as written.

Hexadecimal, octal and explicit-radix integers do not take the ``M``
suffix. For example, ``0xFFM``, ``023M`` and ``2r101M`` are invalid. In bases
23 through 36, ``M`` is a digit with value 22, so ``23r1M`` reads as 45.

Ratios
------

*Clojure extension:* two decimal integers separated by ``/`` form a ratio:
``22/7``, ``-3/4``. Only the numerator may have a sign, the denominator
must not be zero or have leading zeros, and no suffix is allowed. Ratios
are reduced to lowest terms, and a ratio that reduces to a whole number is
read as an integer: ``3/6`` is ``1/2`` and ``4/2`` is ``2``. If the
numerator or the denominator does not fit in a signed 64-bit integer the
result is an ``EDN_TYPE_BIGRATIO``, which is not reduced.

Underscores
-----------

*Experimental extension:* one or more underscores may separate digits,
as in ``1_000_000``, ``3.141_592``, ``1e1_0`` and ``4__2``. Each group of
underscores must have a digit on both sides. With the Clojure extension,
the digits must be valid in the given base. For example, ``0xDEAD_BEEF``
is valid and ``0xFF_N`` is invalid. With both extensions enabled, digits
may be grouped on either side of a ratio's slash. For example,
``3/1_000`` reads as ``3/1000`` and ``1_500/2_000`` reduces to ``3/4``.

Strings
=======

A string is enclosed in double quotes and may span several lines. These
escape sequences are recognized:

``\"``, ``\\``
   A double quote and a backslash.

``\n``, ``\t``, ``\r``
   Line feed, tab and carriage return.

``\b``, ``\f``
   *Clojure extension:* backspace and form feed.

``\uXXXX``
   *Clojure extension:* the character with the given four hexadecimal
   digits. Surrogates are not allowed.

``\0`` to ``\377``
   *Clojure extension:* the byte with the given octal value, written with
   one to three octal digits.

Any other character after a backslash is an error.

Text blocks
-----------

*Experimental extension:* a text block starts with ``"""`` directly
followed by a line feed and ends at the next ``"""``. It produces an
ordinary string:

.. code-block:: text

   """
       SELECT *
         FROM users
       """

The contents start on the line after the opening delimiter. The indentation
shared by all non-blank lines, including the line of the closing delimiter
when it stands on a line of its own, is removed from every line, and so is
whitespace at the end of each line. The example is a string of two lines,
``SELECT *`` and ``FROM users``, the second one indented by two spaces and
each ended by a line feed. If the closing delimiter directly follows the
last line of text, the string does not end with a line feed.

Backslashes have no special meaning in a text block, with one exception:
``\"""`` stands for three double quotes.

Without the experimental extension the same input reads as the empty string
``""`` followed by further input.

Characters
==========

A character literal is a backslash followed by a single character, by a
name, or by a code:

``\a``, ``\(``, ``\\``, ``\é``
   The character itself. A character outside ASCII is given in UTF-8 and
   must be a well-formed sequence. Both builds accept ``\,`` for a comma
   and a backslash followed by a literal backspace (U+0008).
   Only the *Clojure extension* accepts a literal space, tab, line feed,
   vertical tab, form feed, carriage return or U+001C to U+001F directly
   after the backslash.

``\newline``, ``\return``, ``\space``, ``\tab``
   The named characters.

``\backspace``, ``\formfeed``
   *Clojure extension.*

``\uXXXX``
   The code point with the given four hexadecimal digits. Surrogates are
   not allowed. *Experimental extension:* up to six digits may be given,
   for code points up to U+10FFFF.

``\oNNN``
   *Clojure extension:* the code point with the given octal value, from
   ``\o0`` to ``\o377``.

Symbols
=======

A symbol is a sequence of characters that is not a number, ``nil``,
``true`` or ``false``, such as ``foo``, ``my-var``, ``+`` or ``<=``.

A symbol may start with a dot unless a digit immediately follows it.
For example, ``.`` and ``.foo`` are valid. The *Clojure extension* also
accepts ``.5`` and ``.5foo`` as symbols. This restriction applies only at
the start of the token, so ``:.5`` and ``ns/.5`` are valid in both builds.

A symbol may contain any character except whitespace and commas, the
delimiters ``" ( ) [ ] { } ; \`` and the characters ``@ ^ ` ~``. It may not
contain ``::``. Bytes outside ASCII are accepted, so symbols may
use any Unicode letters.

By default, the namespace and name of a symbol, keyword or tag may each
end with a colon. The *Clojure extension* rejects forms such as ``foo:``,
``:foo:/bar`` and ``#ns:/tag 42``. Only the first slash separates the
namespace from the name, so the extension rejects ``a:/b/c`` and accepts
``a/b:/c``. Both builds accept ``foo:bar`` and ``a:b/c``.

By default, ``a^b`` is an invalid identifier. With the *Clojure extension*,
``^`` ends the preceding token and introduces metadata even without
whitespace. For example, ``[a^b x]`` reads as two symbols, ``a`` and ``x``,
with metadata ``{:tag b}`` on ``x``. The forms ``:^foo`` and ``ns/^foo``
are invalid in both builds.

A leading ``#`` starts a dispatch form, but ``#`` within a name is ordinary
text. For example, ``a#`` and ``:kw#kw`` each form a single token.
An invalid character within a token causes an error. For example,
``1#foo``, ``\a#`` and ``##NaN123`` are invalid.

Control bytes U+0001 through U+0008, U+000E through U+001B and U+007F are
valid within symbols and keywords. The C string ``"[foo\bbar]"`` contains a
single symbol with a backspace in its name. In ``"[foo\tbar]"`` the tab
separates two symbols.

By default, a NUL byte in a symbol, keyword or tag is a syntax error.
The *Clojure extension* accepts it. Pass the input length explicitly
because a length of zero selects ``strlen()``, which stops at the first
NUL. With the extension, this vector contains one symbol with a
three-byte name.

.. code-block:: c

   const char input[] = {'[', 'a', 0, 'b', ']'};
   edn_result_t r = edn_read_document(input, sizeof(input));
   if (r.error == EDN_OK) {
       printf("%zu symbol\n", edn_vector_count(r.value));
       edn_free(r.value);
   }

A ``/`` separates a namespace from a name, as in ``clojure.core/map``. Only
the first ``/`` separates, neither part may be empty, and ``/`` on its own
is a symbol. ``ns//`` is the symbol ``/`` in the namespace ``ns``.

Keywords
========

A keyword is a ``:`` followed by a name that follows the rules for
symbols, optionally with a namespace: ``:name``, ``:db/id``. ``::name`` and
a ``:`` on its own are errors.

Collections
===========

``(1 2 3)``
   A list.

``[1 2 3]``
   A vector.

``{:a 1 :b 2}``
   A map, written as alternating keys and values. An odd number of forms
   is an error, and so are two equal keys.

``#{1 2 3}``
   A set. Two equal elements are an error.

Elements may be values of any type, including collections. When values are
considered equal is described in **edn_vector_get**\ (3).

Tagged literals
===============

A ``#`` directly followed by a symbol that starts with a letter is a tag,
and applies to the value after it: ``#inst "2024-01-01"``,
``#myapp/point [1 2]``. The tag may have a namespace. Whitespace is allowed
between the tag and the value but not between the ``#`` and the tag.

Namespaced maps
===============

*Clojure extension:* ``#:ns{...}`` is a map in which keys without a
namespace are given the namespace ``ns``. This applies to keys that are
keywords or symbols; other keys, and keys that already have a namespace,
are left alone. A key in the namespace ``_`` loses its namespace instead.

.. code-block:: text

   #:person{:name "Ada" :_/id 7 :job/title "analyst"}

is the same as

.. code-block:: text

   {:person/name "Ada" :id 7 :job/title "analyst"}

The result is an ordinary map; only the keys of that map itself are
changed, not those of maps inside it.

Metadata
========

*Clojure extension:* ``^`` followed by a map, keyword, symbol, string or
vector attaches metadata to the value after it, which must be a
collection, a tagged literal or a symbol: ``^:private x``,
``^{:doc "origin"} [0 0]``. See **edn_value_meta**\ (3).

Token boundaries
================

A number, a character literal and ``##Inf``, ``##-Inf`` and ``##NaN`` must
be followed by whitespace, a delimiter or the end of the input. ``12abc``
and ``\ab`` are errors, not two values.

See also
========

**edn**\ (3), **edn_read**\ (3), **edn_type**\ (3)

The EDN specification: https://github.com/edn-format/edn
