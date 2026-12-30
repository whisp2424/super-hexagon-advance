#ifndef MATH_LUT_H
#define MATH_LUT_H

#include "gba.h"

/* Angles are 0..511 (512 = full circle 2*pi, mask = 0x1FF) */
#define ANGLE_MASK 511
#define ANGLE_MAX  512
#define FX_SHIFT   12
#define FX_ONE     (1 << FX_SHIFT)

extern const s16 g_sin_lut[512];
extern const u16 g_rcp_lut[513]; /* g_rcp_lut[n] = (1 << 16) / n for n=1..512 */

static inline s32 fx_sin(int a) { return g_sin_lut[a & ANGLE_MASK]; }
static inline s32 fx_cos(int a) { return g_sin_lut[(a + 128) & ANGLE_MASK]; }

static inline s32 fx_mul(s32 a, s32 b) {
    return (a * b) >> FX_SHIFT;
}

static inline s32 fx_mul_wide(s32 a, s32 b) {
    return (s32)(((s64)a * (s64)b) >> FX_SHIFT);
}

/* Fast integer division using small reciprocal table where possible */
static inline s32 fast_div_pos_den(s32 num, int den) {
    if (den <= 0) return 0;
    if (den <= 256) {
        return (s32)(((s64)num * (s64)g_rcp_lut[den]) >> 16);
    }
    return num / den;
}

/* Xorshift32 PRNG */
u32 rng_next(void);
void rng_seed(u32 s);
static inline int rng_range(int n) {
    if (n <= 1) return 0;
    return (int)(rng_next() % (u32)n);
}

static inline int iabs_val(int x) { return x < 0 ? -x : x; }
static inline int iclamp(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }

#endif
