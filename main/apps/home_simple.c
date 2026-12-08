/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 12: see home_simple.h. */
#include "home_simple.h"

void hs_layout(hs_layout_t *l, bool has_quote) {
    *l = (hs_layout_t){0};
    l->card = (hs_rect_t){36, 170, 612, 332};
    l->cover = (hs_rect_t){56, 188, 216, 296};
    l->title = (hs_rect_t){292, 194, 336, 142};
    l->author = (hs_rect_t){292, 344, 336, 34};
    l->percent = (hs_rect_t){292, 392, 336, 36};
    l->bar = (hs_rect_t){292, 436, 336, 8};
    l->cta = (hs_rect_t){292, 452, 336, 36};
    l->empty_btn = (hs_rect_t){142, 400, 400, 64};
    l->stats = (hs_rect_t){36, 520, 612, 150};
    l->ring = (hs_rect_t){60, 545, 100, 100};
    l->today = (hs_rect_t){184, 540, 232, 110};
    l->streak = (hs_rect_t){440, 540, 188, 110};
    for (int i = 0; i < HOME_SIMPLE_TILES; ++i) l->tile[i] = (hs_rect_t){36 + i * 157, 696, 141, 130};
    if (has_quote) l->quote = (hs_rect_t){36, 856, 612, 196};
}

bool hs_rect_hit(const hs_rect_t *r, int x, int y) { return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h; }

int hs_state(bool has_book) { return has_book ? 0 : 1; }

int hs_goal_pct(uint32_t seconds, unsigned goal_minutes) {
    if (!goal_minutes) return 0;
    uint64_t pct = (uint64_t)seconds * 100 / ((uint64_t)goal_minutes * 60);
    return pct > 100 ? 100 : (int)pct;
}

int hs_fit_lines(const char *s, int max_w, int max_lines, text_width_fn width, void *ctx, text_span_t *out, bool *truncated) {
    text_span_t tmp[8];
    if (max_lines > 7) max_lines = 7;
    size_t len = 0;
    while (s[len]) ++len;
    int n = text_wrap(s, len, max_w, width, ctx, tmp, max_lines + 1);
    *truncated = n > max_lines;
    if (n > max_lines) n = max_lines;
    for (int i = 0; i < n; ++i) out[i] = tmp[i];
    return n;
}

uint8_t hs_initial_component(bool saved_present, uint8_t raw, uint8_t clock_id) {
    if (!saved_present || raw >= HOME_SIMPLE_COUNT) return HOME_SIMPLE_ID;
    return raw == 3 ? clock_id : raw;
}
