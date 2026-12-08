/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 22: home style "Tự chọn" (custom grid of blocks; feature learned from TSM Reader, own code). Pure logic only:
 * the 8 grid layouts as data and their cell rectangles, the small/large size class of a cell, the block table (the
 * "no duplicate shortcut in one page" rule), the versioned NVS blob (encode/decode/migrate), moon phase from the date,
 * calendar helpers and the countdown text parser. Drawing, data caches and touch live in home_custom_draw.inc /
 * app_dashboard.c. Host-tested by tools/home_custom_host_test.py.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "home_simple.h"

#define HOME_CUSTOM_ID 12
#define HC_LAYOUTS 8
#define HC_MAX_CELLS 6
#define HC_FRAMES 3                 /* 0 Tiêu đề kẻ, 1 Thẻ nền, 2 Viền mảnh */
#define HC_MSG_MAX 90               /* bytes of the "lời nhắn" text */
#define HC_CD_MAX 48                /* bytes of the countdown text "dd/mm/yyyy tên" */
#define HC_BLOB_VERSION 1
#define HC_BLOB_MAX 160

typedef enum {
    HCB_EMPTY = 0, HCB_BOOK, HCB_CONTINUE, HCB_RECENT, HCB_CLOCK, HCB_FLIP, HCB_DATE, HCB_CALENDAR, HCB_TODAY, HCB_STREAK,
    HCB_WEEK, HCB_PINNED, HCB_QUOTE, HCB_POMO, HCB_HABITS, HCB_TODO, HCB_WEATHER, HCB_FORECAST, HCB_BATTERY, HCB_WIFI,
    HCB_SC_SHELF, HCB_SC_NOTES, HCB_SC_TOOLS, HCB_SC_SETTINGS, HCB_MESSAGE, HCB_NIGHT, HCB_COUNTDOWN, HCB_BOOKSTATS,
    HCB_COUNT
} hc_block_t;

typedef enum { HC_SMALL = 0, HC_LARGE = 1 } hc_size_t;

typedef struct {
    uint8_t layout, frame;
    uint8_t block[HC_MAX_CELLS];    /* hc_block_t per cell, only the first hc_layout_cells(layout) are shown */
    char msg[HC_MSG_MAX + 1];
    char cd[HC_CD_MAX + 1];
} hc_state_t;

/* ---- layouts ---- */
int hc_layout_cells(int layout);                       /* 0 for an invalid id */
const char *hc_layout_name(int layout);
/// Rectangle of a cell (outer gap 6 px to the content area edge, 12 px between cells).
bool hc_cell_rect(int layout, int cell, hs_rect_t *out);
/// Cell index under (x, y) or -1.
int hc_cell_at(int layout, int x, int y);
hc_size_t hc_size_class(int w, int h);

/* ---- blocks ---- */
const char *hc_block_name(int block);
bool hc_block_is_shortcut(int block);
/// Block that refreshes with the minute (clock/date/countdown/night): the page repaints only those rects once a minute.
bool hc_block_is_minute(int block);
/// False when `block` is a shortcut already used by another visible cell (the picker greys it out).
bool hc_block_allowed(const hc_state_t *st, int cell, int block);

/* ---- state ---- */
void hc_defaults(hc_state_t *st);
/// Clamp every field, cut texts at a UTF-8 boundary, turn duplicate shortcuts of the visible cells into HCB_EMPTY.
void hc_sanitize(hc_state_t *st);
/// Change layout: cells that already had a block keep it, new cells take the first unused default block.
void hc_set_layout(hc_state_t *st, int layout);
size_t hc_encode(const hc_state_t *st, uint8_t *out, size_t cap);          /* 0 when cap is too small */
/// Accepts every version up to HC_BLOB_VERSION; unknown block ids become empty. False (st untouched) for any other blob.
bool hc_decode(hc_state_t *st, const uint8_t *in, size_t n);

/* ---- date maths (day = days since 1970-01-01) ---- */
int32_t hc_days_from_civil(int y, int m, int d);
int hc_weekday(int32_t day);                           /* 0 = Sunday */
int hc_month_days(int y, int m);
/// Moon age in tenths of a day (0..295) for a local day number (noon), and the lit percent 0..100.
int hc_moon_age_x10(int32_t day);
int hc_moon_lit_pct(int age_x10);
const char *hc_moon_name(int age_x10);                 /* "Trăng mới" ... */
/// "dd/mm/yyyy tên" or "dd/mm tên" (next occurrence from `today`). False for an invalid date; label may be empty.
bool hc_parse_countdown(const char *text, int32_t today, int32_t *target_day, char *label, size_t cap);
