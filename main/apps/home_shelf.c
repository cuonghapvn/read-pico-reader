/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 16: see home_shelf.h. */
#include "home_shelf.h"
#include <string.h>

#define SHELF_X0 54
#define SHELF_X1 630
#define SHELF_TOP 172
#define SHELF_PITCH 280
#define SHELF_BASE 250      /* book baseline inside a cell */
#define PLANT_W 108
#define CAT_W 196
#define SPINE_GAP 4

uint32_t hsh_hash(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

void hsh_spine_size(uint32_t hash, int *w, int *h) {
    uint32_t m = hash ^ (hash >> 15);
    *w = 54 + (int)(m % 34u);
    *h = 176 + (int)((m >> 8) % 64u);
}

void hsh_layout(hsh_layout_t *l, const uint32_t *hashes, int n) {
    *l = (hsh_layout_t){0};
    l->frame = (hs_rect_t){36, SHELF_TOP, 612, 3 * SHELF_PITCH - 10};
    for (int k = 0; k < HSH_SHELVES; ++k) l->board[k] = (hs_rect_t){36, SHELF_TOP + k * SHELF_PITCH + SHELF_BASE, 612, 20};
    l->plant = (hs_rect_t){SHELF_X1 - PLANT_W + 8, l->board[0].y - 150, PLANT_W, 150};
    l->cat = (hs_rect_t){SHELF_X1 - CAT_W + 8, l->board[2].y - 74, CAT_W, 74};
    l->empty_card = (hs_rect_t){72, 452, 540, 230};
    l->empty_btn = (hs_rect_t){142, 606, 400, 60};
    if (n > HSH_MAX_BOOKS) n = HSH_MAX_BOOKS;
    if (n < 0) n = 0;
    const int xmax[HSH_SHELVES] = {l->plant.x - 8, SHELF_X1, l->cat.x - 8};
    int src = 0;
    for (int s = 0; s < HSH_SHELVES; ++s) {
        int take = n / HSH_SHELVES + (s < n % HSH_SHELVES ? 1 : 0), x = SHELF_X0;
        for (int i = 0; i < take; ++i, ++src) {
            int w, h;
            hsh_spine_size(hashes[src], &w, &h);
            if (x + w > xmax[s]) continue;      /* does not fit: dropped, never overlaps */
            hsh_spine_t *p = &l->spine[l->count];
            p->rect = (hs_rect_t){x, l->board[s].y - h, w, h};
            p->shelf = s;
            p->tone = (uint8_t[]){0x28, 0x50, 0x78, 0x98, 0xb8}[(hashes[src] >> 5) % 5];
            p->band = (uint8_t)((hashes[src] >> 11) % 3);
            l->index[l->count++] = src;
            x += w + SPINE_GAP;
        }
    }
}

int hsh_hit(const hsh_layout_t *l, int x, int y) {
    for (int i = 0; i < l->count; ++i)
        if (hs_rect_hit(&l->spine[i].rect, x, y)) return l->index[i];
    return -1;
}

int hsh_fit_title(const char *s, int max_px, text_width_fn width, void *ctx, char *out, size_t cap) {
    if (!cap) return 0;
    size_t len = strlen(s);
    if (len >= cap) len = cap - 1;
    while (len && ((uint8_t)s[len] & 0xC0) == 0x80 && s[len]) --len;   /* never end inside a character */
    memcpy(out, s, len);
    out[len] = 0;
    if (width(out, len, ctx) <= max_px) return strlen(s) > len;
    static const char dots[] = "\xE2\x80\xA6";
    while (len) {
        do --len; while (len && ((uint8_t)out[len] & 0xC0) == 0x80);
        if (len + sizeof(dots) > cap) continue;
        memcpy(out + len, dots, sizeof(dots));
        if (width(out, len + 3, ctx) <= max_px) return 1;
    }
    out[0] = 0;
    return 1;
}
