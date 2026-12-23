/**
 * EDN.C - Value equality and comparison
 *
 * Deep structural equality, comparison, and hashing for all EDN types.
 */

#include <math.h>
#include <string.h>

#include "edn_internal.h"

size_t edn_collection_find(const edn_value_t* collection, const edn_value_t* key) {
    bool is_map = collection->type == EDN_TYPE_MAP;
    size_t count = is_map ? collection->as.map.count : collection->as.set.count;
    edn_value_t* const* keys = is_map ? collection->as.map.keys : collection->as.set.elements;
    if (count > EDN_LINEAR_THRESHOLD && collection->arena != NULL) {
        edn_value_t* mutable_collection = (edn_value_t*) collection;
        edn_collection_index_t** cache =
            is_map ? &mutable_collection->as.map.index : &mutable_collection->as.set.index;
        if (*cache == NULL) {
            *cache = edn_build_index(collection->arena, keys, count, NULL);
        }
        edn_collection_index_t* index = *cache;
        if (index->capacity != 0 && edn_value_can_index(key, true)) {
            uint32_t hash = edn_index_hash(key);
            size_t slot = hash & (index->capacity - 1);
            size_t position;
            while ((position = edn_index_slot(index, count, slot)) != 0) {
                size_t i = position - 1;
                if (edn_index_hash(keys[i]) == hash && edn_value_equal(keys[i], key)) {
                    return i;
                }
                slot = (slot + 1) & (index->capacity - 1);
            }
            return SIZE_MAX;
        }
    }
    for (size_t i = 0; i < count; i++) {
        if (edn_value_equal(keys[i], key)) {
            return i;
        }
    }
    return SIZE_MAX;
}

typedef struct {
    const char* digits;
    const char* end;
    bool negative;
} exponent_t;

typedef struct {
    const char* digits;
    const char* end;
    bool negative;
    size_t fractional_digits;
    exponent_t exponent;
} exact_number_t;

/* The unscaled coefficient keeps trailing zeros. Its scale is the number
 * of fractional digits minus the exponent, so 1.20e1M and 12.0M agree. */
static exact_number_t exact_number(const edn_value_t* value) {
    exact_number_t n = {0};
    if (value->type == EDN_TYPE_BIGINT) {
        n.digits = value->as.bigint.digits;
        n.end = n.digits + value->as.bigint.length;
        n.negative = value->as.bigint.negative;
    } else {
        n.digits = value->as.bigdec.decimal;
        n.end = n.digits + value->as.bigdec.length;
        n.negative = value->as.bigdec.negative;
        bool fractional = false;
        for (const char* p = n.digits; p < n.end; p++) {
            if (*p == 'e' || *p == 'E') {
                n.exponent.end = n.end;
                n.end = p;
                const char* digits = p + 1;
                if (digits < n.exponent.end && (*digits == '+' || *digits == '-')) {
                    n.exponent.negative = *digits == '-';
                    digits++;
                }
                n.exponent.digits = digits;
                break;
            }
            if (*p == '.')
                fractional = true;
            else if (fractional && *p != '_')
                n.fractional_digits++;
        }
    }

    while (n.digits < n.end && (*n.digits == '0' || *n.digits == '.' || *n.digits == '_'))
        n.digits++;
    if (n.digits == n.end)
        n.negative = false;
    return n;
}

static int next_coefficient_digit(exact_number_t* n) {
    while (n->digits < n->end) {
        unsigned char c = (unsigned char) *n->digits++;
        if (c != '.' && c != '_')
            return c;
    }
    return -1;
}

static int next_exponent_digit(exponent_t* exp) {
    while (exp->end != exp->digits) {
        char c = *--exp->end;
        if (c != '_')
            return exp->negative ? '0' - c : c - '0';
    }
    return 0;
}

/* Subtract the two scales a digit at a time, starting at the units.
 * The exponent text can exceed any machine integer. */
static int compare_scale(exact_number_t* a, exact_number_t* b) {
    ptrdiff_t carry = (ptrdiff_t) a->fractional_digits - (ptrdiff_t) b->fractional_digits;
    int sign = 0;
    while (a->exponent.end != a->exponent.digits || b->exponent.end != b->exponent.digits) {
        int d = (int) (carry % 10) - next_exponent_digit(&a->exponent) +
                next_exponent_digit(&b->exponent);
        carry = carry / 10 + d / 10;
        if (d % 10 != 0)
            sign = d < 0 ? -1 : 1;
    }
    if (carry != 0)
        return carry < 0 ? -1 : 1;
    return sign;
}

static int compare_exact_numbers(const edn_value_t* left, const edn_value_t* right) {
    if (left->type == EDN_TYPE_BIGINT && left->as.bigint.radix != right->as.bigint.radix)
        return (int) left->as.bigint.radix - (int) right->as.bigint.radix;
    exact_number_t a = exact_number(left);
    exact_number_t b = exact_number(right);
    if (a.negative != b.negative)
        return a.negative ? -1 : 1;
    for (;;) {
        int x = next_coefficient_digit(&a);
        int y = next_coefficient_digit(&b);
        if (x != y)
            return x - y;
        if (x < 0)
            return compare_scale(&a, &b);
    }
}

/* Compare and hash the spelling produced by the default writer without
 * allocating an escaped copy of a text block. */
typedef struct {
    const char* next;
    const char* end;
    bool block;
    bool escaped;
} string_spelling_t;

static string_spelling_t string_spelling(const edn_value_t* value) {
    const char* data = value->as.string.data;
    return (string_spelling_t) {data, data + edn_string_get_length(value),
                                edn_string_is_text_block(value), false};
}

static int next_string_byte(string_spelling_t* s) {
    if (s->next == s->end)
        return -1;
    if (s->block && !s->escaped && edn_string_needs_escape(*s->next)) {
        s->escaped = true;
        return '\\';
    }
    s->escaped = false;
    return (unsigned char) *s->next++;
}

static int compare_strings(const edn_value_t* a, const edn_value_t* b) {
    if (!edn_string_is_text_block(a) && !edn_string_is_text_block(b)) {
        size_t la = edn_string_get_length(a);
        size_t lb = edn_string_get_length(b);
        int cmp = memcmp(a->as.string.data, b->as.string.data, la < lb ? la : lb);
        return cmp ? cmp : (la > lb) - (la < lb);
    }

    string_spelling_t left = string_spelling(a);
    string_spelling_t right = string_spelling(b);
    for (;;) {
        int x = next_string_byte(&left);
        int y = next_string_byte(&right);
        if (x != y || x < 0)
            return x - y;
    }
}

/* The reader bounds the depth of the tree. A second cutoff here would
 * silently turn equal keys into distinct ones during lookup and parsing. */
bool edn_value_equal(const edn_value_t* a, const edn_value_t* b) {
compare:
    if (a == b) {
        return true;
    }

    if (a == NULL || b == NULL) {
        return false;
    }

    if (a->type != b->type) {
        bool a_is_seq = (a->type == EDN_TYPE_LIST || a->type == EDN_TYPE_VECTOR);
        bool b_is_seq = (b->type == EDN_TYPE_LIST || b->type == EDN_TYPE_VECTOR);
        if (!(a_is_seq && b_is_seq)) {
            return false;
        }
    }

    if (a->cached_hash != 0 && b->cached_hash != 0) {
        if (a->cached_hash != b->cached_hash) {
            return false;
        }
    }

    switch (a->type) {
        case EDN_TYPE_NIL:
            return true;

        case EDN_TYPE_BOOL:
            return a->as.boolean == b->as.boolean;

        case EDN_TYPE_INT:
            return a->as.integer == b->as.integer;

        case EDN_TYPE_BIGINT:
        case EDN_TYPE_BIGDEC:
            return compare_exact_numbers(a, b) == 0;

        case EDN_TYPE_FLOAT:
            if (isnan(a->as.floating) && isnan(b->as.floating)) {
                return true;
            }
            /* IEEE 754 already treats +0.0 == -0.0 — consistent with hashing
             * which normalizes zero (see edn_value_hash_internal). */
            return a->as.floating == b->as.floating;

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case EDN_TYPE_RATIO:
            return a->as.ratio.numerator == b->as.ratio.numerator &&
                   a->as.ratio.denominator == b->as.ratio.denominator;

        case EDN_TYPE_BIGRATIO: {
            if (a->as.bigratio.numer_negative != b->as.bigratio.numer_negative) {
                return false;
            }
            if (a->as.bigratio.numer_length != b->as.bigratio.numer_length) {
                return false;
            }
            if (a->as.bigratio.denom_length != b->as.bigratio.denom_length) {
                return false;
            }
            if (memcmp(a->as.bigratio.numerator, b->as.bigratio.numerator,
                       a->as.bigratio.numer_length) != 0) {
                return false;
            }
            return memcmp(a->as.bigratio.denominator, b->as.bigratio.denominator,
                          a->as.bigratio.denom_length) == 0;
        }
#endif

        case EDN_TYPE_CHARACTER:
            return a->as.character == b->as.character;

        case EDN_TYPE_STRING: {
            if (edn_string_is_text_block(a) != edn_string_is_text_block(b))
                return compare_strings(a, b) == 0;
            size_t len = edn_string_get_length(a);
            return len == edn_string_get_length(b) &&
                   memcmp(a->as.string.data, b->as.string.data, len) == 0;
        }

        case EDN_TYPE_SYMBOL:
        case EDN_TYPE_KEYWORD: {
            const char *ns_a, *name_a, *ns_b, *name_b;
            size_t ns_len_a, name_len_a, ns_len_b, name_len_b;

            if (a->type == EDN_TYPE_SYMBOL) {
                edn_symbol_get(a, &ns_a, &ns_len_a, &name_a, &name_len_a);
                edn_symbol_get(b, &ns_b, &ns_len_b, &name_b, &name_len_b);
            } else {
                edn_keyword_get(a, &ns_a, &ns_len_a, &name_a, &name_len_a);
                edn_keyword_get(b, &ns_b, &ns_len_b, &name_b, &name_len_b);
            }

            if (ns_len_a != ns_len_b) {
                return false;
            }

            if (ns_len_a > 0) {
                if (memcmp(ns_a, ns_b, ns_len_a) != 0) {
                    return false;
                }
            }

            if (name_len_a != name_len_b) {
                return false;
            }

            return memcmp(name_a, name_b, name_len_a) == 0;
        }

        case EDN_TYPE_LIST:
        case EDN_TYPE_VECTOR: {
            size_t count = a->as.list.count;
            if (count != b->as.list.count)
                return false;
            if (!count)
                return true;
            for (size_t i = 0; i + 1 < count; i++) {
                if (!edn_value_equal(a->as.list.elements[i], b->as.list.elements[i]))
                    return false;
            }
            a = a->as.list.elements[count - 1];
            b = b->as.list.elements[count - 1];
            goto compare;
        }

        case EDN_TYPE_SET: {
            size_t count = a->as.set.count;
            if (count != b->as.set.count)
                return false;
            if (count == 1) {
                a = a->as.set.elements[0];
                b = b->as.set.elements[0];
                goto compare;
            }
            for (size_t i = 0; i < count; i++) {
                if (edn_collection_find(b, a->as.set.elements[i]) == SIZE_MAX)
                    return false;
            }
            return true;
        }

        case EDN_TYPE_MAP: {
            size_t count = a->as.map.count;
            if (count != b->as.map.count)
                return false;
            for (size_t i = 0; i < count; i++) {
                size_t j = edn_collection_find(b, a->as.map.keys[i]);
                if (j == SIZE_MAX)
                    return false;
                if (i + 1 == count) {
                    a = a->as.map.values[i];
                    b = b->as.map.values[j];
                    goto compare;
                }
                if (!edn_value_equal(a->as.map.values[i], b->as.map.values[j]))
                    return false;
            }
            return true;
        }

        case EDN_TYPE_TAGGED:
            if (a->as.tagged.tag_length != b->as.tagged.tag_length ||
                memcmp(a->as.tagged.tag, b->as.tagged.tag, a->as.tagged.tag_length) != 0)
                return false;
            a = a->as.tagged.value;
            b = b->as.tagged.value;
            goto compare;

        case EDN_TYPE_EXTERNAL: {
            if (a->as.external.type_id != b->as.external.type_id) {
                return false;
            }

            edn_external_equal_fn equal_fn = edn_external_lookup_equal(a->as.external.type_id);
            if (equal_fn) {
                return equal_fn(a->as.external.data, b->as.external.data);
            }

            /* Fallback: pointer equality */
            return a->as.external.data == b->as.external.data;
        }

        default:
            return false;
    }
}

/**
 * Comparison function for qsort (total ordering).
 * 
 * Defines total ordering for all EDN types. Order by type first, then
 * type-specific comparison. For collections and tagged values, uses
 * pointer comparison (full recursive comparison would be expensive).
 * Used by sorted uniqueness checking algorithm.
 */
int edn_value_compare(const void* a_ptr, const void* b_ptr) {
    const edn_value_t* a = *(const edn_value_t**) a_ptr;
    const edn_value_t* b = *(const edn_value_t**) b_ptr;

    if (a == b)
        return 0;
    if (a == NULL)
        return -1;
    if (b == NULL)
        return 1;

    if (a->type != b->type) {
        return (int) a->type - (int) b->type;
    }

    switch (a->type) {
        case EDN_TYPE_NIL:
            return 0;

        case EDN_TYPE_BOOL:
            return (int) a->as.boolean - (int) b->as.boolean;

        case EDN_TYPE_INT:
            if (a->as.integer < b->as.integer)
                return -1;
            if (a->as.integer > b->as.integer)
                return 1;
            return 0;

        case EDN_TYPE_BIGINT:
        case EDN_TYPE_BIGDEC:
            return compare_exact_numbers(a, b);

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case EDN_TYPE_RATIO: {
            /* Lexicographic on (sign-of-numerator, numerator, denominator).
             * NOT a numeric total order — matches BIGINT/BIGDEC compare semantics. */
            bool neg_a = a->as.ratio.numerator < 0;
            bool neg_b = b->as.ratio.numerator < 0;
            if (neg_a != neg_b) {
                return neg_a ? -1 : 1;
            }
            if (a->as.ratio.numerator != b->as.ratio.numerator) {
                return (a->as.ratio.numerator < b->as.ratio.numerator) ? -1 : 1;
            }
            if (a->as.ratio.denominator != b->as.ratio.denominator) {
                return (a->as.ratio.denominator < b->as.ratio.denominator) ? -1 : 1;
            }
            return 0;
        }

        case EDN_TYPE_BIGRATIO: {
            /* Lex order on (numer_negative, numer_length, numerator bytes,
             * denom_length, denominator bytes). Mirrors BIGINT compare. */
            if (a->as.bigratio.numer_negative != b->as.bigratio.numer_negative) {
                return a->as.bigratio.numer_negative ? -1 : 1;
            }
            if (a->as.bigratio.numer_length != b->as.bigratio.numer_length) {
                return (int) (a->as.bigratio.numer_length - b->as.bigratio.numer_length);
            }
            int cmp = memcmp(a->as.bigratio.numerator, b->as.bigratio.numerator,
                             a->as.bigratio.numer_length);
            if (cmp != 0) {
                return cmp;
            }
            if (a->as.bigratio.denom_length != b->as.bigratio.denom_length) {
                return (int) (a->as.bigratio.denom_length - b->as.bigratio.denom_length);
            }
            return memcmp(a->as.bigratio.denominator, b->as.bigratio.denominator,
                          a->as.bigratio.denom_length);
        }
#endif

        case EDN_TYPE_FLOAT:
            if (isnan(a->as.floating) && isnan(b->as.floating))
                return 0;
            if (isnan(a->as.floating))
                return 1;
            if (isnan(b->as.floating))
                return -1;

            if (a->as.floating < b->as.floating)
                return -1;
            if (a->as.floating > b->as.floating)
                return 1;
            return 0;

        case EDN_TYPE_CHARACTER:
            if (a->as.character < b->as.character)
                return -1;
            if (a->as.character > b->as.character)
                return 1;
            return 0;

        case EDN_TYPE_STRING:
            return compare_strings(a, b);

        case EDN_TYPE_SYMBOL:
        case EDN_TYPE_KEYWORD: {
            const char *ns_a, *name_a, *ns_b, *name_b;
            size_t ns_len_a, name_len_a, ns_len_b, name_len_b;

            if (a->type == EDN_TYPE_SYMBOL) {
                edn_symbol_get(a, &ns_a, &ns_len_a, &name_a, &name_len_a);
                edn_symbol_get(b, &ns_b, &ns_len_b, &name_b, &name_len_b);
            } else {
                edn_keyword_get(a, &ns_a, &ns_len_a, &name_a, &name_len_a);
                edn_keyword_get(b, &ns_b, &ns_len_b, &name_b, &name_len_b);
            }

            if (ns_len_a != ns_len_b) {
                return (int) (ns_len_a - ns_len_b);
            }
            if (ns_len_a > 0) {
                int cmp = memcmp(ns_a, ns_b, ns_len_a);
                if (cmp != 0)
                    return cmp;
            }

            if (name_len_a != name_len_b) {
                return (int) (name_len_a - name_len_b);
            }
            return memcmp(name_a, name_b, name_len_a);
        }

        default:
            if (a < b)
                return -1;
            if (a > b)
                return 1;
            return 0;
    }
}

/**
 * Compute FNV-1a hash for an EDN value (internal, uncached).
 * 
 * Returns deterministic 64-bit hash. Order-independent for sets/maps via XOR.
 * Normalizes NaN floats to canonical representation for consistent hashing.
 */
static uint64_t edn_value_hash_internal(const edn_value_t* value) {
    const uint64_t FNV_OFFSET_BASIS = 14695981039346656037ULL;
    const uint64_t FNV_PRIME = 1099511628211ULL;

    if (value == NULL) {
        return FNV_OFFSET_BASIS;
    }

    uint64_t hash = FNV_OFFSET_BASIS;

    edn_type_t hash_type = value->type == EDN_TYPE_VECTOR ? EDN_TYPE_LIST : value->type;
    hash ^= (uint64_t) hash_type;
    hash *= FNV_PRIME;

    switch (value->type) {
        case EDN_TYPE_NIL:
            break;

        case EDN_TYPE_BOOL:
            hash ^= value->as.boolean ? 1 : 0;
            hash *= FNV_PRIME;
            break;

        case EDN_TYPE_INT: {
            int64_t val = value->as.integer;
            for (size_t i = 0; i < sizeof(int64_t); i++) {
                hash ^= (val >> (i * 8)) & 0xFF;
                hash *= FNV_PRIME;
            }
            break;
        }

        case EDN_TYPE_BIGINT:
        case EDN_TYPE_BIGDEC: {
            exact_number_t n = exact_number(value);
            if (value->type == EDN_TYPE_BIGINT) {
                hash ^= value->as.bigint.radix;
                hash *= FNV_PRIME;
            } else {
                /* Only the hash reduces the scale modulo 2^64. A matching
                 * fingerprint still requires an exact scale comparison. */
                uint64_t scale = n.fractional_digits;
                uint64_t place = 1;
                while (n.exponent.end != n.exponent.digits) {
                    scale -= (uint64_t) next_exponent_digit(&n.exponent) * place;
                    place *= 10;
                }
                hash ^= scale;
                hash *= FNV_PRIME;
            }
            hash ^= n.negative;
            hash *= FNV_PRIME;
            int digit;
            while ((digit = next_coefficient_digit(&n)) >= 0) {
                hash ^= (unsigned) digit;
                hash *= FNV_PRIME;
            }
            break;
        }

        case EDN_TYPE_FLOAT: {
            union {
                double d;
                uint64_t u;
            } val;
            val.d = value->as.floating;

            if (isnan(val.d)) {
                val.u = 0x7FF8000000000000ULL;
            } else if (val.d == 0.0) {
                /* Normalize +0.0 and -0.0 to the same bit pattern so that
                 * equal values (per IEEE 754 ==) always hash identically. */
                val.u = 0;
            }

            for (size_t i = 0; i < sizeof(uint64_t); i++) {
                hash ^= (val.u >> (i * 8)) & 0xFF;
                hash *= FNV_PRIME;
            }
            break;
        }

#ifdef EDN_ENABLE_CLOJURE_EXTENSION
        case EDN_TYPE_RATIO: {
            for (size_t i = 0; i < sizeof(int64_t); i++) {
                hash ^= (value->as.ratio.numerator >> (i * 8)) & 0xFF;
                hash *= FNV_PRIME;
            }
            for (size_t i = 0; i < sizeof(int64_t); i++) {
                hash ^= (value->as.ratio.denominator >> (i * 8)) & 0xFF;
                hash *= FNV_PRIME;
            }
            break;
        }

        case EDN_TYPE_BIGRATIO: {
            hash ^= value->as.bigratio.numer_negative ? 1 : 0;
            hash *= FNV_PRIME;
            for (size_t i = 0; i < value->as.bigratio.numer_length; i++) {
                hash ^= (uint8_t) value->as.bigratio.numerator[i];
                hash *= FNV_PRIME;
            }
            for (size_t i = 0; i < value->as.bigratio.denom_length; i++) {
                hash ^= (uint8_t) value->as.bigratio.denominator[i];
                hash *= FNV_PRIME;
            }
            break;
        }
#endif

        case EDN_TYPE_CHARACTER:
            hash ^= value->as.character;
            hash *= FNV_PRIME;
            break;

        case EDN_TYPE_STRING: {
            if (edn_string_is_text_block(value)) {
                string_spelling_t s = string_spelling(value);
                int c;
                while ((c = next_string_byte(&s)) >= 0) {
                    hash ^= (unsigned) c;
                    hash *= FNV_PRIME;
                }
                break;
            }
            size_t len = edn_string_get_length(value);
            for (size_t i = 0; i < len; i++) {
                hash ^= (uint8_t) value->as.string.data[i];
                hash *= FNV_PRIME;
            }
            break;
        }

        case EDN_TYPE_SYMBOL:
        case EDN_TYPE_KEYWORD: {
            const char *ns, *name;
            size_t ns_len, name_len;

            if (value->type == EDN_TYPE_SYMBOL) {
                edn_symbol_get(value, &ns, &ns_len, &name, &name_len);
            } else {
                edn_keyword_get(value, &ns, &ns_len, &name, &name_len);
            }

            for (size_t i = 0; i < ns_len; i++) {
                hash ^= (uint8_t) ns[i];
                hash *= FNV_PRIME;
            }

            for (size_t i = 0; i < name_len; i++) {
                hash ^= (uint8_t) name[i];
                hash *= FNV_PRIME;
            }
            break;
        }

        case EDN_TYPE_LIST:
        case EDN_TYPE_VECTOR: {
            size_t count = value->as.list.count;
            edn_value_t** elements = value->as.list.elements;

            for (size_t i = 0; i < count; i++) {
                uint64_t elem_hash = edn_value_hash_internal(elements[i]);
                hash ^= elem_hash;
                hash *= FNV_PRIME;
            }
            break;
        }

        case EDN_TYPE_SET: {
            uint64_t set_hash = 0;
            size_t count = value->as.set.count;

            for (size_t i = 0; i < count; i++) {
                uint64_t elem_hash = edn_value_hash_internal(value->as.set.elements[i]);
                set_hash ^= elem_hash;
            }
            hash ^= set_hash;
            hash *= FNV_PRIME;
            break;
        }

        case EDN_TYPE_MAP: {
            uint64_t map_hash = 0;
            for (size_t i = 0; i < value->as.map.count; i++) {
                uint64_t key_hash = edn_value_hash_internal(value->as.map.keys[i]);
                uint64_t val_hash = edn_value_hash_internal(value->as.map.values[i]);
                uint64_t pair_hash = key_hash ^ (val_hash * FNV_PRIME);
                map_hash ^= pair_hash;
            }
            hash ^= map_hash;
            hash *= FNV_PRIME;
            break;
        }

        case EDN_TYPE_TAGGED:
            for (size_t i = 0; i < value->as.tagged.tag_length; i++) {
                hash ^= (uint8_t) value->as.tagged.tag[i];
                hash *= FNV_PRIME;
            }
            hash ^= edn_value_hash_internal(value->as.tagged.value);
            hash *= FNV_PRIME;
            break;

        case EDN_TYPE_EXTERNAL: {
            hash ^= value->as.external.type_id;
            hash *= FNV_PRIME;

            edn_external_hash_fn hash_fn = edn_external_lookup_hash(value->as.external.type_id);
            if (hash_fn) {
                hash ^= hash_fn(value->as.external.data);
                hash *= FNV_PRIME;
            } else {
                uintptr_t ptr = (uintptr_t) value->as.external.data;
                for (size_t i = 0; i < sizeof(uintptr_t); i++) {
                    hash ^= (ptr >> (i * 8)) & 0xFF;
                    hash *= FNV_PRIME;
                }
            }
            break;
        }

        default:
            break;
    }

    return hash;
}

uint64_t edn_value_hash(const edn_value_t* value) {
    uint64_t hash = edn_value_hash_internal(value);
    if (value) {
        /* Only the index fingerprint is cached. Equal fingerprints still require
         * a full comparison, including for user-supplied external hashes. */
        uint32_t fingerprint = (uint32_t) (hash ^ (hash >> 32));
        ((edn_value_t*) value)->cached_hash = fingerprint ? fingerprint : 1;
    }
    return hash;
}
