/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: "Tiện ích & Trò chơi" page (own code for lab-eink-reader, inspired by TSM Reader's feature list).
 * Hub with two sections (tools: Pomodoro, habits, to-do; games: Sudoku, Minesweeper, Caro, and since wave 5b-1
 * Nonogram, Sea Battle, Tic Tac Toe, 2048, dice in app_fun_games2.c), opened from the home
 * page. Each tool/game is a fun_view_t (app_fun_tools.c, app_fun_games.c) with its logic in main/fun/ (host-tested by
 * tools/fun_host_test.py). This file owns navigation, the shared keyboard editor (same partial-update pattern as the
 * OPDS page) and the Pomodoro catch-up tick. Saves go to the TF card (main/fun/fun_store.c).
 * E-ink: entering the page and starting a new game use a full refresh; cell updates repaint only their rectangle.
 */
#include <limits.h>
#include "local_time.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "app.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "esp_timer.h"
#include "fun_blob.h"
#include "fun_ui.h"
#include "pomodoro.h"
#include "read_pico_pmu.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_text_input.h"
#include "weather_icons.h"

#define EDIT_FIELD ((EpdRect){36, 242, 612, 82})

#define HUB_N 14
static const fun_view_t *const s_views[HUB_N] = {&fun_pomodoro_view, &fun_habit_view, &fun_todo_view,
                                                 &fun_sudoku_view, &fun_mines_view, &fun_caro_view, &fun_nonogram_view,
                                                 &fun_sea_view, &fun_ttt_view, &fun_2048_view, &fun_dice_view, &fun_notes_view, &fun_streak_view,
                                                 &fun_weather_view};
static const fun_view_t *s_view;          /* NULL = hub */
static bool s_open_streak, s_open_notes, s_direct;      /* wave 8: opened from the reader, Back returns there */
static bool s_editing, s_save_failed;
static bool s_open_edit, s_edit_direct;          /* wave 22: Home opened the editor directly (app_fun_open_edit); leaving it goes back to Home */
static char s_pend_title[48], s_pend_hint[96], s_pend_init[FUN_EDIT_MAX];
static size_t s_pend_cap;
static void (*s_pend_commit)(const char *);
static char s_edit_buf[FUN_EDIT_MAX], s_edit_title[48], s_edit_hint[96];
static ui_text_edit_t s_edit;
static void (*s_edit_commit)(const char *);
static EpdRect s_area;
static bool s_input_layout, s_input_settle;

/* ---------- shared helpers ---------- */
void fun_fit(char *out, size_t cap, const char *in, size_t max_bytes) {
    size_t bytes = 0;
    const unsigned char *p = (const unsigned char *)(in ? in : "");
    while (*p) {
        size_t n = *p < 0x80 ? 1 : *p < 0xE0 ? 2 : *p < 0xF0 ? 3 : 4;
        if (bytes + n > max_bytes || bytes + n + 1 >= cap) break;
        memcpy(out + bytes, p, n); bytes += n; p += n;
    }
    if (*p && bytes + 4 < cap) { memcpy(out + bytes, "…", 3); bytes += 3; }
    out[bytes] = 0;
}
void fun_header(uint8_t *fb, const char *title, const char *action) {
    const bool big = ui_big_text_suspend();       /* wave 13: the header keeps its size */
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){120, 79, 400, 66}, 32, title, EPD_DRAW_ALIGN_CENTER, false);
    if (action) ui_text_box(fb, (EpdRect){500, 79, 148, 66}, 25, action, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
    ui_big_text_end(big);
}
bool fun_header_action_hit(int x, int y) { return y < 160 && x >= 500; }
void fun_card(uint8_t *fb, EpdRect r) { ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, r, 22, 0x70); }
void fun_cell_text(uint8_t *fb, EpdRect r, int px, const char *text, uint8_t fill) {
    epd_fill_rect(r, fill, fb);
    if (text && text[0]) ui_text_box(fb, r, px, text, EPD_DRAW_ALIGN_CENTER, fill < 0x80);
}
int64_t fun_now(void) {
    time_t now = time(NULL);
    if (now < 1704067200) { const pmu_snapshot_t *pmu = read_pico_pmu_get(); if (pmu && pmu->time_synced) now = (time_t)pmu->unix_sec; }
    return (int64_t)now;
}
int32_t fun_today(void) {
    int64_t now = fun_now();
    return now < 1704067200 ? INT32_MIN : fun_local_day(now, KIIKO_LOCAL_UTC_OFFSET);   /* same offset as the status bar and home calendar */
}
uint32_t fun_seed(void) { return (uint32_t)fun_now() * 2654435761u ^ (uint32_t)esp_timer_get_time(); }
void fun_note_save(bool ok) { s_save_failed = !ok; }

/* ---------- Pomodoro state shared with the hub ---------- */
pomo_t g_fun_pomo;
bool g_fun_pomo_loaded;

/* ---------- hub ---------- */
static const char *const s_names[HUB_N] = {"Pomodoro", "Thói quen", "Việc cần làm", "Sudoku", "Dò mìn", "Cờ caro",
                                           "Nonogram", "Bắn tàu", "Cờ 3x3", "2048", "Xúc xắc", "Ghi chú", "Chuỗi đọc", "Thời tiết"};
static const char *const s_details[HUB_N] = {"Hẹn giờ", "Mỗi ngày", "Ghi việc",
                                             "Ba mức, có ghi chú", "9x9 hoặc 16x16", "Năm quân thắng",
                                             "Tô ô theo số", "Đấu với máy", "Hai mức", "Gộp số", "1 đến 6 viên", "Sổ ghi chú", "Mục tiêu ngày", "Open-Meteo"};
/* one row of 3 tools, then the games in rows of 3 (wave 5b-1: 8 games, 3 rows) */
static EpdRect hub_rect(int i) {
    if (i == 13) return (EpdRect){36 + 2 * 208, 470 + 2 * 210, 196, 196};   /* wave 19: the free slot after the 8 games */
    if (i < 3 || i >= 11) return (EpdRect){36 + (i < 3 ? i : i - 8) * 125, 214, 114, 196};   /* wave 7a/8: 5 tool tiles */
    return (EpdRect){36 + (i - 3) % 3 * 208, 470 + (i - 3) / 3 * 210, 196, 196};
}
static void hub_icon(uint8_t *fb, int i, int cx, int cy) {
    if (i == 0) ui_draw_icon(fb, cx, cy, 52, UI_ICON_CLOCK, 0x20);
    else if (i == 1) ui_draw_icon(fb, cx, cy, 52, UI_ICON_BOOKMARK_CHECK, 0x20);
    else if (i == 2) ui_draw_icon(fb, cx, cy, 52, UI_ICON_LIST, 0x20);
    else if (i == 11) ui_draw_icon(fb, cx, cy, 52, UI_ICON_FILE, 0x20);
    else if (i == 13) weather_icon_draw(fb, cx, cy, 70, WX_ICON_PARTLY, 0x20);   /* wave 19 */
    else if (i == 12) for (int k = 0; k < 4; ++k) ui_fill_round_rect(fb, (EpdRect){cx - 28 + k * 15, cy + 26 - (14 + k * 12), 11, 14 + k * 12}, 3, 0x20);   /* wave 8: rising bars */
    else if (i == 3) ui_draw_icon(fb, cx, cy, 52, UI_ICON_LAYOUT_GRID, 0x20);
    else if (i == 4) {                                   /* mine: disc with spikes */
        for (int k = 0; k < 4; ++k) {
            static const int dx[4] = {1, 0, 1, 1}, dy[4] = {0, 1, 1, -1};
            int r = k < 2 ? 26 : 19;
            for (int w = -1; w <= 1; ++w) epd_draw_line(cx - r * dx[k] + (k == 1) * w, cy - r * dy[k] + (k != 1) * w, cx + r * dx[k] + (k == 1) * w, cy + r * dy[k] + (k != 1) * w, 0x20, fb);
        }
        epd_fill_circle(cx, cy, 16, 0x20, fb);
        epd_fill_circle(cx - 5, cy - 5, 4, 0xF0, fb);
    } else if (i == 6) {                                 /* nonogram: 4x4 grid, some cells filled */
        static const uint16_t on = 0x6F96;
        for (int k = 0; k < 16; ++k) {
            EpdRect c = {cx - 28 + (k % 4) * 14, cy - 28 + (k / 4) * 14, 13, 13};
            if (on >> k & 1) epd_fill_rect(c, 0x20, fb); else ui_draw_control_frame(fb, c, 1, 0x60);
        }
    } else if (i == 7) {                                 /* sea battle: crosshair */
        for (int r = 24; r <= 26; ++r) epd_draw_circle(cx, cy, r, 0x20, fb);
        for (int r = 11; r <= 13; ++r) epd_draw_circle(cx, cy, r, 0x20, fb);
        epd_fill_rect((EpdRect){cx - 32, cy - 1, 64, 3}, 0x20, fb);
        epd_fill_rect((EpdRect){cx - 1, cy - 32, 3, 64}, 0x20, fb);
    } else if (i == 8) {                                 /* tic tac toe: # grid with X and O */
        for (int k = -1; k <= 1; k += 2) { epd_fill_rect((EpdRect){cx + k * 10 - 1, cy - 28, 3, 56}, 0x20, fb); epd_fill_rect((EpdRect){cx - 28, cy + k * 10 - 1, 56, 3}, 0x20, fb); }
        for (int w = -1; w <= 1; ++w) { epd_draw_line(cx - 26 + w, cy - 26, cx - 14 + w, cy - 14, 0x20, fb); epd_draw_line(cx - 14 + w, cy - 26, cx - 26 + w, cy - 14, 0x20, fb); }
        for (int r = 5; r <= 7; ++r) epd_draw_circle(cx + 20, cy + 20, r, 0x20, fb);
    } else if (i == 9) {                                 /* 2048: dark tile with the number */
        EpdRect t = {cx - 40, cy - 24, 80, 48};
        ui_fill_round_rect(fb, t, 10, 0x20);
        ui_text_box(fb, t, 24, "2048", EPD_DRAW_ALIGN_CENTER, true);
    } else if (i == 10) {                                /* dice: five pips */
        static const int px[5] = {-13, 13, 0, -13, 13}, py[5] = {-13, -13, 0, 13, 13};
        ui_draw_control_frame(fb, (EpdRect){cx - 26, cy - 26, 52, 52}, 10, 0x20);
        for (int k = 0; k < 5; ++k) epd_fill_circle(cx + px[k], cy + py[k], 5, 0x20, fb);
    } else {                                             /* caro: X and O */
        for (int w = -2; w <= 2; ++w) { epd_draw_line(cx - 30 + w, cy - 14, cx - 6 + w, cy + 14, 0x20, fb); epd_draw_line(cx - 6 + w, cy - 14, cx - 30 + w, cy + 14, 0x20, fb); }
        for (int r = 12; r <= 16; ++r) epd_draw_circle(cx + 18, cy, r, 0x20, fb);
    }
}
static void render_hub(uint8_t *fb) {
    fun_header(fb, "Tiện ích & Trò chơi", NULL);
    ui_text_box(fb, (EpdRect){36, 166, 612, 44}, 26, "Tiện ích", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, 422, 612, 44}, 26, "Trò chơi", EPD_DRAW_ALIGN_LEFT, false);
    int64_t now = fun_now();
    for (int i = 0; i < HUB_N; ++i) {
        EpdRect r = hub_rect(i);
        fun_card(fb, r);
        hub_icon(fb, i, r.x + r.width / 2, r.y + 54);
        ui_text_box(fb, (EpdRect){r.x + 8, r.y + 96, r.width - 16, 42}, 24, s_names[i], EPD_DRAW_ALIGN_CENTER, false);
        char detail[64];
        if (i == 0 && g_fun_pomo.phase != POMO_IDLE) {
            snprintf(detail, sizeof(detail), "%s · %d phút", g_fun_pomo.paused ? "Dừng" : g_fun_pomo.phase == POMO_WORK ? "Làm" : "Nghỉ",
                     pomo_display_minutes(&g_fun_pomo, now));
        } else snprintf(detail, sizeof(detail), "%s", s_details[i]);
        ui_text_box(fb, (EpdRect){r.x + 8, r.y + 138, r.width - 16, 52}, 18, detail, EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_text_box(fb, (EpdRect){36, 1100, 612, 34}, 19, "Dữ liệu và ván đang chơi được lưu vào thẻ nhớ", EPD_DRAW_ALIGN_CENTER, false);
}

/* ---------- keyboard editor ---------- */
void fun_edit_open_with(const char *title, const char *hint, size_t cap, const char *initial, void (*commit)(const char *text)) {
    if (cap > sizeof(s_edit_buf)) cap = sizeof(s_edit_buf);
    char keep[FUN_EDIT_MAX];                        /* `initial` may point into the buffer owner; copy before clearing */
    snprintf(keep, sizeof(keep), "%s", initial ? initial : "");
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    snprintf(s_edit_title, sizeof(s_edit_title), "%s", title);
    snprintf(s_edit_hint, sizeof(s_edit_hint), "%s", hint);
    s_edit_commit = commit;
    if (cap > 1) fun_copy_utf8(s_edit_buf, cap, keep);
    ui_text_edit_init(&s_edit, s_edit_buf, cap);
    ui_keyboard_begin(&s_edit, false);            /* Telex on */
    s_editing = true;
}
void fun_edit_open(const char *title, const char *hint, size_t cap, void (*commit)(const char *text)) { fun_edit_open_with(title, hint, cap, NULL, commit); }
static void close_editor(bool commit) {
    if (ui_keyboard_pending() && commit) return;
    ui_keyboard_end();
    s_editing = false;
    if (commit && s_edit_commit) { fun_trim(s_edit_buf); if (s_edit_buf[0]) s_edit_commit(s_edit_buf); }
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
}
bool app_fun_editing(void) { return s_editing; }
bool app_fun_save_draft(void) {
    if (!s_editing) return false;
    ui_keyboard_end(); s_editing = false;
    if (s_edit_commit) { fun_trim(s_edit_buf); if (s_edit_buf[0]) s_edit_commit(s_edit_buf); }
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    return true;
}
static void render_edit(uint8_t *fb) {
    fun_header(fb, s_edit_title, "Xong");
    ui_text(fb, 36, 202, 22, "Gõ Telex được", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_input_draw(fb, &s_edit, EDIT_FIELD, 29, false, NULL);
    ui_text_box(fb, (EpdRect){36, 352, 612, 40}, 20, s_edit_hint, EPD_DRAW_ALIGN_LEFT, false);
    ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
}
static app_redraw_t edit_paint(app_ctx_t *ctx, bool field) {
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, UI_SYSTEM_KEYBOARD_TOP, EDIT_FIELD, 29, false, NULL, field);
    s_area = update.area; s_input_layout = update.layout; s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
/* after the editor closed: a direct open from Home returns to Home, anything else repaints the page */
static app_redraw_t edit_left(app_ctx_t *ctx) {
    if (s_edit_direct) { s_edit_direct = false; ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
    return APP_REDRAW_PAGE;
}
static app_redraw_t edit_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS)
        return ui_keyboard_press(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms) ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    bool feedback = ev->type != UI_GESTURE_LONG_PRESS && ui_keyboard_release();
    if (ev->type != UI_GESTURE_TAP) return feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y < 160 && x < 160) { close_editor(false); return edit_left(ctx); }
    if (y < 160 && x > 500) { close_editor(true); return s_editing ? APP_REDRAW_NONE : edit_left(ctx); }
    if (ui_text_input_tap(&s_edit, EDIT_FIELD, 29, false, NULL, x, y)) return edit_paint(ctx, true);
    if (y < UI_SYSTEM_KEYBOARD_TOP) return feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms);
    if (result == UI_KEYBOARD_DONE) { close_editor(true); if (!s_editing) return edit_left(ctx); result = UI_KEYBOARD_CHANGED; }
    return result == UI_KEYBOARD_CHANGED || feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
}

/* ---------- page ---------- */
/* wave 13 "Chữ to": only Ghi chú and Việc cần làm (and the editor opened from them) get the larger text; hub, games,
 * Pomodoro, habits and the streak view never do. */
static bool big_scope(void) { return s_view == &fun_notes_view || s_view == &fun_todo_view || s_view == &fun_dict_view; }
static void render_inner(uint8_t *fb) {
    if (s_editing) { render_edit(fb); return; }
    if (s_view) s_view->render(fb); else render_hub(fb);
    if (s_save_failed) ui_text_box(fb, (EpdRect){36, 1150, 612, 34}, 18, "Không lưu được vào thẻ nhớ; dữ liệu chỉ giữ tới khi tắt máy", EPD_DRAW_ALIGN_CENTER, false);
}
static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    const bool prev = big_scope() ? ui_big_text_begin() : ui_big_text_suspend();
    render_inner(fb);
    ui_big_text_end(prev);
}
app_redraw_t fun_repaint(app_ctx_t *ctx, EpdRect area) {
    render(ctx, ctx->fb);
    s_area = area;
    return APP_REDRAW_AREA;
}
static void leave_view(void) { if (s_view && s_view->leave) s_view->leave(); }
static const fun_view_t *s_from;              /* wave 20: the view that opened the current one (Ghi chú -> Tra từ) */
void fun_open_view(const fun_view_t *v) {
    const fun_view_t *from = s_view;
    leave_view();
    s_from = from; s_view = v;
    if (v && v->enter) v->enter();
}
static bool go_back(void) {
    if (s_editing) { close_editor(false); if (s_edit_direct) { s_edit_direct = false; return false; } return true; }
    if (s_from) { leave_view(); s_view = s_from; s_from = NULL; if (s_view->enter) s_view->enter(); return true; }
    if (s_view && s_direct) { leave_view(); s_view = NULL; s_direct = false; return false; }   /* false = leave the page, back to the reader */
    if (s_view && s_view->back && s_view->back()) return true;
    if (s_view) { leave_view(); s_view = NULL; return true; }
    return false;
}
static app_redraw_t fun_gesture_inner(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (s_editing) return edit_gesture(ctx, ev);
    if (s_view && s_view->swipe && ev->y0 >= 160 && ev->type >= UI_GESTURE_SWIPE_L && ev->type <= UI_GESTURE_SWIPE_D)
        return s_view->swipe(ctx, (int)(ev->type - UI_GESTURE_SWIPE_L));
    bool long_press = ev->type == UI_GESTURE_LONG_PRESS;
    if (ev->type != UI_GESTURE_TAP && !long_press) return APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y < 160 && x < 120) {
        if (long_press) return APP_REDRAW_NONE;
        if (go_back()) return APP_REDRAW_PAGE;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    if (s_view) {
        app_redraw_t r = s_view->tap(ctx, x, y, long_press);
        return s_editing ? APP_REDRAW_PAGE : r;
    }
    if (long_press) return APP_REDRAW_NONE;
    for (int i = 0; i < HUB_N; ++i) if (ui_rect_hit(hub_rect(i), x, y)) {
        s_view = s_views[i];
        if (s_view->enter) s_view->enter();
        return APP_REDRAW_FULL;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t fun_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    const bool prev = big_scope() ? ui_big_text_begin() : ui_big_text_suspend();   /* editor field px must match its render */
    app_redraw_t r = fun_gesture_inner(ctx, ev);
    ui_big_text_end(prev);
    return r;
}
static app_redraw_t fun_key(app_ctx_t *ctx, int key) {
    if (key != UI_KEY_1) return APP_REDRAW_NONE;
    if (go_back()) return APP_REDRAW_PAGE;
    ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static app_redraw_t fun_tick_inner(app_ctx_t *ctx) {
    if (s_editing) {
        if (ctx->consumed) return APP_REDRAW_NONE;
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0, ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED ||
            ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return edit_paint(ctx, false);
        return APP_REDRAW_NONE;
    }
    if (s_view && s_view->tick) return s_view->tick(ctx);
    if (!s_view && g_fun_pomo.phase != POMO_IDLE) {      /* hub card shows the running timer: once per minute */
        static int shown = -1;
        int m = pomo_display_minutes(&g_fun_pomo, fun_now()) + g_fun_pomo.phase * 1000 + g_fun_pomo.paused * 100000;
        if (m != shown) { shown = m; return fun_repaint(ctx, hub_rect(0)); }
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t fun_tick(app_ctx_t *ctx) {
    const bool prev = big_scope() ? ui_big_text_begin() : ui_big_text_suspend();
    app_redraw_t r = fun_tick_inner(ctx);
    ui_big_text_end(prev);
    return r;
}
static bool fun_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_AREA || !s_editing) return false;
    if (s_input_settle) {
        guard_draw_result(ctx->hl, update_display_area_full_with(ctx->hl, &E0470_WAVEFORM, MODE_GL16, s_area));
        s_input_settle = false;
        return true;
    }
    guard_draw_result(ctx->hl, update_display_area_diff_with(ctx->hl, s_input_layout ? &E0470_WAVEFORM : &E0470_FOLLOW_WAVEFORM,
                                                             s_input_layout ? MODE_GL16 : MODE_DU, s_area));
    return true;
}
static EpdRect fun_area(app_ctx_t *ctx) { (void)ctx; return s_area; }
static bool fun_edge_back(app_ctx_t *ctx) { (void)ctx; return true; }
static bool fun_back_swipe_area(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    (void)ctx;
    if (s_view && s_view->swipe && !s_editing) return ev->y0 < 160;     /* 2048 owns swipes below the header */
    return !s_editing || ev->y0 < UI_SYSTEM_KEYBOARD_TOP;
}

extern void fun_pomodoro_load(void);
static void fun_enter(app_ctx_t *ctx) {
    s_view = NULL; s_from = NULL; s_editing = false; s_save_failed = false; s_direct = false;
    s_edit_direct = false;
    if (s_open_edit) { s_open_edit = false; fun_edit_open_with(s_pend_title, s_pend_hint, s_pend_cap, s_pend_init, s_pend_commit); s_edit_direct = true; }
    fun_pomodoro_load();
    if (s_open_streak) { s_open_streak = false; s_view = &fun_streak_view; s_direct = true; s_view->enter(); }
    if (s_open_notes) { s_open_notes = false; s_view = &fun_notes_view; s_direct = true; s_view->enter(); }   /* wave 12: home shortcut */
}
void app_fun_open_streak(int tab) { app_fun_streak_start_tab(tab); s_open_streak = true; }
void app_fun_open_notes(void) { s_open_notes = true; }
/// Wave 22: the next entry of the page opens the keyboard editor directly (Home "Tự chọn" message/countdown); Done or Back returns to Home.
void app_fun_open_edit(const char *title, const char *hint, size_t cap, const char *initial, void (*commit)(const char *)) {
    snprintf(s_pend_title, sizeof(s_pend_title), "%s", title);
    snprintf(s_pend_hint, sizeof(s_pend_hint), "%s", hint);
    snprintf(s_pend_init, sizeof(s_pend_init), "%s", initial ? initial : "");
    s_pend_cap = cap; s_pend_commit = commit; s_open_edit = true;
}
static void fun_stop(app_ctx_t *ctx) {
    (void)ctx;
    if (s_editing) { ui_keyboard_end(); s_editing = false; memset(s_edit_buf, 0, sizeof(s_edit_buf)); }
    leave_view();
}
static void fun_exit(app_ctx_t *ctx) { fun_stop(ctx); s_view = NULL; }

const app_desc_t app_fun = {
    .title = "Tiện ích & Trò chơi",
    .detail = "Pomodoro, thói quen, việc cần làm và 8 trò chơi",
    .enter_full = true,
    .binary_ui = false,
    .edge_back_enabled = fun_edge_back,
    .back_swipe_area = fun_back_swipe_area,
    .on_enter = fun_enter,
    .on_exit = fun_exit,
    .on_media_lost = fun_stop,
    .on_before_lock = fun_stop,
    .render = render,
    .present = fun_present,
    .area_hint = fun_area,
    .on_tick = fun_tick,
    .on_gesture = fun_gesture,
    .on_key = fun_key,
};
