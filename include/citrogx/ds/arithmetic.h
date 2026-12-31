/* Native integer arithmetic for DS ports. C99 and C++.
 * All shifts that can lose a sign bit use unsigned arithmetic.
 * The VFP supplies an estimate. Integer products determine the result.
 */
#ifndef CITROGX_DS_ARITHMETIC_H
#define CITROGX_DS_ARITHMETIC_H

#include <math.h>
#include <stdint.h>

typedef struct {
    int64_t quotient;
    int64_t remainder;
} CgxDsDivision;

/* Interpret the low word as a two's-complement signed integer. */
static inline int32_t cgxDsWord(uint32_t bits) {
    return bits <= INT32_MAX ? (int32_t)bits : -1 - (int32_t)(~bits);
}

/* Converting the two words separately uses the ARM11's 32-bit VFP inputs. */
static inline double cgxDsUnsignedDouble(uint64_t value) {
    return (double)(uint32_t)(value >> 32) * 4294967296.0 + (double)(uint32_t)value;
}

/* Truncate toward zero. Return zero and leave both outputs unchanged if
 * either operand has magnitude >= 2^61, the quotient estimate has magnitude
 * >= 2^53, or the divisor is zero. Supply two distinct output words. */
static inline int cgxDsTryDivide(int64_t n, int64_t d, int64_t* quotient, int64_t* remainder) {
    const uint64_t a = n < 0 ? 0 - (uint64_t)n : (uint64_t)n;
    const uint64_t b = d < 0 ? 0 - (uint64_t)d : (uint64_t)d;
    if (!b || ((a | b) >> 61)) {
        return 0;
    }
    const double estimate = cgxDsUnsignedDouble(a) / cgxDsUnsignedDouble(b);
    if (!(estimate < 9007199254740992.0)) {
        return 0;
    }
    uint64_t q = estimate < 4294967296.0 ? (uint32_t)estimate : (uint64_t)estimate;
    /* The product is close to a, with room for rounding in either direction.
     * Correct until q*b <= a < (q+1)*b without a second divide. */
    uint64_t product = q * b;
    while (product > a) {
        product -= b;
        --q;
    }
    while (a - product >= b) {
        product += b;
        ++q;
    }
    *quotient = (n < 0) != (d < 0) ? -(int64_t)q : (int64_t)q;
    *remainder = n < 0 ? -(int64_t)(a - product) : (int64_t)(a - product);
    return 1;
}

/* Full-width result. Division by zero preserves n as the remainder.
 * The one unrepresentable positive quotient wraps to INT64_MIN. */
static inline CgxDsDivision cgxDsDivide(int64_t n, int64_t d) {
    CgxDsDivision result;
    if (!d) {
        result.quotient = n < 0 ? 1 : -1;
        result.remainder = n;
    } else if (n == INT64_MIN && d == -1) {
        result.quotient = INT64_MIN;
        result.remainder = 0;
    } else if (n >= INT32_MIN && n <= INT32_MAX && d >= INT32_MIN && d <= INT32_MAX &&
               !(n == INT32_MIN && d == -1)) {
        result.quotient = (int32_t)n / (int32_t)d;
        result.remainder = (int32_t)n % (int32_t)d;
    } else if (!cgxDsTryDivide(n, d, &result.quotient, &result.remainder)) {
        result.quotient = n / d;
        result.remainder = n % d;
    }
    return result;
}

/* Integer floor of sqrt(value). The rounded double can reach 2^32
 * for UINT64_MAX, so bound the value before converting it. */
static inline uint32_t cgxDsSqrt(uint64_t value) {
    const double estimate = sqrt(cgxDsUnsignedDouble(value));
    uint32_t root = estimate < 4294967296.0 ? (uint32_t)estimate : UINT32_MAX;
    if ((uint64_t)root * root > value) {
        return root - 1;
    }
    if (root != UINT32_MAX && (uint64_t)(root + 1u) * (root + 1u) <= value) {
        return root + 1;
    }
    return root;
}

/* Keep the low 32 bits after truncation of a 20.12 quotient. */
static inline int32_t cgxDsDivideQ12(int32_t numerator, int32_t denominator) {
    const CgxDsDivision value = cgxDsDivide((int64_t)numerator * 4096, denominator);
    return cgxDsWord((uint32_t)value.quotient);
}

/* A separate operation for the 32.32 divide followed by a rounded read.
 * The bias is added modulo 2^64. Halfway cases round toward positive infinity. */
static inline int32_t cgxDsRoundQ32ToQ12(int64_t value) {
    return cgxDsWord((uint32_t)(((uint64_t)value + 0x80000u) >> 20));
}

/* Accumulate signed products modulo 2^64, then take bits 12 through 43.
 * For a rounded product, add 0x800 to the accumulator before the read. */
static inline uint64_t cgxDsProduct(int32_t a, int32_t b) {
    return (uint64_t)((int64_t)a * b);
}

static inline int32_t cgxDsFixed12(uint64_t accumulator) {
    return cgxDsWord((uint32_t)(accumulator >> 12));
}

static inline uint64_t cgxDsLengthSquared3(const int32_t* v) {
    return cgxDsProduct(v[0], v[0]) + cgxDsProduct(v[1], v[1]) + cgxDsProduct(v[2], v[2]);
}

/* Rounded length as produced by a doubled input and a signed 32-bit
 * arithmetic right shift. Preserve both the 64-bit and 32-bit wraps. */
static inline int32_t cgxDsRoundedLength(uint64_t squared) {
    const uint32_t word = cgxDsSqrt(squared << 2) + 1u;
    return cgxDsWord((word >> 1) | (word & 0x80000000u));
}

#endif
