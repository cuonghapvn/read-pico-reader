/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 20: dictionary lookup inside the reader (included by app_book.c under KIIKO_VI_PROFILE only).
 * Toolbar "Thêm" -> card "Tra từ" -> sheet READER_PANEL_DICT_PICK: the words of the current page as chips (the reader has no
 * text selection, same idea as the 7a sentence picker). Tap a word, tap a next word (up to 4 in a row) for a phrase, "Tra" ->
 * sheet READER_PANEL_DICT_RESULT (shared view main/apps/dict_ui.c: Việt–Việt / Anh–Việt tabs, "Lưu vào Ghi chú"). Both sheets
 * are panels, so the reader is already back in portrait while they are open (wave 21). "Chữ to" applies to the result text.
 */
#include "dict.h"
#include "dict_ui.h"
#define DP_TOP 130
#define DP_MAX 260
#define DP_PAGES_MAX 48
#define DP_AREA_Y (DP_TOP + 150)
#define DP_AREA_BOTTOM 1030
#define DP_CHIP_H 56
#define DP_GAP 8
#define DP_BODY ((EpdRect){36, DP_TOP + 100, 612, 0})

static text_span_t s_dp_w[DP_MAX];             /* words of the page, offsets into s_text */
static int s_dp_n, s_dp_page, s_dp_a, s_dp_b, s_dp_pages;
static int s_dp_first[DP_PAGES_MAX + 1];
static char s_dp_msg[72];

static int dp_chip_w(int i, char *label, size_t cap) {
    size_t len = s_dp_w[i].end - s_dp_w[i].start;
    if (len > cap - 4) { len = cap - 4; while (len && ((unsigned char)s_text[s_dp_w[i].start + len] & 0xC0) == 0x80) --len; }
    memcpy(label, s_text + s_dp_w[i].start, len);
    if (len + 4 <= cap && (size_t)(s_dp_w[i].end - s_dp_w[i].start) > len) { memcpy(label + len, "…", 3); len += 3; }
    label[len] = 0;
    int w = ui_text_fixed_width_px(ui_text_effective_px(24), label) + 32;
    return w < 72 ? 72 : w > 612 ? 612 : w;
}
/// Chips of the page starting at word `first`: fills rects, returns how many fit.
static int dp_flow(int first, EpdRect *out, int max) {
    int x = 36, y = DP_AREA_Y, n = 0;
    char label[48];
    for (int i = first; i < s_dp_n && n < max; ++i) {
        int w = dp_chip_w(i, label, sizeof(label));
        if (x > 36 && x + w > 648) { x = 36; y += DP_CHIP_H + DP_GAP; }
        if (y + DP_CHIP_H > DP_AREA_BOTTOM) break;
        out[n++] = (EpdRect){x, y, w, DP_CHIP_H};
        x += w + DP_GAP;
    }
    return n;
}
static void dp_paginate(void) {
    EpdRect r[DP_MAX];
    s_dp_pages = 0; s_dp_first[0] = 0;
    int first = 0;
    while (first < s_dp_n && s_dp_pages < DP_PAGES_MAX) {
        int n = dp_flow(first, r, DP_MAX);
        if (n < 1) n = 1;
        first += n; s_dp_first[++s_dp_pages] = first;
    }
    if (!s_dp_pages) s_dp_pages = 1;
}
static app_redraw_t dict_close_panel(void) {
    dv_release();
    s_reader_panel = READER_PANEL_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static app_redraw_t rdict_open(app_ctx_t *ctx) {
    size_t p0 = reader_page_offset(s_page);
    size_t p1 = s_page + 1 < book_layout_page_count() ? book_layout_page_start_offset(s_page + 1) : s_text_len;
    if (p1 > s_text_len) p1 = s_text_len;
    s_dp_n = 0; s_dp_page = 0; s_dp_a = s_dp_b = -1; s_dp_msg[0] = 0;
    for (size_t i = p0; s_text && i < p1 && s_dp_n < DP_MAX;) {
        size_t n = dict_word_len(s_text + i, p1 - i);
        if (!n) { ++i; while (i < p1 && ((unsigned char)s_text[i] & 0xC0) == 0x80) ++i; continue; }
        s_dp_w[s_dp_n++] = (text_span_t){(uint32_t)i, (uint32_t)(i + n)};
        i += n;
    }
    if (!s_dp_n) snprintf(s_dp_msg, sizeof(s_dp_msg), "Trang này chưa có từ nào để tra");
    dp_paginate();
    dv_release();
    char title[128] = "";
    if (book_kind() == BOOK_KIND_EPUB) { char au[8]; (void)book_epub_metadata_cached(s_path, title, sizeof(title), au, sizeof(au)); }
    if (!title[0]) copy_text(title, sizeof(title), s_book_title[0] ? s_book_title : s_title);
    dv_set_book(title);
    return rc_open(ctx, READER_PANEL_DICT_PICK);
}
/// The selected stretch joined with single spaces (words of a phrase are consecutive in the page).
static size_t dp_selection(char *out, size_t cap) {
    if (s_dp_a < 0) return 0;
    int a = s_dp_a < s_dp_b ? s_dp_a : s_dp_b, b = s_dp_a < s_dp_b ? s_dp_b : s_dp_a;
    size_t n = 0;
    for (int i = a; i <= b; ++i) {
        size_t len = s_dp_w[i].end - s_dp_w[i].start;
        if (n + len + 2 >= cap) break;
        if (i > a) out[n++] = ' ';
        memcpy(out + n, s_text + s_dp_w[i].start, len); n += len;
    }
    out[n] = 0;
    return n;
}
static void dict_pick_draw(uint8_t *fb) {
    draw_sheet(fb, DP_TOP, "Tra từ");
    ui_text_box(fb, (EpdRect){36, DP_TOP + 96, 612, 34}, 20, "Chạm một từ; chạm từ kế tiếp để tra cụm từ", EPD_DRAW_ALIGN_CENTER, false);
    EpdRect r[DP_MAX];
    if (s_dp_page >= s_dp_pages) s_dp_page = s_dp_pages - 1;
    int first = s_dp_first[s_dp_page], n = dp_flow(first, r, DP_MAX);
    int lo = s_dp_a < s_dp_b ? s_dp_a : s_dp_b, hi = s_dp_a < s_dp_b ? s_dp_b : s_dp_a;
    for (int k = 0; k < n; ++k) {
        char label[48];
        (void)dp_chip_w(first + k, label, sizeof(label));
        bool on = s_dp_a >= 0 && first + k >= lo && first + k <= hi;
        ui_fill_round_rect(fb, r[k], 16, on ? UI_GRAY_BLACK : UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r[k], 16, 0x58);
        ui_text_box(fb, (EpdRect){r[k].x + 8, r[k].y + 4, r[k].width - 16, r[k].height - 8}, 24, label, EPD_DRAW_ALIGN_CENTER, on);
    }
    if (s_dp_pages > 1) {
        char label[16]; snprintf(label, sizeof(label), "%d/%d", s_dp_page + 1, s_dp_pages);
        ui_pager_draw_at(fb, label, s_dp_page, s_dp_pages, false, -1, 1042);
    }
    char sel[DICT_LC_MAX + 8], line[96] = "";
    size_t len = dp_selection(sel, sizeof(sel));
    if (s_dp_msg[0]) snprintf(line, sizeof(line), "%s", s_dp_msg);
    else if (len) snprintf(line, sizeof(line), "Đã chọn: %.60s", sel);
    ui_text_box(fb, (EpdRect){36, 1098, 612, 36}, 21, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_button(fb, (EpdRect){36, 1141, 300, 58}, "Tra", len > 0);
    ui_draw_button(fb, (EpdRect){348, 1141, 300, 58}, "Đóng", false);
}
static app_redraw_t dict_pick_action(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    if (y < DP_TOP || ui_rect_hit((EpdRect){348, 1141, 300, 58}, x, y)) return dict_close_panel();
    char sel[DICT_LC_MAX + 8];
    if (ui_rect_hit((EpdRect){36, 1141, 300, 58}, x, y)) {
        if (!dp_selection(sel, sizeof(sel))) return APP_REDRAW_NONE;
        dv_lookup(sel);
        s_reader_panel = READER_PANEL_DICT_RESULT;
        return APP_REDRAW_PAGE;
    }
    int target = s_dp_pages > 1 ? ui_pager_target(ui_pager_hit_at(x, y, 1042), s_dp_page, s_dp_pages) : -1;
    if (target >= 0 && target != s_dp_page) { s_dp_page = target; return APP_REDRAW_PAGE; }
    EpdRect r[DP_MAX];
    int first = s_dp_first[s_dp_page], n = dp_flow(first, r, DP_MAX);
    for (int k = 0; k < n; ++k) {
        if (!ui_rect_hit(r[k], x, y)) continue;
        int i = first + k;
        s_dp_msg[0] = 0;
        if (s_dp_a < 0 || s_dp_a != s_dp_b || i <= s_dp_a || i - s_dp_a > 3) s_dp_a = s_dp_b = i;
        else s_dp_b = i;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static void dict_result_draw(uint8_t *fb) {
    draw_sheet(fb, DP_TOP, "Tra từ");
    const bool prev = ui_big_text_begin();
    dv_draw(fb, DP_BODY, "Chọn từ khác");
    ui_big_text_end(prev);
}
static app_redraw_t dict_result_action(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    if (y < DP_TOP) return dict_close_panel();
    const bool prev = ui_big_text_begin();
    dv_act_t a = dv_tap(x, y, DP_BODY);
    ui_big_text_end(prev);
    if (a == DV_RIGHT) { s_dp_a = s_dp_b = -1; s_reader_panel = READER_PANEL_DICT_PICK; return APP_REDRAW_PAGE; }
    return a == DV_REDRAW ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
