/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 13: "Chữ to" switch, pure math (host-tested by tools/big_text_host_test.py). The text scale applies to
 * the final UI pixel size (ui_text_effective_px) only between ui_big_text_begin()/end() of the listed screens; row lists
 * use big_rows() so fewer, taller rows fit the same area and hit areas follow the drawn rows.
 */
#pragma once
#include <stdbool.h>

#define BIG_TEXT_PCT 125
#define BIG_TEXT_MAX_PX 62

/* Final UI pixel size -> big size (rounded, capped). */
static inline int big_text_px(int px) {
    if (px <= 0) return px;
    int big = (px * BIG_TEXT_PCT + 50) / 100;
    return big > BIG_TEXT_MAX_PX && px <= BIG_TEXT_MAX_PX ? BIG_TEXT_MAX_PX : big;
}
/* A layout length (row pitch, gap) when the switch is on. */
static inline int big_len(bool on, int n) { return on ? (n * BIG_TEXT_PCT + 50) / 100 : n; }

typedef struct { int rows, pitch, h; } big_rows_t;
/* Rows of `base_pitch` (card height `base_h`) that fit `avail` px; with the switch on the pitch grows and the row count
 * drops (at least 1, never more than base_rows). Off = the base layout unchanged. */
static inline big_rows_t big_rows(bool on, int avail, int base_rows, int base_pitch, int base_h) {
    big_rows_t r = {base_rows, base_pitch, base_h};
    if (!on) return r;
    r.pitch = big_len(true, base_pitch);
    r.h = r.pitch - (base_pitch - base_h);
    r.rows = avail / r.pitch;
    if (r.rows > base_rows) r.rows = base_rows;
    if (r.rows < 1) r.rows = 1;
    return r;
}
