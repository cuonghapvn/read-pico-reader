/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: tool views of the "Tiện ích & Trò chơi" page: Pomodoro, habits, to-do (own code).
 * Logic in main/fun/pomodoro.c, habit.c, todo.c; saves on the TF card through fun_store.
 * Pomodoro on e-ink: the countdown shows whole minutes and repaints at most once per minute (only its rectangle);
 * a phase change shows a full-screen notice with a full refresh. The timer runs on the RTC wall clock, so auto-lock
 * and light sleep stay as configured and the state is caught up on wake (and after a reboot, from the save).
 */
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "fun_blob.h"
#include "fun_store.h"
#include "fun_ui.h"
#include "habit.h"
#include "pomodoro.h"
#include "todo.h"
#include "ui_kit.h"

#define POMO_MAGIC 0x504F4D31u   /* "POM1" */
#define HABIT_MAGIC 0x48414231u  /* "HAB1" */
#define TODO_MAGIC 0x544F4431u   /* "TOD1" */
#define FUN_VERSION 1

extern pomo_t g_fun_pomo;
extern bool g_fun_pomo_loaded;

/* ================= Pomodoro ================= */
#define POMO_COUNT_RECT ((EpdRect){36, 176, 612, 420})
#define POMO_SET_RECT ((EpdRect){36, 760, 612, 300})
static int s_pomo_shown = -1;       /* minutes + phase painted last */
static uint8_t s_pomo_notice;       /* 0 none, else 1 + phase entered (POMO_IDLE = set finished) */
static uint16_t s_pomo_notice_cycles;

static void pomo_save(void) { fun_note_save(fun_store_save("pomodoro", POMO_MAGIC, FUN_VERSION, &g_fun_pomo, sizeof(g_fun_pomo))); }
void fun_pomodoro_load(void) {
    pomo_t p;
    if (fun_store_load("pomodoro", POMO_MAGIC, FUN_VERSION, &p, sizeof(p))) { g_fun_pomo = p; pomo_sanitize(&g_fun_pomo); }
    else if (!g_fun_pomo_loaded) pomo_init(&g_fun_pomo);
    g_fun_pomo_loaded = true;
    if (pomo_advance(&g_fun_pomo, fun_now())) pomo_save();
}
static const char *phase_name(int phase) {
    return phase == POMO_WORK ? "Tập trung" : phase == POMO_BREAK ? "Nghỉ ngắn" : phase == POMO_LONG ? "Nghỉ dài" : "Chưa bắt đầu";
}
static int pomo_stamp(int64_t now) { return pomo_display_minutes(&g_fun_pomo, now) + g_fun_pomo.phase * 1000 + g_fun_pomo.paused * 10000; }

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
    ui_text_box(fb, (EpdRect){36, 196, 612, 50}, 32, line, EPD_DRAW_ALIGN_CENTER, false);
    int minutes = p->phase == POMO_IDLE ? p->work_min : pomo_display_minutes(p, now);
    snprintf(line, sizeof(line), "%d", minutes);
    ui_text_box(fb, (EpdRect){36, 256, 612, 200}, 170, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 462, 612, 40}, 24, p->phase == POMO_IDLE ? "phút tập trung" : "phút còn lại", EPD_DRAW_ALIGN_CENTER, false);
    int per = p->per_long, done = p->cycles % per;
    if (p->phase == POMO_LONG || (p->phase == POMO_IDLE && p->cycles)) done = per;
    for (int i = 0; i < per; ++i) {
        int cx = FUN_W / 2 + (i * 2 - per + 1) * 26, cy = 540;
        if (i < done) epd_fill_circle(cx, cy, 11, 0x20, fb);
        else { epd_draw_circle(cx, cy, 11, 0x40, fb); epd_draw_circle(cx, cy, 10, 0x40, fb); }
    }
    snprintf(line, sizeof(line), "Chu kỳ %d/%d", done, per);
    ui_text_box(fb, (EpdRect){36, 560, 612, 34}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    const char *main_label = p->phase == POMO_IDLE ? "Bắt đầu" : p->paused ? "Tiếp tục" : "Tạm dừng";
    ui_draw_button(fb, (EpdRect){36, 630, 188, 84}, main_label, p->phase != POMO_IDLE && !p->paused);
    ui_draw_button(fb, (EpdRect){248, 630, 188, 84}, "Bỏ qua", false);
    ui_draw_button(fb, (EpdRect){460, 630, 188, 84}, "Dừng", false);
    static const char *const names[3] = {"Tập trung", "Nghỉ ngắn", "Nghỉ dài"};
    int values[3] = {p->work_min, p->break_min, p->long_min};
    for (int i = 0; i < 3; ++i) {
        EpdRect r = {36, 760 + i * 100, 612, 88};
        fun_card(fb, r);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 20, 240, 48}, 25, names[i], EPD_DRAW_ALIGN_LEFT, false);
        snprintf(line, sizeof(line), "%d phút", values[i]);
        ui_text_box(fb, (EpdRect){r.x + 250, r.y + 20, 150, 48}, 25, line, EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, (EpdRect){r.x + 412, r.y + 10, 84, 68}, "-", false);
        ui_draw_button(fb, (EpdRect){r.x + 512, r.y + 10, 84, 68}, "+", false);
    }
    ui_text_box(fb, (EpdRect){36, 1068, 612, 32}, 18, "Máy vẫn tự khóa như cài đặt; hẹn giờ chạy theo đồng hồ", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 1100, 612, 32}, 18, "và cập nhật khi mở lại. Cứ 4 chu kỳ có một lần nghỉ dài.", EPD_DRAW_ALIGN_CENTER, false);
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
    for (int i = 0; i < 3; ++i) {
        EpdRect r = {36, 760 + i * 100, 612, 88};
        int delta = ui_rect_hit((EpdRect){r.x + 412, r.y, 92, 88}, x, y) ? -1 : ui_rect_hit((EpdRect){r.x + 506, r.y, 106, 88}, x, y) ? 1 : 0;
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
#define HABIT_ROW(i) ((EpdRect){36, 216 + (i) * 96, 612, 88})
#define HABIT_CELL_X(k) (290 + (k) * 50)

static void habit_save(void) { fun_note_save(fun_store_save("habits", HABIT_MAGIC, FUN_VERSION, &s_habits, sizeof(s_habits))); }
static void habit_enter(void) {
    int32_t today = fun_today();
    if (!fun_store_load("habits", HABIT_MAGIC, FUN_VERSION, &s_habits, sizeof(s_habits))) habit_init(&s_habits, today == INT32_MIN ? 0 : today);
    habit_sanitize(&s_habits);
    if (today != INT32_MIN) habit_sync(&s_habits, today);
    s_habit_edit = false; s_habit_confirm = -1;
}
static void habit_leave(void) { s_habit_edit = false; s_habit_confirm = -1; }
static void habit_render(uint8_t *fb) {
    int32_t today = fun_today();
    fun_header(fb, "Thói quen", s_habits.count ? (s_habit_edit ? "Xong" : "Sửa") : NULL);
    if (today == INT32_MIN) {
        ui_text_vc(fb, FUN_W / 2, 430, 24, "Hãy đặt ngày giờ trong Cài đặt trước", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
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
static bool habit_back(void) { if (!s_habit_edit) return false; s_habit_edit = false; s_habit_confirm = -1; return true; }
const fun_view_t fun_habit_view = {"Thói quen", habit_enter, habit_leave, habit_render, habit_tap, habit_tick, habit_back, NULL};

/* ================= To-do ================= */
#define TODO_ROWS 7
#define TODO_ROW(i) ((EpdRect){36, 206 + (i) * 92, 612, 84})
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
        EpdRect box = {r.x + 22, r.y + 22, 40, 40};
        if (it->done) {
            ui_fill_round_rect(fb, box, 8, 0x30);
            for (int w = 0; w < 3; ++w) { epd_draw_line(box.x + 9, box.y + 20 + w, box.x + 17, box.y + 28 + w, 0xFF, fb); epd_draw_line(box.x + 17, box.y + 28 + w, box.x + 31, box.y + 12 + w, 0xFF, fb); }
        } else { ui_fill_round_rect(fb, box, 8, 0xFF); ui_draw_control_frame(fb, box, 8, 0x30); }
        fun_fit(line, sizeof(line), it->text, s_todo_edit ? 40 : 60);
        EpdRect tb = {r.x + 80, r.y + 18, s_todo_edit ? 300 : 510, 48};
        ui_text_box(fb, tb, 23, line, EPD_DRAW_ALIGN_LEFT, false);
        if (it->done) {
            int w = ui_text_fixed_width_px(ui_text_effective_px(23), line);
            if (w > tb.width) w = tb.width;
            epd_fill_rect((EpdRect){tb.x, tb.y + 24, w, 2}, 0x50, fb);
        }
        if (s_todo_edit) ui_draw_button(fb, (EpdRect){r.x + 400, r.y + 8, 196, 68}, s_todo_confirm == index ? "Xóa thật?" : "Xóa", s_todo_confirm == index);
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
        return fun_repaint(ctx, (EpdRect){36, 160, 612, 132 + i * 92});   /* the row and the open-count line */
    }
    if (s_todo_confirm >= 0) { s_todo_confirm = -1; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}
static bool todo_back(void) { if (!s_todo_edit) return false; s_todo_edit = false; s_todo_confirm = -1; return true; }
const fun_view_t fun_todo_view = {"Việc cần làm", todo_enter, todo_leave, todo_render, todo_tap, NULL, todo_back, NULL};
