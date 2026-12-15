===============
 edn_int64_get
===============

-----------------------------------------------
 get the contents of EDN numbers
-----------------------------------------------

:Manual section: 3
:Manual group: EDN.C Manual
:Version: edn.c
:Date: 2026-12-15

Synopsis
========

.. code-block:: c

   #include <edn.h>

   bool edn_int64_get(const edn_value_t *value, int64_t *out);
   bool edn_double_get(const edn_value_t *value, double *out);
   bool edn_number_as_double(const edn_value_t *value, double *out);

   const char *edn_bigint_get(const edn_value_t *value, size_t *length,
                              bool *negative, uint8_t *radix);
   const char *edn_bigdec_get(const edn_value_t *value, size_t *length,
                              bool *negative);

   /* Only with the Clojure extension: */
   bool edn_ratio_get(const edn_value_t *value, int64_t *numerator,
                      int64_t *denominator);
   bool edn_bigratio_get(const edn_value_t *value, const char **numerator,
                         size_t *numer_length, bool *numer_negative,
                         const char **denominator, size_t *denom_length);

Description
===========

EDN numbers are read into one of six types, see **edn_type**\ (3). Each
function below reads exactly one of them and performs no conversion, except
``edn_number_as_double()``. The number syntax is described in **edn**\ (5).

``edn_int64_get()``
   Stores the value of an ``EDN_TYPE_INT`` in ``*out``.

``edn_double_get()``
   Stores the value of an ``EDN_TYPE_FLOAT`` in ``*out``. It fails for an
   integer such as ``1``.

``edn_number_as_double()``
   Converts an ``EDN_TYPE_INT``, ``EDN_TYPE_BIGINT``, ``EDN_TYPE_FLOAT``,
   ``EDN_TYPE_BIGDEC`` or ``EDN_TYPE_RATIO`` to a ``double`` and stores it in
   ``*out``. The result is the nearest representable value at best: large
   and precise numbers lose precision. ``EDN_TYPE_BIGRATIO`` is not
   converted.

``edn_bigint_get()``
   Returns the digits of an ``EDN_TYPE_BIGINT``, for use with an arbitrary
   precision library. The digits are the magnitude only: there is no sign, no
   radix prefix and no ``N`` suffix. ``*length`` receives the number of
   digits, ``*negative`` the sign and ``*radix`` the base the digits are
   written in. The base is 10 unless the literal used the hexadecimal, octal
   or radix notation of the Clojure extension, in which case it is 16, 8 or
   the given radix. Any of the three output pointers may be ``NULL``.

``edn_bigdec_get()``
   Returns the text of an ``EDN_TYPE_BIGDEC`` as it was written, without the
   sign and without the ``M`` suffix, for example ``1.50`` or ``2.5e3``.
   ``*length`` receives its length and ``*negative`` the sign. Either output
   pointer may be ``NULL``.

``edn_ratio_get()``
   Stores the numerator and denominator of an ``EDN_TYPE_RATIO``. Ratios are
   reduced to lowest terms by the reader, the denominator is positive and the
   sign is on the numerator: ``3/6`` yields 1 and 2. A ratio that reduces to
   a whole number is read as an integer instead, so ``4/2`` is the
   ``EDN_TYPE_INT`` 2. Either output pointer may be ``NULL``.

``edn_bigratio_get()``
   Returns the numerator and denominator digits of an ``EDN_TYPE_BIGRATIO``
   as they were written. They are not reduced. The numerator has no sign,
   which is stored in ``*numer_negative`` instead. Any output pointer may be
   ``NULL``.

The strings returned by ``edn_bigint_get()``, ``edn_bigdec_get()`` and
``edn_bigratio_get()`` are not NUL-terminated in general: always use the
length. They normally point into the input buffer that was given to the
reader, so that buffer must still be valid, and they become invalid when the
value is freed.

Return value
============

``edn_int64_get()``, ``edn_double_get()``, ``edn_ratio_get()`` and
``edn_bigratio_get()`` return ``true`` on success. They return ``false``
and store nothing if ``value`` is ``NULL`` or does not have the required
type. ``edn_int64_get()`` and ``edn_double_get()`` also return ``false`` if
``out`` is ``NULL``.

``edn_number_as_double()`` returns ``true`` on success and ``false`` if
``value`` is ``NULL`` or not of a convertible type, or if ``out`` is
``NULL``. For a very long big decimal it can also fail because memory
cannot be allocated.

``edn_bigint_get()`` and ``edn_bigdec_get()`` return a pointer to the
digits. If ``value`` is ``NULL`` or does not have the required type they
return ``NULL`` and set ``*length`` to 0, ``*negative`` to ``false`` and
``*radix`` to 10.

Examples
========

.. code-block:: c

   #include <edn.h>
   #include <inttypes.h>
   #include <stdio.h>

   int main(void)
   {
       const char *input =
           "[42 -7N 123456789012345678901234567890 2.5 1.50M]";
       edn_result_t r = edn_read(input, 0);
       if (r.error != EDN_OK)
           return 1;

       for (size_t i = 0; i < edn_vector_count(r.value); i++) {
           const edn_value_t *v = edn_vector_get(r.value, i);
           int64_t n;
           double d;
           size_t len;
           bool negative;
           const char *digits;

           if (edn_int64_get(v, &n))
               printf("int     %" PRId64 "\n", n);
           else if (edn_double_get(v, &d))
               printf("float   %g\n", d);
           else if ((digits = edn_bigint_get(v, &len, &negative, NULL)))
               printf("bigint  %s%.*s\n", negative ? "-" : "", (int) len,
                      digits);
           else if ((digits = edn_bigdec_get(v, &len, &negative)))
               printf("bigdec  %s%.*s\n", negative ? "-" : "", (int) len,
                      digits);

           if (edn_number_as_double(v, &d))
               printf("        as double: %g\n", d);
       }

       edn_free(r.value);
       return 0;
   }

This prints:

.. code-block:: text

   int     42
           as double: 42
   bigint  -7
           as double: -7
   bigint  123456789012345678901234567890
           as double: 1.23457e+29
   float   2.5
           as double: 2.5
   bigdec  1.50
           as double: 1.5

See also
========

**edn**\ (3), **edn_type**\ (3), **edn**\ (5)
