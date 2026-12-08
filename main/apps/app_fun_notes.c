/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7a: "Ghi chú" tile of the "Tiện ích & Trò chơi" hub (own code). Two tabs over the stores of
 * main/notes/notes_store.c: Ghi chú (typed with the Telex keyboard, edit, delete with confirm) and Trích dẫn (saved from the
 * reader's "Trích" tool, read-only here, delete with confirm, "Mở sách" jumps to the saved place when the book is still on
 * the card). Newest first, six rows per page, 200 items per tab. Saves go to the TF card on every change.
 * A typed note is limited to NOTE_EDIT_CAP bytes: the shared input field is a single scrolling line, and 2 KB of
 * text in it would re-measure too much per key press (shortcut: raise it after a real-device check; the store takes 2047).
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "app_content_open.h"
#include "fun_blob.h"
#include "fun_ui.h"
#include "local_time.h"
#include "notes_store.h"
#include "notes_text.h"
#include "settings.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "big_text.h"

extern const app_desc_t app_book;
#define NOTE_EDIT_CAP 600
/* wave 13 "Chữ to": fewer, taller rows and fewer detail lines while the switch is on (ui_big_text_active() is true only
 * inside the page's begin/end in app_fun.c), so the same helpers serve drawing and hit tests. */
#define ROWS 6
#define ROWS_AVAIL 602
static big_rows_t rows_layout(void) { return big_rows(ui_big_text_active(), ROWS_AVAIL, ROWS, 96, 88); }
static int rows_n(void) { return rows_layout().rows; }
static EpdRect row_rect(int i) { big_rows_t l = rows_layout(); return (EpdRect){36, 250 + i * l.pitch, 612, l.h}; }
#define ROW(i) row_rect(i)
#define TAB(i) ((EpdRect){36 + (i) * 312, 170, 300, 64})
#define CARD ((EpdRect){36, 176, 612, 760})
#define LINES_BASE 14
#define LINE_PITCH_BASE 40
#define LINES_VISIBLE lines_visible()
#define LINE_PITCH line_pitch()
static int line_pitch(void) { return big_len(ui_big_text_active(), LINE_PITCH_BASE); }
static int lines_visible(void) { return ui_big_text_active() ? (760 - 192) / line_pitch() : LINES_BASE; }
#define NOTE_LINES_MAX 96
#define PIN_BTN ((EpdRect){36, 1076, 612, 72})

static note_list_t s_lists[2];
static bool s_loaded, s_bad[2];
static int s_tab, s_page, s_detail = -1, s_scroll, s_line_count;
static bool s_confirm;
static char s_msg[96];
static text_span_t s_lines[NOTE_LINES_MAX];

static const char *const NAME[2] = {"notes", "quotes"};

static void ensure_loaded(void) {
    if (s_loaded) return;
    for (int k = 0; k < 2; ++k) {
        note_list_init(&s_lists[k], (notes_kind_t)k);
        (void)note_list_load_ex(&s_lists[k], NOTES_DIR, NAME[k], &s_bad[k]);   /* an unreadable file is set aside as .bad on the next save */
    }
    s_loaded = true;
}
static void save(int k) {
    if (s_bad[k]) { note_list_set_aside(NOTES_DIR, NAME[k]); s_bad[k] = false; }
    fun_note_save(note_list_save(&s_lists[k], NOTES_DIR, NAME[k]));
    (void)note_pin_sync(&s_lists[0], &s_lists[1], NOTES_DIR);     /* one-item copy read by the lock screen (7b) */
}
static note_list_t *cur(void) { return &s_lists[s_tab]; }
static int pages(void) { int p = (cur()->count + rows_n() - 1) / rows_n(); return p ? p : 1; }

static void fmt_time(char *out, size_t cap, int64_t t) {
    out[0] = 0;
    if (t < 1704067200) return;
    int64_t local = t + KIIKO_LOCAL_UTC_OFFSET;
    int y, m, d; fun_civil_from_days(fun_local_day(t, KIIKO_LOCAL_UTC_OFFSET), &y, &m, &d);
    snprintf(out, cap, "%02d/%02d/%04d %02d:%02d", d, m, y, (int)(local % 86400) / 3600, (int)(local % 3600) / 60);
}
static int wrap_width(const char *s, size_t len, void *ctx) {
    char b[512]; (void)ctx;
    if (len > sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len); b[len] = 0;
    return ui_text_fixed_width_px(ui_text_effective_px(26), b);
}
static void open_detail(int n) {
    s_detail = n; s_confirm = false; s_scroll = 0; s_msg[0] = 0;
    const note_item_t *it = note_list_newest(cur(), n);
    s_line_count = it ? text_wrap(it->text, strlen(it->text), 570, wrap_width, NULL, s_lines, NOTE_LINES_MAX) : 0;
}

/* ---------- render ---------- */
static void draw_text_slice(uint8_t *fb, EpdRect box, int px, const char *s, size_t len, bool more) {
    char b[300];
    if (len > sizeof(b) - 5) { len = sizeof(b) - 5; while (len && ((unsigned char)s[len] & 0xC0) == 0x80) --len; }
    memcpy(b, s, len); b[len] = 0;
    if (more) strcat(b, "…");
    ui_text_box(fb, box, px, b, EPD_DRAW_ALIGN_LEFT, false);
}
static void render_list(uint8_t *fb) {
    fun_header(fb, "Ghi chú", "Tra từ");     /* wave 20: dictionary */
    char label[40], line[96];
    for (int t = 0; t < 2; ++t) {
        snprintf(label, sizeof(label), "%s · %d", t ? "Trích dẫn" : "Ghi chú", s_lists[t].count);
        ui_draw_button(fb, TAB(t), label, s_tab == t);
    }
    note_list_t *l = cur();
    if (s_page >= pages()) s_page = pages() - 1;
    if (!l->count) {
        ui_text_vc(fb, FUN_W / 2, 430, 24, s_tab ? "Chưa có trích dẫn nào" : "Chưa có ghi chú nào", EPD_DRAW_ALIGN_CENTER, false);
        if (s_tab) {
            ui_text_vc(fb, FUN_W / 2, 480, 20, "Khi đọc sách: bấm Trích ở thanh công cụ,", EPD_DRAW_ALIGN_CENTER, false);
            ui_text_vc(fb, FUN_W / 2, 512, 20, "chọn câu rồi bấm «Lưu trích dẫn»", EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    const bool big = ui_big_text_active();
    for (int i = 0; i < rows_n(); ++i) {
        const note_item_t *it = note_list_newest(l, s_page * rows_n() + i);
        if (!it) break;
        EpdRect r = ROW(i);
        fun_card(fb, r);
        fun_fit(line, sizeof(line), it->text, 90);
        for (char *p = line; *p; ++p) if (*p == '\n') *p = ' ';
        ui_text_box(fb, (EpdRect){r.x + 20, r.y + 8, r.width - 40, big_len(big, 46)}, 24, line, EPD_DRAW_ALIGN_LEFT, false);
        char when[24], meta[140];
        fmt_time(when, sizeof(when), it->time);
        if (s_tab) snprintf(meta, sizeof(meta), "%s%s%s", it->title[0] ? it->title : "Sách", it->chap[0] ? " · " : "", it->chap);
        else snprintf(meta, sizeof(meta), "%s", when);
        if (it->flags & NOTE_FLAG_PINNED) strncat(meta, " · Ghim", sizeof(meta) - strlen(meta) - 1);
        ui_text_box(fb, (EpdRect){r.x + 20, r.y + big_len(big, 54), r.width - 40, big_len(big, 28)}, 18, meta, EPD_DRAW_ALIGN_LEFT, false);
    }
    if (pages() > 1) {
        snprintf(line, sizeof(line), "%d/%d", s_page + 1, pages());
        ui_pager_draw_at(fb, line, s_page, pages(), false, -1, FUN_PAGER_TOP);
    }
    if (!s_tab) {
        if (l->count < NOTES_MAX) ui_draw_button(fb, FUN_BTN_CENTER, "Ghi chú mới", false);
        else ui_text_box(fb, (EpdRect){36, 996, 612, 40}, 19, "Đã đủ 200 ghi chú, hãy xóa bớt", EPD_DRAW_ALIGN_CENTER, false);
    }
    snprintf(line, sizeof(line), s_tab ? "%d/%d trích dẫn · tối đa 1023 byte mỗi trích dẫn" : "%d/%d ghi chú · mỗi ghi chú gõ được khoảng 450 chữ", l->count, NOTES_MAX);
    ui_text_box(fb, (EpdRect){36, 1100, 612, 34}, 19, line, EPD_DRAW_ALIGN_CENTER, false);
}
static void render_detail(uint8_t *fb) {
    const note_item_t *it = note_list_newest(cur(), s_detail);
    fun_header(fb, s_tab ? "Trích dẫn" : "Ghi chú", NULL);
    fun_card(fb, CARD);
    if (!it) return;
    const bool big = ui_big_text_active();
    const int pitch = LINE_PITCH, visible = LINES_VISIBLE;
    for (int i = 0; i < visible && s_scroll + i < s_line_count; ++i) {
        text_span_t sp = s_lines[s_scroll + i];
        draw_text_slice(fb, (EpdRect){54, 192 + i * pitch, 576, pitch - 2}, 26, it->text + sp.start, sp.end - sp.start, false);
    }
    if (s_line_count > visible)
        ui_text_box(fb, (EpdRect){54, 760, 576, big_len(big, 28)}, 17, "Vuốt lên hoặc xuống để cuộn", EPD_DRAW_ALIGN_CENTER, false);
    char when[24], meta[200];
    fmt_time(when, sizeof(when), it->time);
    int y = big ? 796 : 800;
    if (s_tab) {
        if (it->title[0]) { snprintf(meta, sizeof(meta), "%s%s%s", it->author[0] ? it->author : "", it->author[0] ? " · " : "", it->title); ui_text_box(fb, (EpdRect){54, y, 576, big_len(big, 34)}, 22, meta, EPD_DRAW_ALIGN_LEFT, false); y += big_len(big, 38); }
        if (it->chap[0]) { ui_text_box(fb, (EpdRect){54, y, 576, big_len(big, 30)}, 20, it->chap, EPD_DRAW_ALIGN_LEFT, false); y += big_len(big, 34); }
    }
    if (when[0]) ui_text_box(fb, (EpdRect){54, y, 576, big_len(big, 30)}, 20, when, EPD_DRAW_ALIGN_LEFT, false);
    if (!s_confirm) ui_draw_button(fb, PIN_BTN, (it->flags & NOTE_FLAG_PINNED) ? "Bỏ ghim" : "Ghim lên màn khóa", (it->flags & NOTE_FLAG_PINNED) != 0);
    if (s_msg[0]) ui_text_box(fb, (EpdRect){36, 930, 612, 36}, 20, s_msg, EPD_DRAW_ALIGN_CENTER, false);
    if (s_confirm) {
        ui_text_box(fb, (EpdRect){36, 930, 612, 36}, 22, "Xóa mục này?", EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, FUN_BTN_LEFT, "Hủy", false);
        ui_draw_button(fb, FUN_BTN_RIGHT, "Xóa thật", true);
    } else {
        ui_draw_button(fb, FUN_BTN_LEFT, s_tab ? "Mở sách" : "Sửa", false);
        ui_draw_button(fb, FUN_BTN_RIGHT, "Xóa", false);
    }
}
static void render(uint8_t *fb) {
    ensure_loaded();
    if (s_detail >= 0) render_detail(fb); else render_list(fb);
}

/* ---------- input ---------- */
static void enter(void) {
    s_loaded = false; ensure_loaded();
    s_tab = 0; s_page = 0; s_detail = -1; s_confirm = false; s_msg[0] = 0;
}
static void leave(void) {          /* also before lock and on TF loss: every change is already saved; reload on next use */
    if (s_loaded) { note_list_free(&s_lists[0]); note_list_free(&s_lists[1]); }
    s_loaded = false; s_confirm = false;
}
static void commit_new(const char *text) {
    note_add_t r = note_list_add(&s_lists[0], text, NULL, NULL, NULL, NULL, 0, 0, fun_now());
    if (r == NOTE_ADD_OK) { save(0); s_page = 0; }
}
static void commit_edit(const char *text) {
    if (note_list_edit(&s_lists[0], s_detail, text, fun_now())) { save(0); open_detail(0); }
}
static app_redraw_t tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    ensure_loaded();
    if (long_press) return APP_REDRAW_NONE;
    note_list_t *l = cur();
    if (s_detail >= 0) {
        const note_item_t *it = note_list_newest(l, s_detail);
        if (!it) { s_detail = -1; return APP_REDRAW_PAGE; }
        if (s_confirm) {
            if (ui_rect_hit(FUN_BTN_LEFT, x, y)) { s_confirm = false; return APP_REDRAW_PAGE; }
            if (ui_rect_hit(FUN_BTN_RIGHT, x, y)) {
                note_list_remove(l, s_detail); save(s_tab); s_detail = -1; s_confirm = false;
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit(PIN_BTN, x, y)) {
            if (it->flags & NOTE_FLAG_PINNED) { note_pin_clear(&s_lists[0], &s_lists[1]); snprintf(s_msg, sizeof(s_msg), "Đã bỏ ghim"); }
            else {
                note_pin_set(&s_lists[0], &s_lists[1], (notes_kind_t)s_tab, s_detail);
                snprintf(s_msg, sizeof(s_msg), app_settings_lock_style() == 4 ? "Đã ghim lên màn khóa" : "Đã ghim · bật kiểu «Ghi chú ghim» ở Cài đặt");
            }
            save(0); save(1);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(FUN_BTN_RIGHT, x, y)) { s_confirm = true; s_msg[0] = 0; return APP_REDRAW_PAGE; }
        if (ui_rect_hit(FUN_BTN_LEFT, x, y)) {
            if (!s_tab) { fun_edit_open_with("Sửa ghi chú", "Gõ Telex được; bấm Xong để lưu", NOTE_EDIT_CAP, it->text, commit_edit); return APP_REDRAW_PAGE; }
            if (access(it->path, R_OK) != 0 || !app_book_request_open_at(it->path, it->chapter, it->offset)) {
                snprintf(s_msg, sizeof(s_msg), "Sách không còn trên thẻ nhớ");
                return APP_REDRAW_PAGE;
            }
            ctx->request_app = &app_book;
            return APP_REDRAW_NONE;
        }
        return APP_REDRAW_NONE;
    }
    if (fun_header_action_hit(x, y)) { fun_open_view(&fun_dict_view); return APP_REDRAW_FULL; }
    for (int t = 0; t < 2; ++t) if (ui_rect_hit(TAB(t), x, y)) {
        if (t == s_tab) return APP_REDRAW_NONE;
        s_tab = t; s_page = 0; return APP_REDRAW_PAGE;
    }
    int np = pages();
    int target = np > 1 ? ui_pager_target(ui_pager_hit_at(x, y, FUN_PAGER_TOP), s_page, np) : -1;
    if (target >= 0 && target != s_page) { s_page = target; return APP_REDRAW_PAGE; }
    if (!s_tab && l->count < NOTES_MAX && ui_rect_hit(FUN_BTN_CENTER, x, y)) {
        fun_edit_open("Ghi chú mới", "Gõ Telex được; bấm Xong để lưu", NOTE_EDIT_CAP, commit_new);
        return APP_REDRAW_PAGE;
    }
    for (int i = 0; i < rows_n(); ++i)
        if (ui_rect_hit(ROW(i), x, y) && note_list_newest(l, s_page * rows_n() + i)) { open_detail(s_page * rows_n() + i); return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}
static app_redraw_t swipe(app_ctx_t *ctx, int dir) {          /* 2 up, 3 down: scroll a long text */
    (void)ctx;
    if (s_detail < 0 || s_confirm || s_line_count <= LINES_VISIBLE || (dir != 2 && dir != 3)) return APP_REDRAW_NONE;
    int max = s_line_count - LINES_VISIBLE, next = s_scroll + (dir == 2 ? LINES_VISIBLE / 2 : -(LINES_VISIBLE / 2));
    next = next < 0 ? 0 : next > max ? max : next;
    if (next == s_scroll) return APP_REDRAW_NONE;
    s_scroll = next;
    return APP_REDRAW_PAGE;
}
static bool back(void) {
    if (s_detail < 0) return false;
    if (s_confirm) { s_confirm = false; return true; }
    s_detail = -1;
    return true;
}
const fun_view_t fun_notes_view = {"Ghi chú", enter, leave, render, tap, NULL, back, swipe};
