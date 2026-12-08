/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 23: see library_tiles.h. */
#include "library_tiles.h"
#include <stdio.h>

void lt_layout(lt_layout_t *l, bool big) {
    *l = (lt_layout_t){0};
    const int gap = 16, colw = 298, x2 = 36 + colw + gap;
    const int row_a = big ? 372 : 344, half = (row_a - 12) / 2;
    const int row_b_h = big ? 150 : 128, new_h = big ? 226 : 214, btn_h = big ? 72 : 64;
    int y = 176;
    l->tile[LT_CONTINUE] = (lt_rect_t){36, y, colw, row_a};
    l->tile[LT_ALL] = (lt_rect_t){x2, y, colw, half};
    l->tile[LT_WEEK] = (lt_rect_t){x2, y + half + 12, colw, half};
    y += row_a + gap;
    l->tile[LT_COLLECT] = (lt_rect_t){36, y, colw, row_b_h};
    l->tile[LT_FOLDERS] = (lt_rect_t){x2, y, colw, row_b_h};
    y += row_b_h + gap;
    l->tile[LT_NEW] = (lt_rect_t){36, y, 612, new_h};
    y += new_h + gap;
    l->tile[LT_RESCAN] = (lt_rect_t){36, y, 612, btn_h};
    l->bottom = y + btn_h;

    const lt_rect_t c = l->tile[LT_CONTINUE];
    const int head = big ? 38 : 30;
    l->title_line = big ? 38 : 30;
    l->label = (lt_rect_t){c.x + 18, c.y + 10, c.w - 36, head};
    l->cover = (lt_rect_t){c.x + (c.w - 130) / 2, c.y + 10 + head + 6, 130, 176};
    l->title = (lt_rect_t){c.x + 14, l->cover.y + l->cover.h + 6, c.w - 28, 2 * l->title_line};
    l->percent = (lt_rect_t){c.x + 14, l->title.y + l->title.h + 4, c.w - 28, big ? 36 : 28};
    l->bar = (lt_rect_t){c.x + 24, l->percent.y + l->percent.h + 4, c.w - 48, 6};

    const lt_rect_t n = l->tile[LT_NEW];
    l->new_label = (lt_rect_t){n.x + 18, n.y + 8, n.w - 36, big ? 42 : 34};
    const int cw = 110, ch = 150, cgap = 30, left = n.x + (n.w - 3 * cw - 2 * cgap) / 2;
    for (int i = 0; i < LT_NEW_COVERS; ++i)
        l->new_cover[i] = (lt_rect_t){left + i * (cw + cgap), n.y + 8 + l->new_label.h + 6, cw, ch};
}

bool lt_rect_hit(const lt_rect_t *r, int x, int y) { return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h; }

int lt_hit(const lt_layout_t *l, int x, int y) {
    for (int i = 0; i < LT_TILES; ++i) if (lt_rect_hit(&l->tile[i], x, y)) return i;
    return -1;
}

int lt_pick_current(const lt_item_t *items, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) if (items[i].recent && (best < 0 || items[i].recent > items[best].recent)) best = i;
    return best;
}

int lt_pick_new(const lt_item_t *items, int n, int out[LT_NEW_COVERS]) {
    int got = 0;
    for (int i = 0; i < n; ++i) {
        if (!items[i].added) continue;
        int pos = got;
        while (pos > 0 && items[out[pos - 1]].added < items[i].added) --pos;
        if (pos >= LT_NEW_COVERS) continue;
        int last = got < LT_NEW_COVERS ? got : LT_NEW_COVERS - 1;
        for (int k = last; k > pos; --k) out[k] = out[k - 1];
        out[pos] = i;
        if (got < LT_NEW_COVERS) ++got;
    }
    return got;
}

unsigned lt_week_minutes(const uint16_t m[7]) {
    unsigned sum = 0;
    for (int i = 0; i < 7; ++i) sum += m[i];
    return sum;
}

void lt_format_minutes(char *out, size_t cap, unsigned minutes) {
    if (minutes < 60) snprintf(out, cap, "%u phút", minutes);
    else snprintf(out, cap, "%u giờ %02u phút", minutes / 60, minutes % 60);
}
