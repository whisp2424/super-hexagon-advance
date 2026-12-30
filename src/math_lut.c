#include "math_lut.h"

static u32 s_rng_state = 0x13579BDFu;

void rng_seed(u32 s) {
    s_rng_state = s ? s : 0x13579BDFu;
}

u32 rng_next(void) {
    u32 x = s_rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng_state = x;
    return x;
}

void *memset(void *dst, int c, unsigned int n) {
    u8 *p = (u8 *)dst;
    for (unsigned int i = 0; i < n; i++) p[i] = (u8)c;
    return dst;
}

void *memcpy(void *dst, const void *src, unsigned int n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (unsigned int i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
