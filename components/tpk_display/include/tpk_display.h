// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

// The present path of tanmatsu-port-kit: see src/tpk_display.c.

#ifdef __cplusplus
extern "C" {
#endif

/// Set up presenting a landscape RGB565 picture of width x height on the panel.
/// The picture is scaled up by the largest factor that fits (in steps of 1/16
/// with the PPA, whole steps without), rotated to match the panel and centred.
esp_err_t tpk_display_init(size_t width, size_t height);

/// Say how tall a pixel of the picture is, as a part of its width. 1.0 is a
/// square pixel. A 320x200 picture made for a 4:3 monitor has pixels of 1.2:
/// it is then scaled more in height than in width, to the shape it was drawn
/// for. Takes effect when a picture's place is worked out next: at
/// tpk_display_init(), tpk_display_set_picture_size() and each
/// tpk_display_present_async_sized(). So a port that offers its pictures with
/// the last one can change it between two of them, 1.0 for its menu and 1.2
/// for the game. Only with the PPA: the CPU fallback keeps pixels square.
void tpk_display_set_pixel_aspect(float aspect);

/// The largest scale along the picture's width; 0 (the start value): as large
/// as fits. 2 shows a 256x224 picture at 512x448, every pixel twice as wide
/// and as high ("whole pixels"), where it would fit at 2.125. Takes effect
/// when a picture's place is worked out next: at tpk_display_init(),
/// tpk_display_set_picture_size() and tpk_display_present_async_sized().
void tpk_display_set_max_scale(float scale);

/// Change the size of the pictures tpk_display_present() gets, between frames.
/// A picture that waits for the panel keeps the size it was offered with.
/// Call tpk_display_present_wait() first when this frees a picture.
esp_err_t tpk_display_set_picture_size(size_t width, size_t height);

/// Lines of the pictures are `stride` pixels apart, not `width` (call after
/// tpk_display_set_picture_size(), which sets the stride to the width). The PPA
/// reads the picture's left `width` pixels in place, without a copy.
esp_err_t tpk_display_set_picture_stride(size_t stride);

/// Allocate a picture buffer that tpk_display_present() can hand to the PPA
/// as-is: in PSRAM, 128-byte aligned, rounded up to 128 bytes, cleared (128
/// fits the 64-byte and the 128-byte L2 cache line).
uint16_t* tpk_display_alloc_buffer(size_t width, size_t height);

/// Put a picture on the panel. Blocks until the PPA has finished reading it.
void tpk_display_present(const uint16_t* picture);

/// Offer a picture to the panel and return at once. A task on core 1 scales
/// and flips it. A picture offered while an earlier one still waits replaces
/// that one: the newest picture wins. Do not write a picture while
/// tpk_display_picture_busy() says so. With three pictures the game always has
/// one to draw into.
void tpk_display_present_async(const uint16_t* picture);

/// As tpk_display_present_async(), for a picture of a size of its own: its
/// left `width` pixels and top `height` lines, with lines `stride` pixels
/// apart (0: `width`). It is scaled to fit the panel by itself, so a 320x192
/// picture and a 400x240 one both fill it, and a renderer can choose the size
/// for each picture (smaller for a crowded scene). The size set with
/// tpk_display_set_picture_size() stays as it is. ESP_ERR_NOT_SUPPORTED when
/// the picture is larger than the panel.
esp_err_t tpk_display_present_async_sized(const uint16_t* picture, size_t width, size_t height, size_t stride);

/// True while `picture` waits for the panel or the PPA reads it. False for NULL.
bool tpk_display_picture_busy(const uint16_t* picture);

/// Wait until every offered picture is on the panel.
void tpk_display_present_wait(void);

/// As tpk_display_present_wait(), at most `ms` milliseconds (UINT32_MAX: no
/// limit). False on a time-out. Before a restart to the launcher, wait with a
/// limit (500 ms), so that a hung present task does not keep the badge.
bool tpk_display_present_wait_ms(uint32_t ms);

/// Called by the present path after it has scaled a picture into the panel's
/// framebuffer and before the flip: draw over it at the panel's own
/// resolution ("high resolution over low resolution"). `picture` is the one
/// that was offered. `panel` is panel_width x panel_height RGB565 in the
/// panel's orientation; `rotation` (0, 90, 180 or 270, counter-clockwise, as
/// the PPA turns) brings the landscape picture into it. Runs on the present
/// task. The CPU's own writes must reach memory: the flip writes the cache
/// back.
typedef void (*tpk_display_overlay_fn)(const uint16_t* picture, uint16_t* panel, size_t panel_width,
                                       size_t panel_height, int rotation, void* ctx);
/// Set or clear (NULL) the overlay.
void tpk_display_set_overlay(tpk_display_overlay_fn fn, void* ctx);

typedef struct {
    uint32_t presented;        ///< pictures put on the panel
    uint32_t replaced;         ///< pictures replaced in the mailbox by a newer one before the panel got them
    uint32_t signal_timeouts;  ///< flips that waited the fixed time because no refresh signal came
} tpk_display_stats_t;

/// Counts since the start, for a "made N, shown M" line in the heartbeat.
void tpk_display_get_stats(tpk_display_stats_t* out);

/// Write the picture that went to the panel last to a file on the card, as
/// the game made it: before the scale and the turn, so the file does not
/// show those. Proof of the picture in a run with nobody at the badge, when
/// the camera shows nothing. The file is a text line "width height" and then
/// the RGB565 pixels; tools/shot2png.py makes a PNG of it. Call it from the
/// task that draws, so that nothing draws into the picture meanwhile. It
/// waits for the present task, at most 500 ms, and the write takes frames
/// (154 KB for 320x240): keep it out of a frame-rate measurement.
/// `hardware_wrote`: the PPA or a DMA filled the picture (a palette
/// conversion), not the CPU. The CPU's cache is then refreshed first, which
/// needs a buffer of tpk_display_alloc_buffer(). ESP_ERR_INVALID_STATE when
/// no picture was shown yet, ESP_FAIL when the file cannot be written. Works
/// in a release build: nothing of it is inside a log call.
esp_err_t tpk_display_dump(const char* path, bool hardware_wrote);

/// As tpk_display_dump(), for a picture the caller names: `width` x `height`
/// with lines `stride` pixels apart (0: `width`). Does not wait.
esp_err_t tpk_display_dump_picture(const char* path, const uint16_t* picture, size_t width, size_t height,
                                   size_t stride, bool hardware_wrote);

#ifdef __cplusplus
}
#endif
