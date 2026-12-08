/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 16: home style "Bàn đọc" (reading desk). Pure helpers only: the fixed layout of the 684x1216 scene and the
 * Vietnamese clock/date strings (the lunar part comes from lunar_vi). Drawing and touch live in app_dashboard.c.
 * Host-tested by tools/home_shelf_host_test.py.
 */
#pragma once
#include <stddef.h>
#include "home_simple.h"

#define HOME_DESK_ID 11

typedef struct {
    hs_rect_t book;                         /* tap = continue reading (cover + text) */
    hs_rect_t cover, title, author, percent, bar;
    hs_rect_t empty_btn;                    /* "Tới kệ sách", inside `book` */
    hs_rect_t clock;                        /* partial refresh once per minute */
    hs_rect_t stats, ring;                  /* tap = monthly record page */
    hs_rect_t note;                         /* sticky note, tap = Notes */
    hs_rect_t cta;                          /* "Đọc tiếp" pill on the desk, same action as `book` */
    hs_rect_t cup, lamp;                    /* decoration */
    hs_rect_t desk_top, drawer[2];
} hd_layout_t;

void hd_layout(hd_layout_t *l);
/// "21:05"; hour/minute are clamped to a valid time.
size_t hd_fmt_time(int hour, int min, char *out, size_t cap);
/// wday 0 = Sunday: "Thứ Ba, 09/12", "Chủ nhật, 13/12".
size_t hd_fmt_date(int wday, int mday, int mon, char *out, size_t cap);
