// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// See tpk_raster.h. How a band is drawn:
//  - Solid faces first, from the last in the list to the first. A game that lists from far to near has
//    most of what will be hidden hidden already, and that costs a compare a pixel. Then faces with holes, blended ones
//    and those that add, in the order of the list.
//  - A face in a band is cut at every 16th column of the picture. u, v and the light are worked out at the four corners
//    of such a block and are linear between them. When a face is seen at so sharp an angle that this would show, its
//    lines are taken in halves, down to one line. In a line of a block: the depth, 16 texels into a buffer, and the
//    light over all of them at once (8 a time with the P4's vector instructions).
//  - Depth is 1/w in 32 bits with a fixed point. A bit for each pixel says that no solid face was there yet: then
//    nothing is compared.
#include "tpk_raster.h"

#include <string.h>

// Local arrays that are filled before they are read: a game may be built with -ftrivial-auto-var-init=zero
#if defined(__has_attribute)
#if __has_attribute(uninitialized)
#define NOINIT __attribute__((uninitialized))
#endif
#endif
#ifndef NOINIT
#define NOINIT
#endif

#define AL static inline __attribute__((always_inline))

constexpr int MAX_LINES = 12;      // of a band
constexpr int32_t RANGE = 1 << 28; // of the depth, with eight in a picture
constexpr int MAX_PASS = 7;

struct Plane { // value at (x, y) of something that is linear on the screen
    float dx, dy, c;
    float at(float x, float y) const { return c + dx * x + dy * y; }
};
enum { SOLID, KEY, BLEND, ADD };
typedef struct tpk_raster_poly Poly;
typedef struct tpk_raster_rows Rows;
typedef struct tpk_raster_edge Edge;
typedef tpk_raster_list_t List;
typedef tpk_raster_band_t Band;
typedef tpk_raster_counts_t Counts;
struct tpk_raster_poly {
    const uint16_t *tex, *lm;
    uint16_t first, flat;       // corner, colour without a texture
    uint8_t nv, kind, alpha;    // alpha: 0 to 255
    uint8_t us, vs, lw, levels; // log2 of the sizes, number of mip levels
    bool a4444, depth, holes;   // holes: a texel of 1555 without its top bit is not drawn
    Plane q, u, v;              // 1/w, u/w, v/w
    Plane l[3];                 // with a lightmap its u/w and v/w, else red, green, blue
    int32_t base;               // of the depth: that of its pass
    int16_t x0, x1;             // columns of its window
};
struct tpk_raster_edge { // from a corner to the next: x at the middle of a line
    float x, y, slope;
};
struct tpk_raster_rows {
    int16_t top, bottom;
};

namespace {
AL float absf(float f) { return __builtin_fabsf(f); }
AL int imin(int a, int b) { return a < b ? a : b; }
AL int imax(int a, int b) { return a > b ? a : b; }
#ifdef __riscv // one instruction each, where fminf() is a call
AL float least(float a, float b) {
    __asm__("fmin.s %0, %1, %2" : "=f"(a) : "f"(a), "f"(b));
    return a;
}
AL float most(float a, float b) {
    __asm__("fmax.s %0, %1, %2" : "=f"(a) : "f"(a), "f"(b));
    return a;
}
#else
AL float least(float a, float b) { return a < b ? a : b; }
AL float most(float a, float b) { return a > b ? a : b; }
#endif
AL float within(float f, float a, float b) { return least(most(f, a), b); }
AL float unit(float f) { return within(f, 0, 1); }
AL int up(float f) { // ceil
    const int i = (int)f;
    return i + ((float)i < f);
}
int log2of(int n) {
    int k = 0;
    while ((2 << k) <= n)
        k++;
    return k;
}
const float part_of[17] = {0,       1.f,      1.f / 2,  1.f / 3,  1.f / 4,  1.f / 5,  1.f / 6,  1.f / 7, 1.f / 8,
                           1.f / 9, 1.f / 10, 1.f / 11, 1.f / 12, 1.f / 13, 1.f / 14, 1.f / 15, 1.f / 16};

// ---- light over texels ----
// t: 1555. out: 565. l: r, dr, g, dg, b, db, then 8 dr, 8 dg, 8 db; 16384 is full light, for blue 8192.
AL void lit_c(uint16_t *out, const uint16_t *t, const int16_t *l) {
    for (int i = 0; i < 16; i++) {
        const uint32_t r = (uint16_t)(l[0] + i * l[1]), g = (uint16_t)(l[2] + i * l[3]),
                       b = (uint16_t)(l[4] + i * l[5]);
        out[i] = (uint16_t)(((t[i] & 0x7c00) * r >> 13 & 0xf800) | ((t[i] & 0x3e0) * g >> 13 & 0x7e0) |
                            (t[i] & 31) * b >> 13);
    }
}
// Sixteen pixels of a texture with light. No step passes the ends of 16 bits, so it does not matter whether an
// instruction wraps there or stops.
struct alignas(16) Shade {
    int16_t r, dr, g, dg, b, db; // light in the first lane, 16384 is full (blue 8192); its step times 8
    int16_t du, dv;              // steps in the texture, 1/32768 of its width and height
    int16_t u, v;                // place of the first lane, 0 to 4095 (v of 256 x 256 texels: all twice as large)
    uint16_t odd, odd_to, umask, uto, vmask, vto; // from u and v to the place of a pair of texels, and which of the two
    const uint16_t *tex;
};
// halves: 1 for the first eight, 2 for the last eight, 3 for both
AL void shade_c(uint16_t *out, uint16_t *texel, const Shade &j, int halves) {
    for (int i = halves & 1 ? 0 : 8; i < (halves & 2 ? 16 : 8); i++) {
        const int u = j.u + (j.du * i >> 3), v = j.v + (j.dv * i >> 3);
        const uint32_t pair = ((u & j.umask) * j.uto >> 13) | ((uint32_t)(v & j.vmask) * j.vto >> 13);
        const unsigned t = texel[i] = j.tex[pair * 2 + ((u & j.odd) != 0)];
        const uint32_t r = j.r + (j.dr * i >> 3), g = j.g + (j.dg * i >> 3), b = j.b + (j.db * i >> 3);
        out[i] = (uint16_t)(((t & 0x7c00) * r >> 13 & 0xf800) | ((t & 0x3e0) * g >> 13 & 0x7e0) | (t & 31) * b >> 13);
    }
}
// c over d, both 565. a: the weight of c, 0 to 32, one for each pixel. Rounded, or many layers of smoke would turn
// yellow.
AL void over_c(uint16_t *d, const uint16_t *c, const uint16_t *a) {
    for (int i = 0; i < 16; i++) {
        const uint32_t m = a[i], o = 32 - m;
        d[i] = (uint16_t)(((((c[i] & 0xf800) * m >> 5) + ((d[i] & 0xf800) * o >> 5) + 0x400) & 0xf800) |
                          ((((c[i] & 0x7e0) * m >> 5) + ((d[i] & 0x7e0) * o >> 5) + 16) & 0x7e0) |
                          ((c[i] & 31) * m + (d[i] & 31) * o + 16) >> 5);
    }
}
// c added to d, both 565: each colour stops at its full value
AL void plus_c(uint16_t *d, const uint16_t *c) {
    for (int i = 0; i < 16; i++) {
        const int r = (c[i] >> 11) + (d[i] >> 11), g = (c[i] >> 5 & 63) + (d[i] >> 5 & 63),
                  b = (c[i] & 31) + (d[i] & 31);
        d[i] = (uint16_t)(imin(r, 31) << 11 | imin(g, 63) << 5 | imin(b, 31));
    }
}
#ifdef __riscv
bool vectors = true;
// From vec_lit_p() of tanmatsu-quake3 (README.md), for texels of 1555
AL void lit_p(uint16_t *out, const uint16_t *t, const int16_t *l) {
    static const uint16_t table[16]
        __attribute__((aligned(16))) = {0, 1, 2, 3, 4, 5, 6, 7, 0x7c00, 0xf800, 0x3e0, 0x7e0, 0x1f, 0, 0, 0};
    const uint16_t *m = table;
    int sar = 0;
#define LIT8                                                                                                           \
    "esp.vld.128.ip q0, %[t], 16\n"                                                                                    \
    "esp.vldbc.16.ip q7, %[m], 2\n esp.andq q4, q0, q7\n esp.vldbc.16.ip q7, %[m], 2\n"                                \
    "esp.vmul.u16 q4, q4, q1\n esp.vldbc.16.ip q6, %[m], 2\n esp.andq q5, q0, q6\n"                                    \
    "esp.andq q4, q4, q7\n esp.vmul.u16 q5, q5, q2\n esp.vldbc.16.ip q7, %[m], 2\n"                                    \
    "esp.vldbc.16.ip q6, %[m], -8\n esp.andq q5, q5, q7\n esp.andq q6, q0, q6\n"                                       \
    "esp.orq q4, q4, q5\n esp.vmul.u16 q6, q6, q3\n esp.orq q4, q4, q6\n esp.vst.128.ip q4, %[out], 16\n"
    __asm__ volatile("esp.movx.w.sar %[sar]\n"
                     "esp.vld.128.ip q7, %[m], 16\n"
                     "esp.vldbc.16.ip q1, %[l], 2\n esp.vldbc.16.ip q4, %[l], 2\n"
                     "esp.vldbc.16.ip q2, %[l], 2\n esp.vldbc.16.ip q5, %[l], 2\n"
                     "esp.vldbc.16.ip q3, %[l], 2\n esp.vldbc.16.ip q6, %[l], 2\n"
                     "esp.vmul.s16 q4, q4, q7\n esp.vmul.s16 q5, q5, q7\n esp.vmul.s16 q6, q6, q7\n"
                     "esp.vadd.s16 q1, q1, q4\n esp.vadd.s16 q2, q2, q5\n esp.vadd.s16 q3, q3, q6\n"
                     "li %[sar], 13\n esp.movx.w.sar %[sar]\n" LIT8
                     "esp.vldbc.16.ip q4, %[l], 2\n esp.vldbc.16.ip q5, %[l], 2\n esp.vldbc.16.ip q6, %[l], 2\n"
                     "esp.vadd.s16 q1, q1, q4\n esp.vadd.s16 q2, q2, q5\n esp.vadd.s16 q3, q3, q6\n" LIT8
                     : [out] "+cr"(out), [t] "+cr"(t), [l] "+cr"(l), [m] "+cr"(m), [sar] "+cr"(sar)
                     :
                     : "memory");
#undef LIT8
}
// The same with the vector instructions. How to load eight texels at once: badge/SimdRow.S of tanmatsu-unreal.
template <bool KEEP> AL void shade_p(uint16_t *out, uint16_t *texel, const Shade &job, int halves) {
    static const uint16_t table[24] __attribute__((aligned(16))) = {
        0,        1 << 10,  2 << 10,  3 << 10,  4 << 10,  5 << 10, 6 << 10, 7 << 10, 8 << 10, 9 << 10, 10 << 10,
        11 << 10, 12 << 10, 13 << 10, 14 << 10, 15 << 10, 0x7c00,  0xf800,  0x3e0,   0x7e0,   0x1f};
    const uint16_t *lane = table, *m = table + 16;
    const int16_t *j = &job.r;
    const uint16_t *tex = job.tex;
    if (!(halves & 1))
        lane += 8, out += 8, texel += 8;
#define SHADE8(KEEP_IT, BACK)                                                                                          \
    "esp.vld.128.ip q7, %[lane], 16\n"                                                                                 \
    "esp.vldbc.16.ip q2, %[j], 2\n esp.vldbc.16.ip q3, %[j], 2\n" /* du dv */                                          \
    "esp.vmul.s16 q2, q2, q7\n esp.vldbc.16.ip q0, %[j], 2\n"     /* u */                                              \
    "esp.vmul.s16 q3, q3, q7\n esp.vldbc.16.ip q1, %[j], 2\n"     /* v */                                              \
    "esp.vadd.s16 q0, q0, q2\n esp.vldbc.16.ip q4, %[j], 2\n"     /* odd */                                            \
    "esp.vadd.s16 q1, q1, q3\n esp.vldbc.16.ip q5, %[j], 2\n"     /* odd_to */                                         \
    "esp.andq q4, q0, q4\n esp.vldbc.16.ip q6, %[j], 2\n"         /* umask */                                          \
    "esp.vmul.u16 q4, q4, q5\n esp.vldbc.16.ip q5, %[j], 2\n"     /* uto */                                            \
    "esp.andq q0, q0, q6\n esp.vldbc.16.ip q6, %[j], 2\n"         /* vmask */                                          \
    "esp.vmul.u16 q0, q0, q5\n esp.vldbc.16.ip q5, %[j], -30\n"   /* vto, back to r */                                 \
    "esp.andq q1, q1, q6\n esp.vmul.u16 q1, q1, q5\n esp.zero.q q5\n esp.vzip.16 q4, q5\n esp.orq q0, q0, q1\n"        \
    "esp.ldxq.32 q1, q0, %[tex], 0, 0\n esp.ldxq.32 q1, q0, %[tex], 1, 1\n"                                            \
    "esp.ldxq.32 q1, q0, %[tex], 2, 2\n esp.ldxq.32 q1, q0, %[tex], 3, 3\n"                                            \
    "esp.ldxq.32 q2, q0, %[tex], 0, 4\n esp.ldxq.32 q2, q0, %[tex], 1, 5\n"                                            \
    "esp.ldxq.32 q2, q0, %[tex], 2, 6\n esp.ldxq.32 q2, q0, %[tex], 3, 7\n"                                            \
    "esp.vsrd.32 q1, q1, q4\n esp.vsrd.32 q2, q2, q5\n esp.vldbc.16.ip q3, %[j], 2\n esp.vldbc.16.ip q4, %[j], 2\n"    \
    "esp.vunzip.16 q1, q2\n esp.vmul.s16 q4, q4, q7\n esp.vldbc.16.ip q0, %[m], 2\n" KEEP_IT                           \
    "esp.vldbc.16.ip q5, %[j], 2\n esp.vadd.s16 q3, q3, q4\n esp.andq q0, q1, q0\n esp.vldbc.16.ip q6, %[j], 2\n"      \
    "esp.vmul.u16 q0, q0, q3\n esp.vldbc.16.ip q2, %[m], 2\n esp.vmul.s16 q6, q6, q7\n esp.vldbc.16.ip q3, %[m], 2\n"  \
    "esp.andq q0, q0, q2\n esp.vadd.s16 q5, q5, q6\n esp.andq q3, q1, q3\n esp.vldbc.16.ip q4, %[j], 2\n"              \
    "esp.vmul.u16 q3, q3, q5\n esp.vldbc.16.ip q2, %[m], 2\n esp.vldbc.16.ip q6, %[j], " BACK "\n"                     \
    "esp.andq q3, q3, q2\n esp.vmul.s16 q6, q6, q7\n esp.vldbc.16.ip q5, %[m], -8\n esp.orq q0, q0, q3\n"              \
    "esp.vadd.s16 q4, q4, q6\n esp.andq q1, q1, q5\n esp.vmul.u16 q1, q1, q4\n esp.orq q0, q0, q1\n"                   \
    "esp.vst.128.ip q0, %[out], 16\n"
#define KEEP8 "esp.vst.128.ip q1, %[texel], 16\n"
    if (KEEP)
        __asm__ volatile("esp.movx.w.sar %[sar]\n addi %[j], %[j], 12\n" SHADE8(KEEP8, "2") "beqz %[two], 1f\n" SHADE8(
                             KEEP8, "2") "1:\n"
                         : [out] "+cr"(out), [texel] "+cr"(texel), [j] "+cr"(j), [m] "+cr"(m), [lane] "+cr"(lane)
                         : [tex] "cr"(tex), [sar] "cr"(13), [two] "r"(halves == 3)
                         : "memory");
    else
        __asm__ volatile(
            "esp.movx.w.sar %[sar]\n addi %[j], %[j], 12\n" SHADE8("", "2") "beqz %[two], 1f\n" SHADE8("", "2") "1:\n"
            : [out] "+cr"(out), [j] "+cr"(j), [m] "+cr"(m), [lane] "+cr"(lane)
            : [tex] "cr"(tex), [sar] "cr"(13), [two] "r"(halves == 3)
            : "memory");
#undef SHADE8
#undef KEEP8
}
template <bool KEEP> AL void shade(uint16_t *out, uint16_t *texel, const Shade &j, int halves) {
    vectors ? shade_p<KEEP>(out, texel, j, halves) : shade_c(out, texel, j, halves);
}
// The light and the steps of the next line
AL void next_line(Shade &j, const Shade &add) {
    void *to = &j;
    const void *from = &add;
    __asm__ volatile("esp.vld.128.ip q0, %[to], 0\n esp.vld.128.ip q1, %[from], 0\n esp.vadd.s16 q0, q0, q1\n"
                     "esp.vst.128.ip q0, %[to], 0\n"
                     : [to] "+cr"(to), [from] "+cr"(from)
                     :
                     : "memory");
}
AL void over_p(uint16_t *d, const uint16_t *c, const uint16_t *a) {
    static const uint16_t table[9] __attribute__((aligned(16))) = {32, 0xf800, 0x400, 0x7e0, 16, 0x1f, 1024, 16, 1};
    const uint16_t *m = table;
#define PART                                                                                                           \
    "esp.vldbc.16.ip q7, %[m], 2\n esp.andq q5, q0, q7\n esp.andq q6, q1, q7\n esp.vmul.u16 q5, q5, q2\n"              \
    "esp.vmul.u16 q6, q6, q3\n esp.vadd.u16 q5, q5, q6\n esp.vldbc.16.ip q6, %[m], 2\n esp.vadd.u16 q5, q5, q6\n"      \
    "esp.andq q5, q5, q7\n"
#define OVER8                                                                                                          \
    "esp.vldbc.16.ip q3, %[m], 2\n esp.vld.128.ip q0, %[c], 16\n esp.vld.128.ip q1, %[d], 0\n"                         \
    "esp.vld.128.ip q2, %[a], 16\n esp.vsub.s16 q3, q3, q2\n" PART "esp.orq q4, q5, q5\n" PART "esp.orq q4, q4, q5\n"  \
    "esp.vldbc.16.ip q7, %[m], 2\n esp.andq q0, q0, q7\n esp.andq q1, q1, q7\n esp.vldbc.16.ip q7, %[m], 2\n"          \
    "esp.vmul.u16 q2, q2, q7\n esp.vmul.u16 q3, q3, q7\n esp.vmul.u16 q0, q0, q2\n esp.vmul.u16 q1, q1, q3\n"          \
    "esp.vldbc.16.ip q7, %[m], 2\n esp.vadd.u16 q0, q0, q1\n esp.vadd.u16 q0, q0, q7\n"                                \
    "esp.vldbc.16.ip q7, %[m], -16\n esp.vmul.u16 q0, q0, q7\n esp.orq q4, q4, q0\n esp.vst.128.ip q4, %[d], 16\n"
    __asm__ volatile("esp.movx.w.sar %[sar]\n" OVER8 OVER8
                     : [d] "+cr"(d), [c] "+cr"(c), [a] "+cr"(a), [m] "+cr"(m)
                     : [sar] "cr"(5)
                     : "memory");
#undef OVER8
#undef PART
}
// No sum passes the ends of 16 bits: red is halved first and doubled after
AL void plus_p(uint16_t *d, const uint16_t *c) {
    static const uint16_t table[7] __attribute__((aligned(16))) = {0xf800, 16, 0x7c00, 0x7e0, 0x7e0, 0x1f, 0x1f};
    const uint16_t *m = table;
#define PLUS8                                                                                                          \
    "esp.vldbc.16.ip q7, %[m], 2\n esp.vld.128.ip q0, %[c], 16\n esp.vld.128.ip q1, %[d], 0\n"                         \
    "esp.andq q2, q0, q7\n esp.vldbc.16.ip q6, %[m], 2\n esp.andq q3, q1, q7\n esp.vmul.u16 q2, q2, q6\n"              \
    "esp.vmul.u16 q3, q3, q6\n esp.vldbc.16.ip q7, %[m], 2\n esp.vadd.u16 q2, q2, q3\n esp.vmin.u16 q2, q2, q7\n"      \
    "esp.vldbc.16.ip q7, %[m], 2\n esp.vadd.u16 q4, q2, q2\n"                                                          \
    "esp.andq q2, q0, q7\n esp.andq q3, q1, q7\n esp.vldbc.16.ip q7, %[m], 2\n esp.vadd.u16 q2, q2, q3\n"              \
    "esp.vmin.u16 q2, q2, q7\n esp.vldbc.16.ip q7, %[m], 2\n esp.orq q4, q4, q2\n"                                     \
    "esp.andq q2, q0, q7\n esp.andq q3, q1, q7\n esp.vldbc.16.ip q7, %[m], -12\n esp.vadd.u16 q2, q2, q3\n"            \
    "esp.vmin.u16 q2, q2, q7\n esp.orq q4, q4, q2\n esp.vst.128.ip q4, %[d], 16\n"
    __asm__ volatile("esp.movx.w.sar %[sar]\n" PLUS8 PLUS8
                     : [d] "+cr"(d), [c] "+cr"(c), [m] "+cr"(m)
                     : [sar] "cr"(5)
                     : "memory");
#undef PLUS8
}
AL void plus(uint16_t *d, const uint16_t *c) { vectors ? plus_p(d, c) : plus_c(d, c); }
AL void over(uint16_t *d, const uint16_t *c, const uint16_t *a) { vectors ? over_p(d, c, a) : over_c(d, c, a); }
AL void lit(uint16_t *out, const uint16_t *t, const int16_t *l) { vectors ? lit_p(out, t, l) : lit_c(out, t, l); }
#else
AL void over(uint16_t *d, const uint16_t *c, const uint16_t *a) { over_c(d, c, a); }
AL void plus(uint16_t *d, const uint16_t *c) { plus_c(d, c); }
template <bool KEEP> AL void shade(uint16_t *out, uint16_t *texel, const Shade &j, int halves) {
    shade_c(out, texel, j, halves);
}
AL void next_line(Shade &j, const Shade &add) {
    for (int i = 0; i < 8; i++)
        (&j.r)[i] += (&add.r)[i];
}
AL void lit(uint16_t *out, const uint16_t *t, const int16_t *l) { lit_c(out, t, l); }
#endif

// Light of the lightmap at one point: bilinear, 0 to 15872 a colour
AL void light_at(const Poly &p, float lu, float lv, int out[3]) {
    const int n = 1 << p.lw;
    const int u = imax(0, imin((int)(lu * n * 16) - 8, (n - 1) * 16 - 1));
    const int v = imax(0, imin((int)(lv * n * 16) - 8, (n - 1) * 16 - 1));
    const uint16_t *t = p.lm + ((v >> 4) << p.lw) + (u >> 4);
    const uint32_t fu = u & 15, fv = v & 15;
    // red and blue in one word, 16 bits apart
    const uint32_t a = t[0], b = t[1], c = t[n], d = t[n + 1];
    const uint32_t w1 = fu * (16 - fv), w2 = (16 - fu) * fv, w3 = fu * fv, w0 = 256 - w1 - w2 - w3;
#define RB(x) (((x) & 0x7c00) << 6 | ((x) & 31))
    const uint32_t rb = RB(a) * w0 + RB(b) * w1 + RB(c) * w2 + RB(d) * w3;
    const uint32_t g = (a >> 5 & 31) * w0 + (b >> 5 & 31) * w1 + (c >> 5 & 31) * w2 + (d >> 5 & 31) * w3;
#undef RB
    out[0] = (rb >> 16) * 2, out[1] = g * 2, out[2] = (rb & 0xffff) * 2;
}

AL unsigned blend(unsigned c, unsigned d, unsigned a) { // a: 0 to 32
    const uint32_t x = (c | c << 16) & 0x07e0f81f, y = (d | d << 16) & 0x07e0f81f;
    const uint32_t m = ((x * a + y * (32 - a)) >> 5) & 0x07e0f81f;
    return (m | m >> 16) & 0xffff;
}
AL unsigned plus(unsigned c, unsigned d) { // one pixel
    const uint32_t s = ((c | c << 16) & 0x07e0f81f) + ((d | d << 16) & 0x07e0f81f), over = s & 0x08010020;
    const uint32_t m = (s | (over - (over >> 5)) | (over >> 6 & 0x00200000)) & 0x07e0f81f; // green has six bits
    return (m | m >> 16) & 0xffff;
}

#ifdef __riscv
#define COUNT(x, k) ((void)n)
#else
#define COUNT(x, k) (n.x += (k))
#endif

// One row without a texture
void row_flat(const Poly &p, float one, float qx, int x0, int x1, uint16_t *color, int32_t *depth, Counts &n,
              uint16_t *bare) {
    uint32_t z = (int32_t)(qx * one) + (uint32_t)p.base;
    const uint32_t dz = (int32_t)(p.q.dx * one);
    const unsigned flat = p.flat;
    if (p.kind == SOLID) {
        for (int c = x0 >> 4; c <= (x1 - 1) >> 4; c++)
            bare[c] &= ~((1u << imin(x1 - c * 16, 16)) - (1u << imax(x0 - c * 16, 0)));
        for (int x = x0; x < x1; x++, z += dz)
            if ((int32_t)z > depth[x])
                depth[x] = z, color[x] = flat, COUNT(visible, 1);
            else
                COUNT(hidden, 1);
        return;
    }
    if (p.kind == ADD) {
        for (int x = x0; x < x1; x++, z += dz)
            if (!p.depth || (int32_t)z >= depth[x])
                color[x] = plus(flat, color[x]), COUNT(blended, 1);
        return;
    }
    const unsigned a = p.alpha >> 3;
    for (int x = x0; x < x1; x++, z += dz)
        if (!p.depth || (int32_t)z >= depth[x])
            color[x] = p.alpha >= 250 ? flat : blend(flat, color[x], a), COUNT(blended, 1);
}

struct Corner {
    float w, u, v;
    int light[3];
};
AL void corner(const Poly &p, float x, float y, Corner &c, bool lightmap) {
    const float q = p.q.at(x, y), w = 1 / (q > 1e-7f ? q : 1e-7f);
    c.w = w, c.u = p.u.at(x, y) * w, c.v = p.v.at(x, y) * w;
    if (lightmap)
        light_at(p, p.l[0].at(x, y) * w, p.l[1].at(x, y) * w, c.light);
    else
        for (int i = 0; i < 3; i++)
            c.light[i] = (int)(unit(p.l[i].at(x, y)) * 16384);
    // The steps between corners are rounded: up to 36 too low at the end of a block. Below zero would be very bright.
    for (int i = 0; i < 3; i++)
        c.light[i] = imax(c.light[i], 64);
}

#ifdef __riscv
#define SIXTEEN _Pragma("GCC unroll 16")
#else
#define SIXTEEN
#endif

// Lines from to to - 1 of a face, where u, v and light are linear between the corners of blocks of 16 columns
template <int KIND>
__attribute__((noinline)) void strip(const Poly &p, float one_deep, const int16_t *left, const int16_t *right, int y0,
                                     int from, int to, int xmin, int xmax, const Band &b, int width, Counts &n) {
    NOINIT alignas(16) uint16_t texel[16];
    NOINIT alignas(16) uint16_t shaded[16];
    NOINIT alignas(16) uint16_t weight[16];
    NOINIT Corner c[4]; // left top, left bottom, right top, right bottom
    const bool lm = p.lm != nullptr;
    const int lines = to - from;
    const float ya = from + .5f, yb = to - .5f, per_line = lines > 1 ? part_of[lines - 1] : 0;
    // Outside of a face the depth and the place in the texture may pass 32 bits, and come back: sums without a sign
    const uint32_t dz = (int32_t)(p.q.dx * one_deep), dzy = (int32_t)(p.q.dy * one_deep);
    const unsigned solid_alpha = p.alpha >= 250 ? 32 : p.alpha >> 3;
    bool known = false;
    for (int base = xmin & ~15; base < xmax; base += 16) {
        const int cx0 = imax(base, xmin), cx1 = imin(base + 16, xmax), cn = cx1 - cx0;
        if (known)
            c[0] = c[2], c[1] = c[3];
        else {
            corner(p, cx0 + .5f, ya, c[0], lm);
            if (lines > 1)
                corner(p, cx0 + .5f, yb, c[1], lm);
            known = true;
        }
        corner(p, cx1 + .5f, ya, c[2], lm);
        if (lines > 1)
            corner(p, cx1 + .5f, yb, c[3], lm);
        const float per = part_of[cn];
        const float du0 = (c[2].u - c[0].u) * per, dv0 = (c[2].v - c[0].v) * per;
        float duy = 0, dvy = 0, dduy = 0, ddvy = 0;
        if (lines > 1) {
            duy = (c[1].u - c[0].u) * per_line, dvy = (c[1].v - c[0].v) * per_line;
            dduy = ((c[3].u - c[1].u) * per - du0) * per_line, ddvy = ((c[3].v - c[1].v) * per - dv0) * per_line;
        }
        // The mip level whose texels are about as large as pixels
        int level = 0;
        const uint16_t *tex = p.tex;
        if (p.levels > 1) {
            const float su = 1 << p.us, sv = 1 << p.vs;
            float rate = absf(du0) * su + absf(dv0) * sv;
            const float down = absf(lines > 1 ? duy : (p.u.dy - c[0].u * p.q.dy) * c[0].w) * su +
                               absf(lines > 1 ? dvy : (p.v.dy - c[0].v * p.q.dy) * c[0].w) * sv;
            rate = rate > down ? rate : down;
            for (; rate > 1.5f && level + 1 < p.levels; rate *= .5f)
                tex += 1 << (p.us + p.vs - 2 * level), level++;
        }
        const int us = p.us - level, vs = p.vs - level;
        const float back = base - cx0; // the lane of the first pixel, below zero
        // u and v with 16 bits behind the point: what is over a whole texture falls off
        const auto fix = [](float f) __attribute__((always_inline)) { return (int32_t)(f * 65536); };
        const auto step = [](float f, float end)
                              __attribute__((always_inline)) { return (int16_t)within(f, -end, end); };
        uint32_t u = fix(c[0].u + du0 * back), v = fix(c[0].v + dv0 * back);
        const uint32_t uy = fix(duy + dduy * back), vy = fix(dvy + ddvy * back);
        NOINIT Shade j;
        NOINIT Shade add;
        // v has 12 bits, and for 256 x 256 texels 13: the place of a pair would need a factor of 65536 otherwise
        const int vbits = us + vs == 16 ? 13 : 12;
        const float vone = 8 << vbits;
        j.du = step(du0 * 32768, 13000), j.dv = step(dv0 * vone, 13000);
        add.du = step(dduy * 32768, 2000), add.dv = step(ddvy * vone, 2000);
        j.umask = (1 << 12) - (2 << (12 - us)), j.uto = 1 << us, j.odd = 1 << (12 - us), j.odd_to = 32 << us;
        j.vmask = (1 << vbits) - (1 << (vbits - vs)), j.vto = 1 << (us + vs + 12 - vbits), j.tex = tex;
        for (int i = 0; i < 3; i++) {
            const float one = i == 2 ? .5f : 1;
            const float l0 = c[0].light[i] * one, s0 = (c[2].light[i] * one - l0) * per;
            const int s = step(s0 * 8, 8190);
            (&j.r)[i * 2] = (int)l0 + (s * (base - cx0) >> 3), (&j.r)[i * 2 + 1] = s;
            if (lines > 1) {
                const float l1 = c[1].light[i] * one, s1 = (c[3].light[i] * one - l1) * per;
                const int e = step(s1 * 8, 8190);
                const float l2 = (int)l1 + (e * (base - cx0) >> 3);
                (&add.r)[i * 2] = (int16_t)((l2 - (&j.r)[i * 2]) * per_line);
                (&add.r)[i * 2 + 1] = (int16_t)((e - s) * per_line);
            } else
                (&add.r)[i * 2] = (&add.r)[i * 2 + 1] = 0;
        }
        uint32_t zl = (int32_t)(p.q.at(base + .5f, ya) * one_deep) + (uint32_t)p.base; // in the first lane
        uint16_t *color = b.color + (from - y0) * width + base;
        int32_t *depth = b.depth + (from - y0) * width + base;
        uint16_t *bare = b.bare + (from - y0) * (width >> 4) + (base >> 4);
        for (int y = from; y < to;
             y++, color += width, depth += width, bare += width >> 4, zl += dzy, u += uy, v += vy, next_line(j, add)) {
            const int a = imax(left[y - y0] - base, 0), e = imin(right[y - y0] - base, 16);
            if (a >= e)
                continue;
            COUNT(pieces, 1);
            const uint32_t want = (1u << e) - (1u << a);
            uint32_t mask;
            uint32_t z = zl + dz * a;
            if (KIND == SOLID) {
                const uint32_t free = *bare;
                *bare = free & ~want;
                if ((free & want) == want) {
                    mask = want;
                    int32_t *d = depth + a;
                    if (want == 0xffff) {
                        SIXTEEN for (int i = 0; i < 16; i++) d[i] = z, z += dz;
                    } else
                        for (int32_t *const stop = depth + e; d != stop; d++, z += dz)
                            *d = z;
                } else {
                    mask = 0;
                    for (int i = a; i < e; i++, z += dz)
                        if ((int32_t)z > depth[i])
                            depth[i] = z, mask |= 1u << i;
                }
            } else if (p.depth) {
                mask = 0;
                for (int i = a; i < e; i++, z += dz)
                    if ((int32_t)z >= depth[i])
                        mask |= 1u << i;
            } else
                mask = want;
#ifndef __riscv
            {
                const int seen = __builtin_popcount(mask);
                (KIND == SOLID ? n.visible : KIND == KEY ? n.holes : n.blended) += seen, n.hidden += e - a - seen;
            }
#endif
            if (!mask)
                continue;
            const int halves = (a < 8) + 2 * (e > 8);
            j.u = u >> 4 & 4095, j.v = v >> (16 - vbits) & ((1 << vbits) - 1);
            if (KIND == BLEND) {
                for (int i = 0; i < 16; i++)
                    weight[i] = 0;
                if (p.a4444) {
                    NOINIT alignas(16) int16_t ramp[10];
                    for (int i = a; i < e; i++) {
                        const int uu = j.u + (j.du * i >> 3), vv = j.v + (j.dv * i >> 3);
                        const unsigned t =
                            tex[((uu & 4095) >> (12 - us)) + ((vv & ((1 << vbits) - 1)) >> (vbits - vs) << us)];
                        weight[i] = mask >> i & 1 ? ((t >> 12) * 34 >> 4) * p.alpha >> 8 : 0;
                        texel[i] = (t & 0xf00) << 3 | (t & 0xf0) << 2 | (t & 15) << 1;
                    }
                    for (int i = 0; i < 6; i += 2)
                        ramp[i] = (&j.r)[i], ramp[i + 1] = (&j.r)[i + 1] >> 3, ramp[6 + i / 2] = (&j.r)[i + 1];
                    lit(shaded, texel, ramp);
                } else {
                    shade<true>(shaded, texel, j, halves);
                    if (p.holes) {
                        for (int i = a; i < e; i++)
                            weight[i] = (mask >> i & texel[i] >> 15) * solid_alpha;
                    } else
                        for (int i = a; i < e; i++)
                            weight[i] = (mask >> i & 1) * solid_alpha;
                }
                over(color, shaded, weight);
                continue;
            }
            if (KIND == ADD) {
                shade<false>(shaded, texel, j, halves);
                if (mask != 0xffff)
                    for (int i = 0; i < 16; i++)
                        if (!(mask >> i & 1))
                            shaded[i] = 0;
                plus(color, shaded);
                continue;
            }
            if (KIND == KEY) {
                z = zl + dz * a;
                shade<true>(shaded, texel, j, halves);
                for (int i = a; i < e; i++, z += dz)
                    if (mask >> i & texel[i] >> 15) {
                        color[i] = shaded[i];
                        if (p.depth)
                            depth[i] = z;
                    }
                continue;
            }
            if (mask == 0xffff) {
                shade<false>(color, texel, j, 3);
                continue;
            }
            shade<false>(shaded, texel, j, halves);
            if (mask == want)
                for (int i = a; i < e; i++)
                    color[i] = shaded[i];
            else
                for (int i = a; i < e; i++)
                    if (mask >> i & 1)
                        color[i] = shaded[i];
        }
    }
}

// Halves the lines until 1/w changes little over them
template <int KIND>
void strips(const Poly &p, float one, const int16_t *left, const int16_t *right, int y0, int from, int to,
            const Band &b, int width, Counts &n) {
    int xmin = width, xmax = 0;
    for (int y = from; y < to; y++)
        if (left[y - y0] < right[y - y0])
            xmin = imin(xmin, left[y - y0]), xmax = imax(xmax, right[y - y0]);
    if (xmin >= xmax)
        return;
    if (to - from > 1) {
        const float over = p.q.dy * (to - from - 1), a = p.q.at(xmin + .5f, from + .5f),
                    c = p.q.at(xmax + .5f, from + .5f);
        const float low = (a < c ? a : c) + (over < 0 ? over : 0);
        if (low < 0 || absf(over) > low * .35f) {
            const int middle = (from + to) >> 1;
            strips<KIND>(p, one, left, right, y0, from, middle, b, width, n);
            strips<KIND>(p, one, left, right, y0, middle, to, b, width, n);
            return;
        }
    }
    strip<KIND>(p, one, left, right, y0, from, to, xmin, xmax, b, width, n);
}

AL void poly(const List &list, const Poly &p, const Rows &r, const Band &b, int y0, int w, int h, Counts &n) {
    const Edge *e = list.edge + p.first;
    NOINIT int16_t left[MAX_LINES], right[MAX_LINES];
    const int from = imax(r.top, y0), to = imin(imin(r.bottom, y0 + list.lines), h);
    for (int y = from; y < to; y++)
        left[y - y0] = 0x7fff, right[y - y0] = 0;
    for (int i = 0; i < p.nv; i++) {
        const Edge *a = &e[i], *o = &e[i + 1 == p.nv ? 0 : i + 1];
        const Edge *top = a->y > o->y ? o : a, *low = a->y > o->y ? a : o;
        // a line belongs to the edge when its middle is in top.y <= middle < low.y
        const int ya = imax(from, up(top->y - .5f)), yb = imin(to, up(low->y - .5f));
        if (ya >= yb)
            continue;
        // 16.16; an edge can start far outside
        float fx = top->x + (ya + .5f - top->y) * a->slope + .5f;
        fx = fx < -8000 ? -8000 : fx > 8000 ? 8000 : fx;
        const float fs = a->slope < -8000 ? -8000 : a->slope > 8000 ? 8000 : a->slope;
        int32_t x = (int32_t)(fx * 65536);
        const int32_t slope = (int32_t)(fs * 65536);
        for (int y = ya; y < yb; y++, x += slope) {
            const int xi = imax(p.x0, imin(p.x1, x >> 16));
            left[y - y0] = imin(left[y - y0], xi);
            right[y - y0] = imax(right[y - y0], xi);
        }
    }
    COUNT(polygons, 1);
#ifndef __riscv
    for (int y = from; y < to; y++)
        n.spans += left[y - y0] < right[y - y0];
#endif
    if (p.tex) {
        if (p.kind == SOLID)
            strips<SOLID>(p, list.depth_one, left, right, y0, from, to, b, w, n);
        else if (p.kind == KEY)
            strips<KEY>(p, list.depth_one, left, right, y0, from, to, b, w, n);
        else if (p.kind == ADD)
            strips<ADD>(p, list.depth_one, left, right, y0, from, to, b, w, n);
        else
            strips<BLEND>(p, list.depth_one, left, right, y0, from, to, b, w, n);
        return;
    }
    for (int y = from; y < to; y++) {
        const int x0 = left[y - y0], x1 = right[y - y0];
        if (x0 < x1)
            row_flat(p, list.depth_one, p.q.at(x0 + .5f, y + .5f), x0, x1, b.color + (y - y0) * w,
                     b.depth + (y - y0) * w, n, b.bare + (y - y0) * (w >> 4));
    }
}
} // namespace

// Whole lines of a band: to and bytes are multiples of 16
static void clear(void *to, unsigned bytes) {
#ifdef __riscv
    if (vectors) {
        __asm__ volatile("esp.zero.q q0\n 1:\n esp.vst.128.ip q0, %[to], 16\n esp.vst.128.ip q0, %[to], 16\n"
                         "esp.vst.128.ip q0, %[to], 16\n esp.vst.128.ip q0, %[to], 16\n bltu %[to], %[end], 1b\n"
                         : [to] "+cr"(to)
                         : [end] "r"((char *)to + bytes)
                         : "memory");
        return;
    }
#endif
    memset(to, 0, bytes);
}

static void copy(uint16_t *to, const uint16_t *from, unsigned pixels) {
#ifdef __riscv
    if (vectors && !(((uintptr_t)to | (uintptr_t)from) & 15) && !(pixels & 31)) {
        __asm__ volatile("1:\n esp.vld.128.ip q0, %[from], 16\n esp.vld.128.ip q1, %[from], 16\n"
                         "esp.vld.128.ip q2, %[from], 16\n esp.vld.128.ip q3, %[from], 16\n"
                         "esp.vst.128.ip q0, %[to], 16\n esp.vst.128.ip q1, %[to], 16\n"
                         "esp.vst.128.ip q2, %[to], 16\n esp.vst.128.ip q3, %[to], 16\n bltu %[to], %[end], 1b\n"
                         : [to] "+cr"(to), [from] "+cr"(from)
                         : [end] "r"(to + pixels)
                         : "memory");
        return;
    }
#endif
    memcpy(to, from, pixels * sizeof *to);
}

static size_t round_up(size_t n) { return (n + 63) & ~(size_t)63; }
size_t tpk_raster_list_bytes(const tpk_raster_config_t *c) {
    return round_up(c->polygons * sizeof(Poly)) + round_up(c->polygons * sizeof(Rows)) +
           round_up(c->corners * sizeof(Edge));
}
size_t tpk_raster_band_bytes(const tpk_raster_config_t *c) {
    return round_up(c->band_pixels * sizeof(uint16_t)) + round_up(c->band_pixels * sizeof(int32_t)) +
           round_up(c->band_pixels / 8);
}
void tpk_raster_list_init(List *l, const tpk_raster_config_t *c, void *memory) {
    *l = {};
    l->poly = (Poly *)memory;
    l->rows = (Rows *)((char *)l->poly + round_up(c->polygons * sizeof(Poly)));
    l->edge = (Edge *)((char *)l->rows + round_up(c->polygons * sizeof(Rows)));
    l->max_polygons = c->polygons, l->max_corners = imin(c->corners, 65535), l->band_pixels = c->band_pixels;
    l->depths = c->depths > 1 ? MAX_PASS + 1 : 1;
    l->depth_one = (c->depths > 1 ? RANGE : 4.f * RANGE) * c->nearest;
}
void tpk_raster_band_init(Band *b, const tpk_raster_config_t *c, void *memory) {
    *b = {};
    b->color = (uint16_t *)memory;
    b->depth = (int32_t *)((char *)b->color + round_up(c->band_pixels * sizeof(uint16_t)));
    b->bare = (uint16_t *)((char *)b->depth + round_up(c->band_pixels * sizeof(int32_t)));
}

void tpk_raster_list_begin(List *l, int width, int height) {
    l->polygons = l->corners = l->lost = 0;
    l->pass = l->pass_start = 0, l->flat = false;
    l->width = width & ~15, l->height = height;
    l->lines = imin(MAX_LINES, l->band_pixels / l->width);
    l->x0 = l->y0 = 0, l->x1 = l->width, l->y1 = height;
}
void tpk_raster_window(List *l, int x0, int y0, int x1, int y1) {
    l->x0 = imax(x0, 0), l->y0 = imax(y0, 0), l->x1 = imin(x1, l->width), l->y1 = imin(y1, l->height);
}
int tpk_raster_bands(const List *l) { return (l->height + l->lines - 1) / l->lines; }

void tpk_raster_band(const List *of, Band *band, int number, uint16_t *picture) {
    const List &list = *of;
    Band &b = *band;
    const int w = list.width, h = list.height, y0 = number * list.lines;
    clear(b.color, w * list.lines * sizeof(uint16_t));
    clear(b.depth, w * list.lines * sizeof(int32_t));
    memset(b.bare, 0xff, (w >> 4) * list.lines * sizeof(uint16_t));
    const Rows *rows = list.rows;
    for (int i = list.polygons - 1; i >= 0; i--)
        if (rows[i].top < y0 + list.lines && rows[i].bottom > y0 && list.poly[i].kind == SOLID)
            poly(list, list.poly[i], rows[i], b, y0, w, h, b.counts);
    for (int i = 0; i < list.polygons; i++)
        if (rows[i].top < y0 + list.lines && rows[i].bottom > y0 && list.poly[i].kind != SOLID)
            poly(list, list.poly[i], rows[i], b, y0, w, h, b.counts);
    copy(picture + y0 * w, b.color, w * imin(list.lines, h - y0));
}
void tpk_raster_draw(const List *list, Band *band, int *next, uint16_t *picture) {
    const int all = tpk_raster_bands(list);
    for (int i; (i = __atomic_fetch_add(next, 1, __ATOMIC_ACQ_REL)) < all;)
        tpk_raster_band(list, band, i, picture);
}

void tpk_raster_forget(List *l, const uint16_t *texels) {
    for (int i = 0; texels && i < l->polygons; i++) {
        Poly &p = l->poly[i];
        if (p.tex == texels || p.lm == texels)
            p.tex = p.lm = nullptr, p.flat = 0;
    }
}

void tpk_raster_new_depth(List *list) {
    List &l = *list;
    if (l.depths == 1 || l.pass_start == l.polygons || l.pass == MAX_PASS)
        return;
    // Its faces without depth get the last depth of this pass, where their q is 1 everywhere
    for (int i = l.pass_start; i < l.polygons; i++)
        if (!l.poly[i].depth)
            l.poly[i].depth = true, l.poly[i].base = l.pass * RANGE + RANGE - 1 - (int32_t)l.depth_one;
    l.pass++, l.pass_start = l.polygons, l.flat = false;
}

void tpk_raster_add(List *list, const tpk_raster_corner_t *v, int nv, const tpk_raster_face_t *face) {
    List &l = *list;
    const tpk_raster_face_t &f = *face;
    const int w = l.width, h = l.height;
    const bool a4444 = f.format == TPK_RASTER_4444;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < nv; i++) {
        x0 = v[i].x < x0 ? v[i].x : x0, x1 = v[i].x > x1 ? v[i].x : x1;
        y0 = v[i].y < y0 ? v[i].y : y0, y1 = v[i].y > y1 ? v[i].y : y1;
    }
    if (!(x1 > 0 && x0 < w && y1 > 0 && y0 < h))
        return;
    if (!f.add && f.alpha < 1 / 32.f) // a blended face that would change nothing
        return;
    // Lines whose middle is inside
    int top = y0 < 0 ? 0 : up(y0 - .5f), bottom = y1 > h ? h : up(y1 - .5f);
    if (f.depth)
        top = imax(top, l.y0), bottom = imin(bottom, l.y1);
    if (top >= bottom)
        return;
    // Planes from the largest triangle of the fan
    int best = 1;
    float area = 0;
    for (int i = 1; i + 1 < nv; i++) {
        const float s = (v[i].x - v[0].x) * (v[i + 1].y - v[0].y) - (v[i + 1].x - v[0].x) * (v[i].y - v[0].y);
        if (absf(s) > absf(area))
            area = s, best = i;
    }
    if (absf(area) < 1e-3f)
        return;
    if (l.polygons >= l.max_polygons || l.corners + nv > l.max_corners) {
        l.lost++;
        return;
    }
    Poly &p = l.poly[l.polygons];
    l.rows[l.polygons++] = {(int16_t)top, (int16_t)bottom};
    p.tex = f.texture, p.lm = f.texture ? f.lightmap : nullptr;
    p.first = l.corners, p.nv = nv;
    p.alpha = (uint8_t)(unit(f.alpha) * 255);
    p.a4444 = a4444, p.depth = f.depth;
    p.levels = f.levels, p.holes = f.holes && !a4444;
    p.kind = f.add && !a4444          ? ADD
             : p.alpha < 250 || a4444 ? BLEND
             : p.holes && f.texture   ? KEY
             : f.depth                ? SOLID
                                      : BLEND;
    // A flat face is over all of its pass that came before it: solid faces are drawn first, so it needs no depth. When
    // the next pass begins, it gets the last depth of its own (tpk_raster_new_depth).
    if (f.depth && p.kind == SOLID && l.flat)
        l.polygons--, tpk_raster_new_depth(&l), l.polygons++;
    l.flat |= !f.depth;
    p.base = l.pass * RANGE;
    p.x0 = f.depth ? l.x0 : 0, p.x1 = f.depth ? l.x1 : w;
    const tpk_raster_corner_t &A = v[0], &B = v[best], &C = v[best + 1];
    const float k = 1 / area, bx = B.x - A.x, by = B.y - A.y, cx = C.x - A.x, cy = C.y - A.y;
    const auto plane = [&](float a, float b, float c) {
        b -= a, c -= a;
        const float dx = (b * cy - c * by) * k, dy = (c * bx - b * cx) * k;
        return Plane{dx, dy, a - dx * A.x - dy * A.y};
    };
    p.q = plane(A.q, B.q, C.q);
    if (f.texture) {
        p.us = log2of(f.width), p.vs = log2of(f.height);
        p.u = plane(A.u * A.q, B.u * B.q, C.u * C.q), p.v = plane(A.v * A.q, B.v * B.q, C.v * C.q);
        if (f.lightmap) {
            p.lw = log2of(f.lightmap_size);
            p.l[0] = plane(A.lu * A.q, B.lu * B.q, C.lu * C.q), p.l[1] = plane(A.lv * A.q, B.lv * B.q, C.lv * C.q);
        } else
            p.l[0] = plane(A.r, B.r, C.r), p.l[1] = plane(A.g, B.g, C.g), p.l[2] = plane(A.b, B.b, C.b);
    } else
        p.flat = (unsigned)(unit(A.r) * 31) << 11 | (unsigned)(unit(A.g) * 63) << 5 | (unsigned)(unit(A.b) * 31);
    Edge *e = l.edge + l.corners;
    l.corners += nv;
    for (int i = 0; i < nv; i++) {
        const tpk_raster_corner_t &a = v[i], &o = v[i + 1 == nv ? 0 : i + 1];
        const float dy = o.y - a.y;
        e[i] = {a.x, a.y, absf(dy) > 1e-6f ? (o.x - a.x) / dy : 0};
    }
}

unsigned tpk_raster_test(void *scratch) {
#ifdef __riscv
    uint32_t seed = 2463534242u;
    const auto rnd = [&] { return seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; };
    uint16_t *noise = (uint16_t *)scratch;
    for (int i = 0; i < 1 << 16; i++)
        noise[i] = rnd() >> 7;
    unsigned bad = 0;
    for (int run = 0; run < 4000; run++) {
        alignas(16) uint16_t t[16], a[16], b[16];
        alignas(16) int16_t l[10];
        for (auto &x : t)
            x = rnd() >> 7;
        for (int i = 0; i < 3; i++) {
            const int from = rnd() % 16385 >> (i == 2), to = rnd() % 16385 >> (i == 2);
            l[i * 2] = from, l[i * 2 + 1] = (to - from) >> 4, l[6 + i] = l[i * 2 + 1] * 8;
        }
        lit_p(a, t, l);
        lit_c(b, t, l);
        bad += memcmp(a, b, sizeof a) != 0;
        alignas(16) uint16_t weight[16], ta[16], tb[16];
        alignas(16) Shade j, add;
        const int us = 1 + rnd() % 8, vs = rnd() % 9, vbits = us + vs == 16 ? 13 : 12;
        j.du = (int)(rnd() % 26001) - 13000, j.dv = (int)(rnd() % 26001) - 13000, j.u = rnd() & 4095,
        j.v = rnd() & ((1 << vbits) - 1);
        for (int i = 0; i < 3; i++) {
            const int from = rnd() % 16385 >> (i == 2), to = rnd() % 16385 >> (i == 2);
            (&j.r)[i * 2] = from, (&j.r)[i * 2 + 1] = (to - from) >> 1;
        }
        j.umask = (1 << 12) - (2 << (12 - us)), j.uto = 1 << us, j.odd = 1 << (12 - us), j.odd_to = 32 << us;
        j.vmask = (1 << vbits) - (1 << (vbits - vs)), j.vto = 1 << (us + vs + 12 - vbits),
        j.tex = noise;
        const int halves = 1 + run % 3;
        memset(a, 0, sizeof a), memset(b, 0, sizeof b), memset(ta, 0, sizeof ta), memset(tb, 0, sizeof tb);
        shade_p<true>(a, ta, j, halves);
        shade_c(b, tb, j, halves);
        bad += memcmp(a, b, sizeof a) != 0 || memcmp(ta, tb, sizeof ta) != 0;
        add = j, next_line(j, j);
        for (int i = 0; i < 8; i++) {
            const int twice = 2 * (&add.r)[i];
            bad += twice == (int16_t)twice && (&j.r)[i] != twice;
        }
        for (int i = 0; i < 16; i++)
            weight[i] = rnd() % 33, a[i] = b[i] = rnd() >> 9;
        over_p(a, t, weight);
        over_c(b, t, weight);
        bad += memcmp(a, b, sizeof a) != 0;
        for (int i = 0; i < 16; i++)
            a[i] = b[i] = rnd() >> 5;
        plus_p(a, t);
        plus_c(b, t);
        bad += memcmp(a, b, sizeof a) != 0;
    }
    vectors = !bad;
    return bad;
#else
    (void)scratch;
    return 0;
#endif
}
