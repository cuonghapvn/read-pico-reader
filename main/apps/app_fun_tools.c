/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: tool views of the "Tiện ích & Trò chơi" page: Pomodoro, habits, to-do (own code).
 * Logic in main/fun/pomodoro.c, habit.c, todo.c; saves on the TF card through fun_store.
 * Pomodoro on e-ink: the countdown shows whole minutes and repaints at most once per minute (only its rectangle);
 * a phase change shows a full-screen notice with a full refresh. The timer runs on the RTC wall clock, so auto-lock
 * and light sleep stay as configured and the state is caught up on wake (and after a reboot, from the save).
 * Wave 5b-2: presets 25/5 and 50/10 next to the custom +/- rows, big seven-segment minute digits (the built-in UI
 * font stops at 72 px), sessions completed today, and a short vibration at a phase end seen on this page (the S31
 * has no buzzer: upstream maps the buzzer API to the vibration motor, metalio_haptic_click(), which follows the
 * "Rung khi chạm" setting). Habits: tap a name for its month view (previous months within the 64-day history).
 */
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "fun_blob.h"
#include "fun_store.h"
#include "fun_ui.h"
#include "habit.h"
#include "metalio_hw.h"
#include "pomodoro.h"
#include "todo.h"
#include "big_text.h"
#include "ui_kit.h"

#define POMO_MAGIC 0x504F4D31u   /* "POM1" */
#define HABIT_MAGIC 0x48414231u  /* "HAB1" */
#define TODO_MAGIC 0x544F4431u   /* "TOD1" */
#define FUN_VERSION 1
#define POMO_VERSION 2   /* 5b-2: sessions today appended; a version 1 save loads as a prefix */

extern pomo_t g_fun_pomo;
extern bool g_fun_pomo_loaded;

/* ================= Pomodoro ================= */
#define POMO_COUNT_RECT ((EpdRect){36, 176, 612, 420})
#define POMO_SET_RECT ((EpdRect){36, 730, 612, 330})
#define POMO_PRESET_BTN(i) ((EpdRect){36 + (i) * 212, 736, 188, 72})
#define POMO_ROW(i) ((EpdRect){36, 824 + (i) * 80, 612, 72})
static int s_pomo_shown = -1;       /* minutes + phase painted last */
static uint8_t s_pomo_notice;       /* 0 none, else 1 + phase entered (POMO_IDLE = set finished) */
static uint16_t s_pomo_notice_cycles;

static void pomo_save(void) { fun_note_save(fun_store_save("pomodoro", POMO_MAGIC, POMO_VERSION, &g_fun_pomo, sizeof(g_fun_pomo))); }
void fun_pomodoro_load(void) {
    pomo_t p;
    pomo_init(&p);
    if (fun_store_load("pomodoro", POMO_MAGIC, POMO_VERSION, &p, sizeof(p)) ||
        fun_store_load("pomodoro", POMO_MAGIC, FUN_VERSION, &p, POMO_V1_SIZE)) { g_fun_pomo = p; pomo_sanitize(&g_fun_pomo); }
    else if (!g_fun_pomo_loaded) pomo_init(&g_fun_pomo);
    g_fun_pomo_loaded = true;
    if (pomo_advance(&g_fun_pomo, fun_now())) pomo_save();
}
static const char *phase_name(int phase) {
    return phase == POMO_WORK ? "Tập trung" : phase == POMO_BREAK ? "Nghỉ ngắn" : phase == POMO_LONG ? "Nghỉ dài" : "Chưa bắt đầu";
}
static int pomo_stamp(int64_t now) { return pomo_display_minutes(&g_fun_pomo, now) + g_fun_pomo.phase * 1000 + g_fun_pomo.paused * 10000; }

/// Seven-segment digits, `h` px tall, centred on `cx`: crisp at any size on e-ink, unlike the 72 px font cap.
static void big_digits(uint8_t *fb, int cx, int y, int h, const char *text) {
    static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   /* bit 0 a .. bit 6 g */
    int n = (int)strlen(text), w = h * 11 / 20, t = h / 8, gap = h / 6, half = h / 2;
    int x = cx - (n * w + (n - 1) * gap) / 2;
    for (int k = 0; k < n; ++k, x += w + gap) {
        if (text[k] < '0' || text[k] > '9') continue;
        uint8_t m = SEG[text[k] - '0'];
        const EpdRect r[7] = {{x, y, w, t}, {x + w - t, y, t, half}, {x + w - t, y + half, t, h - half},
                              {x, y + h - t, w, t}, {x, y + half, t, h - half}, {x, y, t, half}, {x, y + half - t / 2, w, t}};
        for (int sgm = 0; sgm < 7; ++sgm) if (m >> sgm & 1) ui_fill_round_rect(fb, r[sgm], t / 3, 0x10);
    }
}
static void pomo_render_notice(uint8_t *fb) {
    fun_header(fb, "Pomodoro", NULL);
    int phase = s_pomo_notice - 1;
    const char *head = phase == POMO_WORK ? "Hết giờ nghỉ!" : phase == POMO_IDLE ? "Hoàn thành!" : "Hết giờ tập trung!";
    char line[96];
    if (phase == POMO_IDLE) snprintf(line, sizeof(line), "Đã xong %u chu kỳ tập trung", (unsigned)s_pomo_notice_cycles);
    else snprintf(line, sizeof(line), "Tiếp theo: %s %d phút", phase_name(phase), (int)(pomo_phase_seconds(&g_fun_pomo, (pomo_phase_t)phase) / 60));
    epd_fill_rect((EpdRect){36, 300, 612, 360}, 0x20, fb);
    ui_text_box(fb, (EpdRect){56, 360, 572, 120}, 64, head, EPD_DRAW_ALIGN_CENTER, true);
    ui_text_box(fb, (EpdRect){56, 500, 572, 60}, 30, line, EPD_DRAW_ALIGN_CENTER, true);
    if (phase != POMO_IDLE) ui_text_box(fb, (EpdRect){36, 700, 612, 40}, 22, "Hẹn giờ đã tự chuyển sang giai đoạn tiếp theo", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_button(fb, FUN_BTN_CENTER, "Đã biết", false);
}
static void pomo_render(uint8_t *fb) {
    if (s_pomo_notice) { pomo_render_notice(fb); return; }
    pomo_t *p = &g_fun_pomo;
    int64_t now = fun_now();
    fun_header(fb, "Pomodoro", NULL);
    char line[64];
    if (p->phase == POMO_IDLE) snprintf(line, sizeof(line), "%s", "Chưa bắt đầu");
    else snprintf(line, sizeof(line), "%s%s", p->paused ? "Tạm dừng · " : "", phase_name(p->phase));
    ui_text_box(fb, (EpdRect){36, 180, 612, 50}, 32, line, EPD_DRAW_ALIGN_CENTER, false);
    int minutes = p->phase == POMO_IDLE ? p->work_min : pomo_display_minutes(p, now);
    snprintf(line, sizeof(line), "%d", minutes);
    big_digits(fb, FUN_W / 2, 240, 220, line);
    ui_text_box(fb, (EpdRect){36, 470, 612, 36}, 24, p->phase == POMO_IDLE ? "phút tập trung" : "phút còn lại", EPD_DRAW_ALIGN_CENTER, false);
    int per = p->per_long, done = p->cycles % per;
    if (p->phase == POMO_LONG || (p->phase == POMO_IDLE && p->cycles)) done = per;
    for (int i = 0; i < per; ++i) {
        int cx = FUN_W / 2 + (i * 2 - per + 1) * 26, cy = 526;
        if (i < done) epd_fill_circle(cx, cy, 11, 0x20, fb);
        else { epd_draw_circle(cx, cy, 11, 0x40, fb); epd_draw_circle(cx, cy, 10, 0x40, fb); }
    }
    snprintf(line, sizeof(line), "Chu kỳ %d/%d · Hôm nay xong %d phiên", done, per, pomo_today(p, now));
    ui_text_box(fb, (EpdRect){36, 548, 612, 36}, 21, line, EPD_DRAW_ALIGN_CENTER, false);
    const char *main_label = p->phase == POMO_IDLE ? "Bắt đầu" : p->paused ? "Tiếp tục" : "Tạm dừng";
    ui_draw_button(fb, (EpdRect){36, 630, 188, 84}, main_label, p->phase != POMO_IDLE && !p->paused);
    ui_draw_button(fb, (EpdRect){248, 630, 188, 84}, "Bỏ qua", false);
    ui_draw_button(fb, (EpdRect){460, 630, 188, 84}, "Dừng", false);
    int preset = pomo_preset_index(p);
    ui_draw_button(fb, POMO_PRESET_BTN(0), "25/5", preset == 0);
    ui_draw_button(fb, POMO_PRESET_BTN(1), "50/10", preset == 1);
    ui_text_box(fb, (EpdRect){460, 736, 188, 72}, 21, preset < 0 ? "Đang tùy chỉnh" : "hoặc tùy chỉnh", EPD_DRAW_ALIGN_CENTER, false);
    static const char *const names[3] = {"Tập trung", "Nghỉ ngắn", "Nghỉ dài"};
    int values[3] = {p->work_min, p->break_min, p->long_min};
    for (int i = 0; i < 3; ++i) {
        EpdRect r = POMO_ROW(i);
        fun_card(fb, r);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 14, 240, 44}, 24, names[i], EPD_DRAW_ALIGN_LEFT, false);
        snprintf(line, sizeof(line), "%d phút", values[i]);
        ui_text_box(fb, (EpdRect){r.x + 250, r.y + 14, 150, 44}, 24, line, EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, (EpdRect){r.x + 412, r.y + 6, 84, 60}, "-", false);
        ui_draw_button(fb, (EpdRect){r.x + 512, r.y + 6, 84, 60}, "+", false);
    }
    ui_text_box(fb, (EpdRect){36, 1066, 612, 32}, 18, "Máy vẫn tự khóa như cài đặt; hẹn giờ chạy theo đồng hồ", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 1098, 612, 32}, 18, "và cập nhật khi mở lại. Hết giờ máy rung nếu bật «Rung khi chạm».", EPD_DRAW_ALIGN_CENTER, false);
    s_pomo_shown = pomo_stamp(now);
}
static void pomo_show_notice(int phase, uint16_t cycles) { s_pomo_notice = (uint8_t)(1 + phase); s_pomo_notice_cycles = cycles; }
static app_redraw_t pomo_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    pomo_t *p = &g_fun_pomo;
    int64_t now = fun_now();
    if (s_pomo_notice) { if (ui_rect_hit(FUN_BTN_CENTER, x, y)) { s_pomo_notice = 0; return APP_REDRAW_FULL; } return APP_REDRAW_NONE; }
    if (ui_rect_hit((EpdRect){36, 630, 188, 84}, x, y)) {
        if (p->phase == POMO_IDLE) pomo_start(p, now); else if (p->paused) pomo_resume(p, now); else pomo_pause(p, now);
        pomo_save();
        return fun_repaint(ctx, (EpdRect){36, 176, 612, 540});
    }
    if (ui_rect_hit((EpdRect){248, 630, 188, 84}, x, y) && p->phase != POMO_IDLE) {
        pomo_skip(p, now); pomo_save();
        if (p->phase == POMO_IDLE) { pomo_show_notice(POMO_IDLE, p->cycles); return APP_REDRAW_FULL; }
        return fun_repaint(ctx, (EpdRect){36, 176, 612, 540});
    }
    if (ui_rect_hit((EpdRect){460, 630, 188, 84}, x, y) && p->phase != POMO_IDLE) {
        pomo_stop(p); pomo_save();
        return fun_repaint(ctx, (EpdRect){36, 176, 612, 540});
    }
    for (int i = 0; i < 2; ++i)
        if (ui_rect_hit(POMO_PRESET_BTN(i), x, y) && pomo_preset_index(p) != i && pomo_preset(p, i)) {
            pomo_save();     /* a running phase keeps its end; the new lengths apply from the next phase */
            return fun_repaint(ctx, p->phase == POMO_IDLE ? (EpdRect){36, 176, 612, 884} : POMO_SET_RECT);
        }
    for (int i = 0; i < 3; ++i) {
        EpdRect r = POMO_ROW(i);
        int delta = ui_rect_hit((EpdRect){r.x + 412, r.y, 92, 76}, x, y) ? -1 : ui_rect_hit((EpdRect){r.x + 506, r.y, 106, 76}, x, y) ? 1 : 0;
        if (delta && pomo_adjust(p, i, delta * (i == 0 ? 5 : 1))) {
            pomo_save();
            return fun_repaint(ctx, p->phase == POMO_IDLE ? (EpdRect){36, 176, 612, 884} : POMO_SET_RECT);
        }
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t pomo_tick(app_ctx_t *ctx) {
    pomo_t *p = &g_fun_pomo;
    if (p->phase == POMO_IDLE || p->paused) return APP_REDRAW_NONE;
    int64_t now = fun_now();
    if (pomo_advance(p, now)) {
        pomo_save();
        (void)metalio_haptic_click();      /* the "chime": one short vibration, off when touch vibration is off */
        pomo_show_notice(p->phase, p->cycles);
        return APP_REDRAW_FULL;
    }
    if (!s_pomo_notice && pomo_stamp(now) != s_pomo_shown) return fun_repaint(ctx, POMO_COUNT_RECT);
    return APP_REDRAW_NONE;
}
static void pomo_enter(void) { s_pomo_notice = 0; s_pomo_shown = -1; }
static void pomo_leave(void) { s_pomo_notice = 0; }
static bool pomo_back(void) { if (!s_pomo_notice) return false; s_pomo_notice = 0; return true; }
const fun_view_t fun_pomodoro_view = {"Pomodoro", pomo_enter, pomo_leave, pomo_render, pomo_tap, pomo_tick, pomo_back, NULL};

/* ================= Habits ================= */
static habit_list_t s_habits;
static bool s_habit_edit;
static int s_habit_confirm = -1;
static int s_habit_month = -1, s_habit_delta;   /* 5b-2: habit shown as a month, months back from today */
#define HM_PREV ((EpdRect){36, 172, 184, 72})
#define HM_NEXT ((EpdRect){464, 172, 184, 72})
#define HM_X0 48
#define HM_Y0 304
#define HM_CW 84
#define HM_CH 90
#define HM_GRID ((EpdRect){36, 300, 612, 6 * HM_CH + 110})
#define HABIT_ROW(i) ((EpdRect){36, 216 + (i) * 96, 612, 88})
#define HABIT_CELL_X(k) (290 + (k) * 50)

static void habit_save(void) { fun_note_save(fun_store_save("habits", HABIT_MAGIC, FUN_VERSION, &s_habits, sizeof(s_habits))); }
static void habit_enter(void) {
    int32_t today = fun_today();
    if (!fun_store_load("habits", HABIT_MAGIC, FUN_VERSION, &s_habits, sizeof(s_habits))) habit_init(&s_habits, today == INT32_MIN ? 0 : today);
    habit_sanitize(&s_habits);
    if (today != INT32_MIN) habit_sync(&s_habits, today);
    s_habit_edit = false; s_habit_confirm = -1; s_habit_month = -1;
}
static void habit_leave(void) { s_habit_edit = false; s_habit_confirm = -1; s_habit_month = -1; }
static void habit_render_month(uint8_t *fb, int32_t today) {
    int i = s_habit_month;
    char line[96];
    fun_fit(line, sizeof(line), s_habits.items[i].name, 30);
    fun_header(fb, line, NULL);
    habit_month_t m = habit_month(today, s_habit_delta);
    if (s_habit_delta > habit_month_min_delta(today)) ui_draw_button(fb, HM_PREV, "< Trước", false);
    if (s_habit_delta < 0) ui_draw_button(fb, HM_NEXT, "Sau >", false);
    snprintf(line, sizeof(line), "Tháng %d/%d", m.month, m.year);
    ui_text_box(fb, (EpdRect){220, 172, 244, 72}, 28, line, EPD_DRAW_ALIGN_CENTER, false);
    static const char *const wd[7] = {"T2", "T3", "T4", "T5", "T6", "T7", "CN"};
    for (int k = 0; k < 7; ++k) ui_text_box(fb, (EpdRect){HM_X0 + k * HM_CW, 256, HM_CW, 40}, 20, wd[k], EPD_DRAW_ALIGN_CENTER, false);
    int done_n = 0;
    for (int d = 0; d < m.days; ++d) {
        int cell = m.lead + d;
        int32_t day = m.first + d;
        EpdRect c = {HM_X0 + cell % 7 * HM_CW + 3, HM_Y0 + cell / 7 * HM_CH + 3, HM_CW - 6, HM_CH - 6};
        bool kept = day <= today && day > today - HABIT_HISTORY, done = habit_done(&s_habits, i, day, today);
        char num[12]; snprintf(num, sizeof(num), "%d", d + 1);
        done_n += done;
        if (done) { ui_fill_round_rect(fb, c, 10, 0x30); ui_text_box(fb, c, 26, num, EPD_DRAW_ALIGN_CENTER, true); }
        else if (!kept) { ui_fill_round_rect(fb, c, 10, 0xE4); ui_text_box(fb, c, 22, num, EPD_DRAW_ALIGN_CENTER, false); }
        else { ui_fill_round_rect(fb, c, 10, 0xFF); ui_draw_control_frame(fb, c, 10, habit_editable(day, today) ? 0x30 : 0xA0); ui_text_box(fb, c, 26, num, EPD_DRAW_ALIGN_CENTER, false); }
        if (day == today) ui_draw_control_frame(fb, (EpdRect){c.x - 3, c.y - 3, c.width + 6, c.height + 6}, 12, 0x00);
    }
    int rows = (m.lead + m.days + 6) / 7, below = HM_Y0 + rows * HM_CH + 12;
    snprintf(line, sizeof(line), "Tháng này làm %d ngày · Chuỗi hiện tại %d ngày", done_n, habit_streak(&s_habits, i, today));
    ui_text_box(fb, (EpdRect){36, below, 612, 40}, 21, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, below + 44, 612, 36}, 19, "Chạm một ngày trong 7 ngày gần nhất để đánh dấu hoặc bỏ", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, below + 80, 612, 36}, 19, "Ô xám: ngoài 64 ngày máy lưu, hoặc chưa tới", EPD_DRAW_ALIGN_CENTER, false);
}
static app_redraw_t habit_month_tap(app_ctx_t *ctx, int x, int y, int32_t today) {
    if (ui_rect_hit(HM_PREV, x, y) && s_habit_delta > habit_month_min_delta(today)) { s_habit_delta--; return APP_REDRAW_PAGE; }
    if (ui_rect_hit(HM_NEXT, x, y) && s_habit_delta < 0) { s_habit_delta++; return APP_REDRAW_PAGE; }
    if (x < HM_X0 || x >= HM_X0 + 7 * HM_CW || y < HM_Y0 || y >= HM_Y0 + 6 * HM_CH) return APP_REDRAW_NONE;
    habit_month_t m = habit_month(today, s_habit_delta);
    int d = (y - HM_Y0) / HM_CH * 7 + (x - HM_X0) / HM_CW - m.lead;
    if (d < 0 || d >= m.days || !habit_editable(m.first + d, today)) return APP_REDRAW_NONE;
    habit_toggle(&s_habits, s_habit_month, m.first + d, today); habit_save();
    return fun_repaint(ctx, HM_GRID);
}
static void habit_render(uint8_t *fb) {
    int32_t today = fun_today();
    fun_header(fb, "Thói quen", s_habits.count ? (s_habit_edit ? "Xong" : "Sửa") : NULL);
    if (today == INT32_MIN) {
        ui_text_vc(fb, FUN_W / 2, 430, 24, "Hãy đặt ngày giờ trong Cài đặt trước", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    if (s_habit_month >= 0 && s_habit_month < s_habits.count) { habit_render_month(fb, today); return; }
    static const char *const wd[7] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
    for (int k = 0; k < 7; ++k) {
        int32_t day = today - 6 + k;
        ui_text_box(fb, (EpdRect){HABIT_CELL_X(k) - 4, 168, 52, 40}, 19, k == 6 ? "Nay" : wd[fun_weekday(day)], EPD_DRAW_ALIGN_CENTER, false);
    }
    if (!s_habits.count) ui_text_vc(fb, FUN_W / 2, 430, 24, "Chưa có thói quen nào. Bấm «Thêm thói quen»", EPD_DRAW_ALIGN_CENTER, false);
    for (int i = 0; i < s_habits.count; ++i) {
        EpdRect r = HABIT_ROW(i);
        fun_card(fb, r);
        char name[64], streak[40];
        fun_fit(name, sizeof(name), s_habits.items[i].name, 30);
        ui_text_box(fb, (EpdRect){r.x + 20, r.y + 8, 230, 40}, 23, name, EPD_DRAW_ALIGN_LEFT, false);
        int n = habit_streak(&s_habits, i, today);
        if (n >= HABIT_HISTORY) snprintf(streak, sizeof(streak), "Chuỗi %d+ ngày", HABIT_HISTORY);
        else snprintf(streak, sizeof(streak), n ? "Chuỗi %d ngày" : "Chưa có chuỗi", n);
        ui_text_box(fb, (EpdRect){r.x + 20, r.y + 50, 230, 30}, 17, streak, EPD_DRAW_ALIGN_LEFT, false);
        if (s_habit_edit) {
            ui_draw_button(fb, (EpdRect){r.x + 400, r.y + 10, 196, 68}, s_habit_confirm == i ? "Xóa thật?" : "Xóa", s_habit_confirm == i);
            continue;
        }
        for (int k = 0; k < 7; ++k) {
            EpdRect c = {HABIT_CELL_X(k), r.y + 22, 44, 44};
            if (habit_done(&s_habits, i, today - 6 + k, today)) ui_fill_round_rect(fb, c, 8, 0x30);
            else { ui_fill_round_rect(fb, c, 8, 0xF0); ui_draw_control_frame(fb, c, 8, k == 6 ? 0x20 : 0x90); }
            if (k == 6 && !habit_done(&s_habits, i, today, today)) ui_draw_control_frame(fb, (EpdRect){c.x + 2, c.y + 2, c.width - 4, c.height - 4}, 6, 0x20);
        }
    }
    if (s_habits.count && s_habits.count < HABIT_MAX && !s_habit_edit) ui_text_box(fb, (EpdRect){36, 950, 612, 36}, 19, "Chạm tên thói quen để xem cả tháng", EPD_DRAW_ALIGN_CENTER, false);
    if (s_habits.count < HABIT_MAX && !s_habit_edit) ui_draw_button(fb, (EpdRect){180, 1000, 324, 84}, "Thêm thói quen", false);
    else if (!s_habit_edit) ui_text_box(fb, (EpdRect){36, 1020, 612, 40}, 20, "Đã đủ 8 thói quen", EPD_DRAW_ALIGN_CENTER, false);
}
static void habit_commit(const char *text) {
    int32_t today = fun_today();
    if (today != INT32_MIN && habit_add(&s_habits, text, today)) habit_save();
}
static app_redraw_t habit_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    int32_t today = fun_today();
    if (today == INT32_MIN) return APP_REDRAW_NONE;
    if (s_habit_month >= 0) return long_press ? APP_REDRAW_NONE : habit_month_tap(ctx, x, y, today);
    if (fun_header_action_hit(x, y) && s_habits.count) { s_habit_edit = !s_habit_edit; s_habit_confirm = -1; return APP_REDRAW_PAGE; }
    if (!s_habit_edit && s_habits.count < HABIT_MAX && ui_rect_hit((EpdRect){180, 1000, 324, 84}, x, y)) {
        fun_edit_open("Thêm thói quen", "Ví dụ: Đọc sách 20 phút", HABIT_NAME, habit_commit);
        return APP_REDRAW_PAGE;
    }
    for (int i = 0; i < s_habits.count; ++i) {
        EpdRect r = HABIT_ROW(i);
        if (!ui_rect_hit(r, x, y)) continue;
        if (s_habit_edit) {
            if (x < r.x + 390) break;
            if (s_habit_confirm != i) { s_habit_confirm = i; return fun_repaint(ctx, r); }
            habit_remove(&s_habits, i); habit_save(); s_habit_confirm = -1;
            if (!s_habits.count) s_habit_edit = false;
            return APP_REDRAW_PAGE;
        }
        if (long_press) return APP_REDRAW_NONE;
        if (x < HABIT_CELL_X(0) - 3) { s_habit_month = i; s_habit_delta = 0; return APP_REDRAW_PAGE; }
        for (int k = 0; k < 7; ++k)
            if (x >= HABIT_CELL_X(k) - 3 && x < HABIT_CELL_X(k) + 47) {
                habit_toggle(&s_habits, i, today - 6 + k, today); habit_save();
                return fun_repaint(ctx, r);
            }
        return APP_REDRAW_NONE;
    }
    if (s_habit_confirm >= 0) { int was = s_habit_confirm; s_habit_confirm = -1; return fun_repaint(ctx, HABIT_ROW(was)); }
    return APP_REDRAW_NONE;
}
static app_redraw_t habit_tick(app_ctx_t *ctx) {     /* midnight: shift the grid */
    (void)ctx;
    int32_t today = fun_today();
    if (today == INT32_MIN || today <= s_habits.last_day) return APP_REDRAW_NONE;
    habit_sync(&s_habits, today); habit_save();
    return APP_REDRAW_PAGE;
}
static bool habit_back(void) {
    if (s_habit_month >= 0) { s_habit_month = -1; return true; }
    if (!s_habit_edit) return false;
    s_habit_edit = false; s_habit_confirm = -1; return true;
}
const fun_view_t fun_habit_view = {"Thói quen", habit_enter, habit_leave, habit_render, habit_tap, habit_tick, habit_back, NULL};

/* ================= To-do ================= */
/* wave 13 "Chữ to": 5 taller rows instead of 7 while the switch is on (ui_big_text_active() only inside the page's
 * begin/end in app_fun.c), shared by drawing, hit tests and the partial repaint. */
#define TODO_ROWS_BASE 7
static big_rows_t todo_layout(void) { return big_rows(ui_big_text_active(), 646, TODO_ROWS_BASE, 92, 84); }
#define TODO_ROWS (todo_layout().rows)
static EpdRect todo_row_rect(int i) { big_rows_t l = todo_layout(); return (EpdRect){36, 206 + i * l.pitch, 612, l.h}; }
#define TODO_ROW(i) todo_row_rect(i)
static todo_list_t s_todo;
static int s_todo_page, s_todo_confirm = -1;
static bool s_todo_edit;

static void todo_save(void) { fun_note_save(fun_store_save("todo", TODO_MAGIC, FUN_VERSION, &s_todo, sizeof(s_todo))); }
static void todo_enter(void) {
    if (!fun_store_load("todo", TODO_MAGIC, FUN_VERSION, &s_todo, sizeof(s_todo))) todo_init(&s_todo);
    todo_sanitize(&s_todo);
    s_todo_page = 0; s_todo_confirm = -1; s_todo_edit = false;
}
static void todo_leave(void) { s_todo_edit = false; s_todo_confirm = -1; }
static int todo_pages(void) { int p = (s_todo.count + TODO_ROWS - 1) / TODO_ROWS; return p ? p : 1; }
static void todo_render(uint8_t *fb) {
    fun_header(fb, "Việc cần làm", s_todo.count ? (s_todo_edit ? "Xong" : "Sửa") : NULL);
    if (s_todo_page >= todo_pages()) s_todo_page = todo_pages() - 1;
    char line[160];
    snprintf(line, sizeof(line), "%d việc chưa xong · %d/%d", todo_open_count(&s_todo), s_todo.count, TODO_MAX);
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    if (!s_todo.count) ui_text_vc(fb, FUN_W / 2, 430, 24, "Chưa có việc nào. Bấm «Thêm việc»", EPD_DRAW_ALIGN_CENTER, false);
    for (int i = 0; i < TODO_ROWS; ++i) {
        int index = s_todo_page * TODO_ROWS + i;
        if (index >= s_todo.count) break;
        const todo_item_t *it = &s_todo.items[index];
        EpdRect r = TODO_ROW(i);
        fun_card(fb, r);
        const bool big = ui_big_text_active();
        const int cb = big_len(big, 40);
        EpdRect box = {r.x + 22, r.y + (r.height - cb) / 2, cb, cb};
        if (it->done) {
            ui_fill_round_rect(fb, box, 8, 0x30);
            for (int w = 0; w < 3; ++w) {       /* tick drawn on a 40 px grid, scaled to the box */
                epd_draw_line(box.x + big_len(big, 9), box.y + big_len(big, 20) + w, box.x + big_len(big, 17), box.y + big_len(big, 28) + w, 0xFF, fb);
                epd_draw_line(box.x + big_len(big, 17), box.y + big_len(big, 28) + w, box.x + big_len(big, 31), box.y + big_len(big, 12) + w, 0xFF, fb);
            }
        } else { ui_fill_round_rect(fb, box, 8, 0xFF); ui_draw_control_frame(fb, box, 8, 0x30); }
        fun_fit(line, sizeof(line), it->text, s_todo_edit ? 40 : 60);
        EpdRect tb = {r.x + 22 + cb + 18, r.y + (r.height - big_len(big, 48)) / 2, (s_todo_edit ? 380 : 590) - cb - 18 - 22, big_len(big, 48)};
        ui_text_box(fb, tb, 23, line, EPD_DRAW_ALIGN_LEFT, false);
        if (it->done) {
            int w = ui_text_fixed_width_px(ui_text_effective_px(23), line);
            if (w > tb.width) w = tb.width;
            epd_fill_rect((EpdRect){tb.x, tb.y + tb.height / 2, w, 2}, 0x50, fb);
        }
        if (s_todo_edit) ui_draw_button(fb, (EpdRect){r.x + 400, r.y + 8, 196, r.height - 16}, s_todo_confirm == index ? "Xóa thật?" : "Xóa", s_todo_confirm == index);
    }
    if (todo_pages() > 1) {
        snprintf(line, sizeof(line), "%d/%d", s_todo_page + 1, todo_pages());
        ui_pager_draw_at(fb, line, s_todo_page, todo_pages(), false, -1, FUN_PAGER_TOP);
    }
    if (s_todo.count < TODO_MAX) ui_draw_button(fb, FUN_BTN_LEFT, "Thêm việc", false);
    else ui_text_box(fb, (EpdRect){36, 996, 288, 40}, 19, "Đã đủ 30 việc", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_button(fb, FUN_BTN_RIGHT, "Xóa việc đã xong", false);
}
static void todo_commit(const char *text) {
    if (todo_add(&s_todo, text)) { todo_save(); s_todo_page = (s_todo.count - 1) / TODO_ROWS; }
}
static app_redraw_t todo_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (fun_header_action_hit(x, y) && s_todo.count) { s_todo_edit = !s_todo_edit; s_todo_confirm = -1; return APP_REDRAW_PAGE; }
    int pages = todo_pages();
    int target = pages > 1 ? ui_pager_target(ui_pager_hit_at(x, y, FUN_PAGER_TOP), s_todo_page, pages) : -1;
    if (target >= 0 && target != s_todo_page) { s_todo_page = target; s_todo_confirm = -1; return APP_REDRAW_PAGE; }
    if (s_todo.count < TODO_MAX && ui_rect_hit(FUN_BTN_LEFT, x, y)) {
        fun_edit_open("Thêm việc", "Tối đa 30 việc, mỗi việc một dòng ngắn", TODO_TEXT, todo_commit);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(FUN_BTN_RIGHT, x, y)) {
        if (todo_clear_done(&s_todo)) { todo_save(); s_todo_confirm = -1; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    for (int i = 0; i < TODO_ROWS; ++i) {
        int index = s_todo_page * TODO_ROWS + i;
        EpdRect r = TODO_ROW(i);
        if (index >= s_todo.count || !ui_rect_hit(r, x, y)) continue;
        if (s_todo_edit) {
            if (x < r.x + 390) return APP_REDRAW_NONE;
            if (s_todo_confirm != index) { s_todo_confirm = index; return fun_repaint(ctx, r); }
            todo_remove(&s_todo, index); todo_save(); s_todo_confirm = -1;
            if (!s_todo.count) s_todo_edit = false;
            return APP_REDRAW_PAGE;
        }
        if (long_press) return APP_REDRAW_NONE;
        todo_toggle(&s_todo, index); todo_save();
        return fun_repaint(ctx, (EpdRect){36, 160, 612, 46 + i * todo_layout().pitch + todo_layout().h + 2});   /* the row and the open-count line */
    }
    if (s_todo_confirm >= 0) { s_todo_confirm = -1; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}
static bool todo_back(void) { if (!s_todo_edit) return false; s_todo_edit = false; s_todo_confirm = -1; return true; }
const fun_view_t fun_todo_view = {"Việc cần làm", todo_enter, todo_leave, todo_render, todo_tap, NULL, todo_back, NULL};
