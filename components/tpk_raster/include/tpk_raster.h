// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// A software rasteriser for 3D games: textured polygons with perspective, mip levels, coloured light or a lightmap, a
// depth buffer, holes, blending and addition, drawn in bands of lines that both cores take in turn.
//
//   tpk_raster_list_begin(&list, 400, 240);           // a picture
//   tpk_raster_add(&list, corners, n, &face);         // each polygon, in the order of the game
//   next = 0;                                         // then on both cores at the same time:
//   tpk_raster_draw(&list, &band[core], &next, picture);
//
// Nothing here takes memory or knows a task: the caller gives both. While the cores draw one list, the game can fill
// another. The picture is 565, as the PPA and tpk_display take it.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int   polygons, corners;  // room of a list; what is more is not drawn, and counted in list.lost
    int   band_pixels;        // room of a band: width times lines. Drawing takes 12 lines a band at most
    int   depths;             // 8: tpk_raster_new_depth() works, 1: it does not, and the depth has 4 times the steps
    float nearest;            // the smallest w (distance) of a corner: the depth's steps are laid out for it
} tpk_raster_config_t;

#define TPK_RASTER_CONFIG_DEFAULT() \
    {.polygons = 2600, .corners = 10000, .band_pixels = 400 * 12, .depths = 8, .nearest = 0.5f}

typedef struct {     // only floats, so that a clipper can mix two of them in a loop
    float x, y;      // in pixels of the picture; far outside is allowed
    float q;         // 1/w, above zero: cut at the near plane first. 1 at all corners of a face without depth
    float u, v;      // 1 is the whole texture, which repeats
    float lu, lv;    // the same in the lightmap, which does not repeat
    float r, g, b;   // light, 0 to 1; without a texture the colour, of the first corner
} tpk_raster_corner_t;

typedef enum {
    TPK_RASTER_1555,  // the top bit says that the texel is there, when the face has holes
    TPK_RASTER_4444,  // the top four bits are its opacity; always blended
} tpk_raster_format_t;

typedef struct {
    const uint16_t*     texture;         // NULL: one colour. The smaller levels follow each other behind the first
    int                 width, height;   // of the texture: powers of two, 2 to 256 wide, 1 to 256 high
    int                 levels;          // 1: no smaller ones. The smallest is 2 wide or more
    tpk_raster_format_t format;
    const uint16_t*     lightmap;        // 1555, square, NULL: the light of the corners
    int                 lightmap_size;   // its side, a power of two
    float               alpha;           // 1: solid
    bool                holes;
    bool                add;             // the light is added to the picture. Not with 4444; alpha and holes do not count
    bool                depth;           // false: flat on the screen, over all that came before
} tpk_raster_face_t;

struct tpk_raster_poly;
struct tpk_raster_rows;
struct tpk_raster_edge;
typedef struct {
    struct tpk_raster_poly* poly;
    struct tpk_raster_rows* rows;
    struct tpk_raster_edge* edge;
    int                     polygons, corners, lost;
    int                     max_polygons, max_corners, band_pixels;
    int                     width, height, lines;  // of the picture; lines of a band
    int                     x0, y0, x1, y1;        // window for the faces with depth
    float                   depth_one;             // 1/w to depth
    int                     depths, pass, pass_start;
    bool                    flat;  // this pass has faces without depth
} tpk_raster_list_t;

typedef struct {  // counted on a PC only: on the badge it would cost time
    uint32_t visible, hidden, holes, blended, spans, pieces, polygons;
} tpk_raster_counts_t;

typedef struct {
    uint16_t*           color;
    int32_t*            depth;
    uint16_t*           bare;  // a bit for each pixel that no solid face has covered yet
    tpk_raster_counts_t counts;
} tpk_raster_band_t;

// Working memory, aligned to 64 bytes: a list can be in PSRAM (two lists of the default size: 0.84 MB). A band must be in
// internal memory (30 kB by default): one for each core that draws.
size_t tpk_raster_list_bytes(const tpk_raster_config_t* config);
size_t tpk_raster_band_bytes(const tpk_raster_config_t* config);
void   tpk_raster_list_init(tpk_raster_list_t* list, const tpk_raster_config_t* config, void* memory);
void   tpk_raster_band_init(tpk_raster_band_t* band, const tpk_raster_config_t* config, void* memory);

// ---- One picture ----
// Empties the list. The width is a multiple of 16 and band_pixels at most; it may change from picture to picture.
void tpk_raster_list_begin(tpk_raster_list_t* list, int width, int height);
// Faces with depth that come after this are drawn inside x0 <= x < x1 and y0 <= y < y1 only
void tpk_raster_window(tpk_raster_list_t* list, int x0, int y0, int x1, int y1);
// The depth is cleared here, as between a level and the cockpit over it: what comes now hides all before it. Seven
// times a picture; no pixel that it hides is drawn first.
void tpk_raster_new_depth(tpk_raster_list_t* list);
// A convex polygon. The texture must stay until the picture is drawn, or be taken out with tpk_raster_forget().
// Solid faces are drawn from the last to the first: a game that lists from far to near pays least.
void tpk_raster_add(tpk_raster_list_t* list, const tpk_raster_corner_t* corners, int count, const tpk_raster_face_t* face);
// This texture or lightmap goes: the faces of the list that ask for it become black
void tpk_raster_forget(tpk_raster_list_t* list, const uint16_t* texels);

int  tpk_raster_bands(const tpk_raster_list_t* list);  // how many the picture has
void tpk_raster_band(const tpk_raster_list_t* list, tpk_raster_band_t* band, int number, uint16_t* picture);
// Bands until none is left. *next starts at 0, is in internal memory, and is the same for both cores.
void tpk_raster_draw(const tpk_raster_list_t* list, tpk_raster_band_t* band, int* next, uint16_t* picture);

// ---- The vector code ----
// Compares the P4's vector code with C on 20,000 rows of noise, about 30 ms, and returns how many differ. If any does,
// C draws from then on. Call it once at the start and log the result. scratch: 128 kB, aligned to 16 bytes, that the
// test fills with noise to read as a texture: a picture that shows nothing yet. 0 on a PC, where C always draws.
unsigned tpk_raster_test(void* scratch);

#ifdef __cplusplus
}
#endif
