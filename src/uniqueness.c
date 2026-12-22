/**
 * EDN.C - Uniqueness checking
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "edn_internal.h"

static edn_collection_index_t unindexed = {0};

static bool edn_value_has_consistent_hash(const edn_value_t* value) {
    if (value == NULL) {
        return false;
    }
    switch (value->type) {
        case EDN_TYPE_EXTERNAL:
            return edn_external_lookup_hash(value->as.external.type_id) != NULL;
        case EDN_TYPE_LIST:
        case EDN_TYPE_VECTOR:
        case EDN_TYPE_SET:
            for (size_t i = 0; i < value->as.list.count; i++) {
                if (!edn_value_has_consistent_hash(value->as.list.elements[i])) {
                    return false;
                }
            }
            return true;
        case EDN_TYPE_MAP:
            for (size_t i = 0; i < value->as.map.count; i++) {
                if (!edn_value_has_consistent_hash(value->as.map.keys[i]) ||
                    !edn_value_has_consistent_hash(value->as.map.values[i])) {
                    return false;
                }
            }
            return true;
        case EDN_TYPE_TAGGED:
            return edn_value_has_consistent_hash(value->as.tagged.value);
        default:
            return true;
    }
}

static bool edn_has_duplicates_linear(edn_value_t** elements, size_t count) {
    for (size_t i = 0; i < count; i++) {
        for (size_t j = i + 1; j < count; j++) {
            if (edn_value_equal(elements[i], elements[j])) {
                return true;
            }
        }
    }
    return false;
}

static bool edn_has_duplicates_sorted(edn_value_t** elements, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (elements[i] == NULL) {
            continue;
        }
        switch (elements[i]->type) {
            case EDN_TYPE_LIST:
            case EDN_TYPE_VECTOR:
            case EDN_TYPE_MAP:
            case EDN_TYPE_SET:
            case EDN_TYPE_TAGGED:
            case EDN_TYPE_EXTERNAL:
                return edn_has_duplicates_linear(elements, count);
            default:
                break;
        }
    }

    if (count > SIZE_MAX / sizeof(edn_value_t*)) {
        return edn_has_duplicates_linear(elements, count);
    }
    edn_value_t** temp = malloc(count * sizeof(edn_value_t*));
    if (temp == NULL) {
        return edn_has_duplicates_linear(elements, count);
    }

    memcpy(temp, elements, count * sizeof(edn_value_t*));
    qsort(temp, count, sizeof(edn_value_t*), edn_value_compare);

    bool has_dups = false;
    for (size_t i = 0; i < count - 1; i++) {
        if (edn_value_equal(temp[i], temp[i + 1])) {
            has_dups = true;
            break;
        }
    }

    free(temp);
    return has_dups;
}

/* External equality can change when a type is re-registered. Such keys may
 * use a temporary table for duplicate detection but never a retained index. */
edn_collection_index_t* edn_build_index(edn_arena_t* arena, edn_value_t* const* keys, size_t count,
                                        bool* duplicate) {
    if (count > SIZE_MAX / 2) {
        return &unindexed;
    }
    size_t capacity = 32;
    while (capacity < count * 2) {
        if (capacity > SIZE_MAX / 2) {
            return &unindexed;
        }
        capacity *= 2;
    }
    size_t width = count <= UINT16_MAX ? sizeof(uint16_t) : sizeof(size_t);
    if (capacity > (SIZE_MAX - sizeof(edn_collection_index_t)) / width) {
        return &unindexed;
    }
    for (size_t i = 0; i < count; i++) {
        if (arena ? !edn_value_can_index(keys[i], 0) : !edn_value_has_consistent_hash(keys[i])) {
            return &unindexed;
        }
    }

    size_t bytes = sizeof(edn_collection_index_t) + capacity * width;
    edn_collection_index_t* index = arena ? edn_arena_alloc(arena, bytes) : malloc(bytes);
    if (!index) {
        return &unindexed;
    }
    index->capacity = capacity;
    memset(index + 1, 0, capacity * width);
    for (size_t i = 0; i < count; i++) {
        uint32_t hash = edn_index_hash(keys[i]);
        size_t slot = hash & (capacity - 1);
        size_t position;
        while ((position = edn_index_slot(index, count, slot)) != 0) {
            if (duplicate && edn_index_hash(keys[position - 1]) == hash &&
                edn_value_equal(keys[position - 1], keys[i])) {
                *duplicate = true;
                return index;
            }
            slot = (slot + 1) & (capacity - 1);
        }
        if (count <= UINT16_MAX) {
            ((uint16_t*) (index + 1))[slot] = (uint16_t) (i + 1);
        } else {
            ((size_t*) (index + 1))[slot] = i + 1;
        }
    }
    return index;
}

bool edn_has_duplicates(edn_value_t** elements, size_t count) {
    if (count <= EDN_LINEAR_THRESHOLD) {
        return edn_has_duplicates_linear(elements, count);
    }
    bool duplicate = false;
    edn_collection_index_t* temp = edn_build_index(NULL, elements, count, &duplicate);
    if (temp == &unindexed) {
        return edn_has_duplicates_sorted(elements, count);
    }
    free(temp);
    return duplicate;
}

bool edn_collection_has_duplicates(edn_value_t* collection) {
    bool map = collection->type == EDN_TYPE_MAP;
    size_t count = map ? collection->as.map.count : collection->as.set.count;
    edn_value_t** keys = map ? collection->as.map.keys : collection->as.set.elements;
    if (count <= EDN_LINEAR_THRESHOLD) {
        return edn_has_duplicates_linear(keys, count);
    }
    bool duplicate = false;
    edn_collection_index_t** index = map ? &collection->as.map.index : &collection->as.set.index;
    *index = edn_build_index(collection->arena, keys, count, &duplicate);
    if (*index == &unindexed) {
        return edn_has_duplicates(keys, count);
    }
    return duplicate;
}
