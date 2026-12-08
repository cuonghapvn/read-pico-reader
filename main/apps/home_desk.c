/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 16: see home_desk.h. */
#include "home_desk.h"
#include <stdio.h>

void hd_layout(hd_layout_t *l) {
    *l = (hd_layout_t){0};
    l->book = (hs_rect_t){36, 180, 288, 512};
    l->cover = (hs_rect_t){52, 196, 224, 306};
    l->title = (hs_rect_t){44, 514, 272, 80};
    l->author = (hs_rect_t){44, 596, 272, 30};
    l->percent = (hs_rect_t){44, 634, 272, 30};
    l->bar = (hs_rect_t){44, 672, 272, 8};
    l->empty_btn = (hs_rect_t){52, 444, 256, 60};
    l->clock = (hs_rect_t){344, 192, 304, 156};
    l->stats = (hs_rect_t){344, 364, 304, 104};
    l->ring = (hs_rect_t){356, 382, 68, 68};
    l->note = (hs_rect_t){344, 486, 304, 198};
    l->cta = (hs_rect_t){150, 730, 260, 56};
    l->cup = (hs_rect_t){52, 756, 80, 76};
    l->lamp = (hs_rect_t){488, 696, 150, 136};
    l->desk_top = (hs_rect_t){36, 832, 612, 24};
    l->drawer[0] = (hs_rect_t){64, 878, 260, 112};
    l->drawer[1] = (hs_rect_t){360, 878, 260, 112};
}

size_t hd_fmt_time(int hour, int min, char *out, size_t cap) {
    if (hour < 0 || hour > 23) hour = 0;
    if (min < 0 || min > 59) min = 0;
    int n = snprintf(out, cap, "%02d:%02d", hour, min);
    return n < 0 ? 0 : (size_t)n;
}

size_t hd_fmt_date(int wday, int mday, int mon, char *out, size_t cap) {
    static const char *const names[7] = {"Chủ nhật", "Thứ Hai", "Thứ Ba", "Thứ Tư", "Thứ Năm", "Thứ Sáu", "Thứ Bảy"};
    if (wday < 0 || wday > 6) wday = 0;
    int n = snprintf(out, cap, "%s, %02d/%02d", names[wday], mday, mon);
    return n < 0 ? 0 : (size_t)n;
}
