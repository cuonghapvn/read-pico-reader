/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 23: tile overview at the top of the Kệ sách tab (feature learned from TSM Reader 1.3.4, own code).
 * Pure helpers only: the fixed layout of the 684x1216 page (normal and "Chữ to"), the hit test, picking the current
 * and the newly added books from the in-memory shelf index, and the number formats. Drawing, covers and touch live in
 * app_book.c (apps/book_library_tiles.inc). Host-tested by tools/library_tiles_host_test.py.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LT_NEW_COVERS 3

typedef enum { LT_CONTINUE, LT_ALL, LT_WEEK, LT_COLLECT, LT_FOLDERS, LT_NEW, LT_RESCAN, LT_TILES } lt_tile_t;

typedef struct { int x, y, w, h; } lt_rect_t;

typedef struct {
    lt_rect_t tile[LT_TILES];
    lt_rect_t label;                    /* heading line of the "Đang đọc" tile */
    lt_rect_t cover, title, percent, bar;   /* inside tile[LT_CONTINUE]; title holds two lines */
    lt_rect_t new_label;                /* heading line of the "Sách mới thêm" tile */
    lt_rect_t new_cover[LT_NEW_COVERS]; /* inside tile[LT_NEW] */
    int title_line;                     /* px pitch of one title line */
    int bottom;                         /* lowest pixel used + 1 */
} lt_layout_t;

/// Fixed layout; `big` ("Chữ to") makes the rows taller so the 1.25x text fits.
void lt_layout(lt_layout_t *l, bool big);
bool lt_rect_hit(const lt_rect_t *r, int x, int y);
/// Tile under the point, or -1.
int lt_hit(const lt_layout_t *l, int x, int y);

typedef struct { uint32_t recent; uint64_t added; } lt_item_t;
/// Index of the most recently read book (largest `recent` > 0), -1 when none was ever read.
int lt_pick_current(const lt_item_t *items, int n);
/// Newest added books first (largest `added` > 0, ties by lower index); fills up to LT_NEW_COVERS, returns the count.
int lt_pick_new(const lt_item_t *items, int n, int out[LT_NEW_COVERS]);
/// Sum of the seven day values of the week (Sunday first), saturating.
unsigned lt_week_minutes(const uint16_t minutes[7]);
/// "45 phút", "2 giờ 05 phút", "0 phút".
void lt_format_minutes(char *out, size_t cap, unsigned minutes);
