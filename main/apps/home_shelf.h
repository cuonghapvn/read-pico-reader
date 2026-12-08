/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 16: home style "Giá sách" (bookshelf). Pure layout helpers only: stable spine size/tone from a hash of
 * the title, packing the spines onto 3 shelves without overlap, title fit for the vertical text, hit testing. Drawing and
 * touch live in app_dashboard.c. Host-tested by tools/home_shelf_host_test.py.
 */
#pragma once
#include "home_simple.h"

#define HOME_SHELF_ID 10
#define HSH_MAX_BOOKS 10
#define HSH_SHELVES 3

typedef struct { hs_rect_t rect; int shelf; uint8_t tone; uint8_t band; } hsh_spine_t;

typedef struct {
    hs_rect_t frame;                    /* whole bookcase */
    hs_rect_t board[HSH_SHELVES];       /* shelf boards; books stand on board.y */
    hs_rect_t plant;                    /* pot + leaves, on shelf 0 right end */
    hs_rect_t cat;                      /* sleeping cat, on shelf 2 right end */
    hs_rect_t empty_card, empty_btn;    /* empty state, drawn over shelf 1 */
    int count;                          /* spines placed (<= n, <= HSH_MAX_BOOKS) */
    int index[HSH_MAX_BOOKS];           /* source book index of each placed spine */
    hsh_spine_t spine[HSH_MAX_BOOKS];
} hsh_layout_t;

uint32_t hsh_hash(const char *s);                               /* FNV-1a */
void hsh_spine_size(uint32_t hash, int *w, int *h);             /* w 54..87, h 176..239 */
void hsh_layout(hsh_layout_t *l, const uint32_t *hashes, int n);
/// Source book index of the spine under (x, y), or -1.
int hsh_hit(const hsh_layout_t *l, int x, int y);
/// Copies `s` into out, cutting at a UTF-8 boundary and adding "…" so the pixel width stays <= max_px; returns 1 when cut.
int hsh_fit_title(const char *s, int max_px, text_width_fn width, void *ctx, char *out, size_t cap);
