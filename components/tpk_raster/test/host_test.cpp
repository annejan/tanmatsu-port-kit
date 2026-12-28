// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// tpk_raster on a PC, where C draws:
//   g++ -std=gnu++17 -g -O1 -fsanitize=address,undefined -pthread -I ../include host_test.cpp ../src/tpk_raster.cpp && ./a.out
// The badge's vector code is compared with that C by tpk_raster_test(), on the badge.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "tpk_raster.h"

static int bad;
#define CHECK(x, ...) ((x) ? (void)0 : (void)(bad++, printf("line %d: ", __LINE__), printf(__VA_ARGS__), puts("")))

static uint32_t seed = 7;
static uint32_t rnd() { return seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; }

struct Free {
    void operator()(void* p) const { free(p); }
};
typedef std::unique_ptr<void, Free> Memory;
static Memory memory(size_t n) { return Memory(aligned_alloc(64, n)); }

static tpk_raster_config_t config = TPK_RASTER_CONFIG_DEFAULT();
static tpk_raster_list_t   list;
static tpk_raster_band_t   band[2];

static std::vector<uint16_t> draw() {
    std::vector<uint16_t> picture(list.width * list.height, 0x1234);
    int                   next = 0;
    tpk_raster_draw(&list, &band[0], &next, picture.data());
    return picture;
}
static std::vector<uint16_t> draw_by_two() {
    std::vector<uint16_t> picture(list.width * list.height, 0x4321);
    int                   next = 0;
    std::thread           other([&] { tpk_raster_draw(&list, &band[1], &next, picture.data()); });
    tpk_raster_draw(&list, &band[0], &next, picture.data());
    other.join();
    return picture;
}
static void rectangle(tpk_raster_face_t face, float x0, float y0, float x1, float y1, float q, float u1, float v1, float light) {
    const float r = light, g = light, b = light;
    const tpk_raster_corner_t c[4] = {{x0, y0, q, 0, 0, 0, 0, r, g, b},
                                      {x1, y0, q, u1, 0, 1, 0, r, g, b},
                                      {x1, y1, q, u1, v1, 1, 1, r, g, b},
                                      {x0, y1, q, 0, v1, 0, 1, r, g, b}};
    tpk_raster_add(&list, c, 4, &face);
}
static tpk_raster_face_t plain() {
    tpk_raster_face_t f = {};
    f.alpha = 1, f.levels = 1, f.depth = true;
    return f;
}
static uint16_t to_565(uint16_t t) { return (uint16_t)((t & 0x7c00) << 1 | (t & 0x3e0) << 1 | (t & 31)); }

// Every size of texture, one texel a pixel: each texel must be at its place
static void sizes() {
    for (int us = 1; us <= 8; us++) {
        for (int vs = 0; vs <= 8; vs++) {
            const int             w = 1 << us, h = 1 << vs;
            std::vector<uint16_t> texture(w * h);  // of exactly its size: the address sanitizer sees a read outside
            for (uint16_t& t : texture) {
                t = rnd() >> 9 | 0x8000;
            }
            tpk_raster_face_t f = plain();
            f.texture = texture.data(), f.width = w, f.height = h;
            tpk_raster_list_begin(&list, 400, 300);
            rectangle(f, 0, 0, w, h, 1, 1, 1, 1);
            const auto p = draw();
            int        wrong = 0;
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    wrong += p[y * 400 + x] != to_565(texture[y * w + x]);
                }
            }
            CHECK(!wrong, "texture %d x %d: %d texels are not at their place", w, h, wrong);
            CHECK(p[h * 400] == 0 && p[w] == 0, "texture %d x %d goes over its edge", w, h);
        }
    }
}

// A wall in perspective with 256 x 256 texels, against the exact place of each pixel
static void wall() {
    std::vector<uint16_t> texture(256 * 256);
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            texture[y * 256 + x] = (uint16_t)(0x8000 | (x >> 3) << 10 | (y >> 3) << 5);
        }
    }
    tpk_raster_face_t f = plain();
    f.texture = texture.data(), f.width = f.height = 256;
    tpk_raster_list_begin(&list, 400, 240);
    const tpk_raster_corner_t c[4] = {{20, -30, 1.f / 2, 0, 0, 0, 0, 1, 1, 1},
                                      {390, 120 - 300 / 7.f, 1.f / 7, 1, 0, 0, 0, 1, 1, 1},
                                      {390, 120 + 300 / 7.f, 1.f / 7, 1, 1, 0, 0, 1, 1, 1},
                                      {20, 270, 1.f / 2, 0, 1, 0, 0, 1, 1, 1}};
    tpk_raster_add(&list, c, 4, &f);
    const auto p     = draw();
    int        worst = 0, seen = 0;
    for (int y = 0; y < 240; y++) {
        for (int x = 20; x < 390; x++) {
            const float a = (x + .5f - 20) / 370, half = 150 + (300 / 7.f - 150) * a, m = (y + .5f - 120 + half) / (2 * half);
            if (m <= 0 || m >= 1) {
                continue;
            }
            const float q = .5f + (1.f / 7 - .5f) * a;
            const int   u = (int)(a / 7 / q * 256), v = (int)(m * 256), t = p[y * 400 + x];
            const auto  off = [](int got, int want) { return std::min((got - want) & 31, (want - got) & 31); };  // it repeats
            worst = std::max(worst, std::max(off(t >> 11, u >> 3), off(t >> 6 & 31, v >> 3)));
            seen++;
        }
    }
    CHECK(worst <= 1 && seen > 60000, "a wall of 256 x 256 texels is %d steps of 8 texels off, %d pixels", worst, seen);
}

// Addition, over the picture of the same list without it
static void addition() {
    std::vector<uint16_t> back(64 * 64), glow(64 * 64);
    for (int i = 0; i < 64 * 64; i++) {
        back[i] = rnd() >> 9 | 0x8000, glow[i] = i % 5 ? rnd() >> 9 : 0;
    }
    for (int run = 0; run < 50; run++) {
        std::vector<uint16_t> p[3];
        const float           x = rnd() % 100, y = rnd() % 80, w = 1 + rnd() % 63, h = 1 + rnd() % 63;
        for (int k = 0; k < 3; k++) {
            tpk_raster_face_t f = plain(), g = plain();
            f.texture = back.data(), f.width = f.height = 64;
            g.texture = run % 4 ? glow.data() : nullptr, g.width = g.height = 64, g.add = k == 2;
            tpk_raster_list_begin(&list, 192, 160);
            if (k != 1) {
                rectangle(f, 0, 0, 192, 160, .1f, 3, 2.5f, 1);
            }
            if (k) {
                rectangle(g, x, y, x + w, y + h, .2f, w / 64, h / 64, .7f);
            }
            p[k] = draw();
        }
        int wrong = 0;
        for (size_t i = 0; i < p[0].size(); i++) {
            const int a = p[0][i], b = p[1][i];
            const int r = std::min((a >> 11) + (b >> 11), 31), g = std::min((a >> 5 & 63) + (b >> 5 & 63), 63), bl = std::min((a & 31) + (b & 31), 31);
            wrong += p[2][i] != (r << 11 | g << 5 | bl);
        }
        CHECK(!wrong, "addition %d: %d pixels", run, wrong);
    }
}

// The depth: near before far in any order; a new depth over all; a window; an addition behind a wall
static void depth() {
    const auto colour = [](float r, float q, float x0, float x1, bool add = false) {
        tpk_raster_face_t f = plain();
        f.add               = add;
        const tpk_raster_corner_t c[4] = {{x0, 0, q, 0, 0, 0, 0, r, 0, 0}, {x1, 0, q, 0, 0, 0, 0, r, 0, 0},
                                          {x1, 50, q, 0, 0, 0, 0, r, 0, 0}, {x0, 50, q, 0, 0, 0, 0, r, 0, 0}};
        tpk_raster_add(&list, c, 4, &f);
    };
    for (int order = 0; order < 2; order++) {
        tpk_raster_list_begin(&list, 160, 50);
        order ? colour(1, .5f, 0, 160) : colour(.5f, .1f, 0, 160);
        order ? colour(.5f, .1f, 0, 160) : colour(1, .5f, 0, 160);
        colour(1, .05f, 0, 160, true);  // behind
        tpk_raster_window(&list, 40, 10, 80, 20);
        tpk_raster_new_depth(&list);
        colour(.25f, .001f, 0, 160);  // far, but it comes after the depth was cleared
        const auto p = draw();
        CHECK(p[0] == 31 << 11, "order %d: the near face is %04x", order, p[0]);
        CHECK(p[15 * 160 + 60] == 7 << 11 && p[15 * 160 + 39] == 31 << 11 && p[15 * 160 + 80] == 31 << 11 && p[20 * 160 + 60] == 31 << 11,
              "order %d: the new depth or its window", order);
        CHECK(p == draw_by_two(), "two threads draw another picture");
    }
}

// Anything goes: no read or write outside, and the same picture from one and from two threads
static void anything(int count) {
    for (int run = 0; run < count; run++) {
        std::vector<std::vector<uint16_t>> textures;
        const int w = run % 9 ? 16 * (1 + rnd() % 25) : 640, h = run % 9 ? 1 + rnd() % 240 : 480;
        tpk_raster_list_begin(&list, w, h);
        for (int k = rnd() % 60; k >= 0; k--) {
            const auto        real = [](float a, float b) { return a + (b - a) * (rnd() % 10000) / 10000.f; };
            tpk_raster_face_t f    = plain();
            f.depth = rnd() % 5, f.add = rnd() % 4 == 0, f.holes = rnd() % 3 == 0, f.alpha = rnd() % 2 ? 1 : real(0, 1);
            f.format = rnd() % 5 ? TPK_RASTER_1555 : TPK_RASTER_4444;
            if (rnd() % 5) {
                const int us = 1 + rnd() % 8, vs = rnd() % 9, most = std::min(us, vs + 1);
                f.width = 1 << us, f.height = 1 << vs, f.levels = 1 + rnd() % most;
                size_t n = 0;
                for (int l = 0; l < f.levels; l++) {
                    n += (f.width >> l) * (f.height >> l);
                }
                textures.emplace_back(n);
                for (uint16_t& t : textures.back()) {
                    t = (uint16_t)(rnd() >> 7);
                }
                f.texture = textures.back().data();
                if (rnd() % 3 == 0) {
                    f.lightmap_size = 2 << rnd() % 6;
                    textures.emplace_back(f.lightmap_size * f.lightmap_size, 0x5555);
                    f.lightmap = textures.back().data();
                }
            }
            const int           n = 3 + rnd() % 5;
            tpk_raster_corner_t c[8];
            const float         x = real(-60, w + 60), y = real(-60, h + 60), size = rnd() % 5 ? real(1, 150) : real(100, 20000);
            const float         q = real(.001f, 1.2f), qx = real(-.6f, .6f);
            for (int i = 0; i < n; i++) {
                const float a = 6.2831853f * i / n;
                c[i] = {x + cosf(a) * size, y + sinf(a) * size, f.depth ? q * (1 + qx * cosf(a)) : 1, real(-9, 9), real(-9, 9),
                        real(-.5f, 1.5f), real(-.5f, 1.5f), real(0, 1), real(0, 1), real(0, 1)};
            }
            tpk_raster_add(&list, c, n, &f);
            if (rnd() % 20 == 0) {
                tpk_raster_new_depth(&list);
            }
            if (rnd() % 20 == 0) {
                tpk_raster_window(&list, (int)(rnd() % 900) - 100, (int)(rnd() % 700) - 100, rnd() % 900, rnd() % 700);
            }
            if (rnd() % 40 == 0 && f.texture) {
                tpk_raster_forget(&list, f.texture);
                f.texture = nullptr;
            }
        }
        CHECK(draw() == draw_by_two(), "picture %d differs between one thread and two", run);
    }
}

static void full() {
    tpk_raster_config_t c = config;
    c.polygons = 3, c.corners = 10;
    const Memory m = memory(tpk_raster_list_bytes(&c));
    std::swap(c.polygons, config.polygons);
    tpk_raster_list_t old = list;
    c.polygons = 3;
    tpk_raster_list_init(&list, &c, m.get());
    tpk_raster_list_begin(&list, 160, 50);
    for (int i = 0; i < 5; i++) {
        rectangle(plain(), 0, 0, 10, 10, 1, 1, 1, 1);
    }
    CHECK(list.polygons == 2 && list.lost == 3, "a full list: %d in, %d lost", list.polygons, list.lost);
    draw();
    list = old, config = TPK_RASTER_CONFIG_DEFAULT();
}

int main(int argc, char** argv) {
    for (int depths = 1; depths <= 8; depths += 7) {
        config.depths = depths;
        const Memory l = memory(tpk_raster_list_bytes(&config));
        const Memory a = memory(tpk_raster_band_bytes(&config)), b = memory(tpk_raster_band_bytes(&config));
        tpk_raster_list_init(&list, &config, l.get());
        tpk_raster_band_init(&band[0], &config, a.get());
        tpk_raster_band_init(&band[1], &config, b.get());
        sizes();
        wall();
        addition();
        if (depths == 8) {
            depth();
        }
        anything(argc > 1 ? atoi(argv[1]) : 500);
        full();
    }
    printf("%zu bytes for a list, %zu for a band\n", tpk_raster_list_bytes(&config), tpk_raster_band_bytes(&config));
    printf(bad ? "%d FAULTS\n" : "all well\n", bad);
    return bad != 0;
}
