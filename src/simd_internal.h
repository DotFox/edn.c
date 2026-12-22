#ifndef EDN_SIMD_INTERNAL_H
#define EDN_SIMD_INTERNAL_H

#include <stdint.h>

#if defined(_MSC_VER)
#include <intrin.h>

static inline int msvc_ctz(unsigned int mask) {
    unsigned long index;
    return _BitScanForward(&index, mask) ? (int) index : 32;
}
#define CTZ(x) msvc_ctz(x)
#else
#define CTZ(x) __builtin_ctz(x)
#endif

#if defined(__wasm__) && defined(__wasm_simd128__)
#include <wasm_simd128.h>
#elif defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>

/* Produce a 16-bit mask from a uint8x16_t, assuming lanes are 0x00 or 0xFF. */
static inline uint16_t edn_neon_movemask_u8(uint8x16_t input) {
    static const uint8x16_t bitmask = {1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128};

    uint8x16_t tmp = vandq_u8(input, bitmask);

    uint8x8_t lo = vget_low_u8(tmp);
    uint8x8_t hi = vget_high_u8(tmp);

    uint16_t lo_mask = (uint16_t) vaddv_u8(lo);
    uint16_t hi_mask = (uint16_t) vaddv_u8(hi);

    return (uint16_t) (lo_mask | (hi_mask << 8));
}
#elif (defined(__x86_64__) || defined(_M_X64)) && !defined(_MSC_VER)
#include <emmintrin.h>
#endif

#endif
