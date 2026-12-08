/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 12: home style "Đơn giản" (own code; feature learned from TSM Reader). Pure helpers only: the layout of
 * the 684x1216 page, the empty-state choice, goal percent, line fitting with an ellipsis flag and the first-run default.
 * Drawing and touch live in app_dashboard.c. Host-tested by tools/home_simple_host_test.py.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "notes_text.h"

/* Persisted widget id of the style (settings.h app_home_component_t) and the total after it was added. */
#define HOME_SIMPLE_ID 9
#define HOME_SIMPLE_COUNT 13   /* every id up to wave 22: 10 = Giá sách, 11 = Bàn đọc, 12 = Tự chọn */
#define HOME_SIMPLE_MAX_TITLE_LINES 3
#define HOME_SIMPLE_MAX_QUOTE_LINES 4
#define HOME_SIMPLE_TILES 4

typedef struct { int x, y, w, h; } hs_rect_t;

typedef struct {
    hs_rect_t card;             /* book card or the empty-state card (same box) */
    hs_rect_t cover, title, author, percent, bar, cta;
    hs_rect_t empty_btn;        /* "Tới kệ sách" button of the empty state */
    hs_rect_t stats, ring, today, streak;
    hs_rect_t tile[HOME_SIMPLE_TILES];
    hs_rect_t quote;            /* h = 0 when there is nothing pinned */
} hs_layout_t;

/// Fixed layout; the quote box exists only when `has_quote`.
void hs_layout(hs_layout_t *l, bool has_quote);
bool hs_rect_hit(const hs_rect_t *r, int x, int y);
/// 0 = a book card, 1 = the empty state ("Chưa đọc sách nào" + shelf button).
int hs_state(bool has_book);
/// Whole percent of the daily goal, clamped to 0..100 (goal 0 = 0).
int hs_goal_pct(uint32_t seconds, unsigned goal_minutes);
/// Wrap text into at most max_lines lines; *truncated is set when text was left over (the caller draws an ellipsis).
int hs_fit_lines(const char *s, int max_w, int max_lines, text_width_fn width, void *ctx, text_span_t *out, bool *truncated);
/// First-run default: the saved byte when present and valid (retired id 3 maps to `clock_id`), otherwise the style "Đơn giản".
uint8_t hs_initial_component(bool saved_present, uint8_t raw, uint8_t clock_id);
