/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 8: "Chuỗi đọc" tile of the "Tiện ích & Trò chơi" hub (own code), also opened from the reader's
 * "Thống kê" > "30 ngày" sheet. Data: main/fun/streak_data.c (own per-day log on the TF card, merged with upstream's 32-day
 * NVS ring). Two tabs. "Chuỗi": current/record streak, this week in minutes (CN..T7, same Sunday-first order as the
 * home calendar), month calendar with counting days filled (previous months with < >), and the minute threshold
 * (1/5/10/15/30). "Mục tiêu": today's minutes against the daily goal, the goal choices (10/20/30/45/60) and a 24-week heat map.
 * The goal is upstream's home goal (settings home_goal, the ring on the home page), so there is one goal, not two.
 * Everything is derived from the log in render(); taps only change the tab, month, threshold or goal.
 */
#include <stdio.h>
#include <string.h>
#include "fun_blob.h"
#include "fun_ui.h"
#include "settings.h"
#include "streak_data.h"
#include "ui_kit.h"

#define TAB(i) ((EpdRect){36 + (i) * 312, 170, 300, 60})
#define MONTH_PREV ((EpdRect){36, 652, 124, 52})
#define MONTH_NEXT ((EpdRect){524, 652, 124, 52})
#define CELL_W 87
#define CELL_H 40
#define GRID_Y 744
#define CHIP(i, y) ((EpdRect){36 + (i) * 124, (y), 116, 60})
#define THRESH_Y 1034
#define GOAL_Y 478
#define HEAT_X 80
#define HEAT_Y 672
#define HEAT_P 23
#define MONTHS_BACK 71

static const char *const WD[7] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
static int s_tab, s_month_off;           /* months back from the current month (0 = this month) */
static bool s_pending_goal_tab;

void app_fun_streak_start_tab(int tab) { s_pending_goal_tab = tab == 1; }

static void enter(void) {
    s_tab = s_pending_goal_tab ? 1 : 0;
    s_pending_goal_tab = false;
    s_month_off = 0;
    fun_note_save(streak_data_refresh());
}
static void leave(void) { fun_note_save(streak_data_save()); }

static void chip(uint8_t *fb, EpdRect r, const char *text, bool on) {
    fun_cell_text(fb, r, 22, text, on ? 0x30 : 0xF4);
    ui_draw_control_frame(fb, r, 4, on ? 0x00 : 0x90);
}
static void card_stat(uint8_t *fb, EpdRect r, const char *label, int value, const char *unit) {
    char num[16];
    snprintf(num, sizeof(num), "%d", value);
    ui_text_box(fb, (EpdRect){r.x, r.y + 8, r.width, 32}, 21, label, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){r.x, r.y + 40, r.width, 84}, 72, num, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){r.x, r.y + 120, r.width, 30}, 20, unit, EPD_DRAW_ALIGN_CENTER, false);
}
static void month_of(int32_t today, int back, int *y, int *m) {
    int cy, cm, cd;
    fun_civil_from_days(today, &cy, &cm, &cd);
    int idx = cy * 12 + (cm - 1) - back;
    *y = idx / 12; *m = idx % 12 + 1;
}

static void render_streak(uint8_t *fb, const streak_log_t *l, int32_t today) {
    int cur = streak_current(l, today), rec = streak_record(l, today), th = streak_threshold_minutes(l);
    EpdRect card = {36, 244, 612, 160};
    fun_card(fb, card);
    card_stat(fb, (EpdRect){36, 248, 306, 150}, "Chuỗi hiện tại", cur, "ngày liên tiếp");
    card_stat(fb, (EpdRect){342, 248, 306, 150}, "Kỷ lục", rec, "ngày liên tiếp");
    ui_fill_rect_fast((EpdRect){341, 264, 1, 128}, 0xB0, fb);
    char line[96];
    int today_min = (int)(streak_seconds(l, today) / 60);
    if (today_min >= th) snprintf(line, sizeof(line), "Hôm nay đã đọc %d phút: tính vào chuỗi", today_min);
    else snprintf(line, sizeof(line), "Hôm nay %d phút, đọc thêm %d phút để tính vào chuỗi", today_min, th - today_min);
    ui_text_box(fb, (EpdRect){36, 408, 612, 32}, 20, line, EPD_DRAW_ALIGN_CENTER, false);

    /* this week */
    uint16_t mins[7]; bool fut[7];
    streak_week(l, today, mins, fut);
    ui_text_box(fb, (EpdRect){36, 446, 612, 34}, 22, "Tuần này (phút mỗi ngày)", EPD_DRAW_ALIGN_LEFT, false);
    int goal = app_settings_home_goal_minutes(), scale = th > goal ? th : goal;
    for (int i = 0; i < 7; ++i) if (mins[i] > scale) scale = mins[i];
    const int base = 604, max_h = 96;
    ui_hairline(fb, base, 36, 612, 0xB0);
    int wd_today = fun_weekday(today);
    for (int i = 0; i < 7; ++i) {
        int cx = 36 + i * 87 + 43;
        int h = fut[i] ? 0 : mins[i] * max_h / scale;
        if (!fut[i] && mins[i] && h < 4) h = 4;
        if (h) ui_fill_round_rect(fb, (EpdRect){cx - 17, base - h, 34, h}, 6, mins[i] >= th ? 0x30 : 0x98);
        if (!fut[i]) {
            char v[16]; snprintf(v, sizeof(v), "%d", mins[i]);
            ui_text_box(fb, (EpdRect){cx - 40, base - h - 28, 80, 26}, 18, v, EPD_DRAW_ALIGN_CENTER, false);
        }
        ui_text_box(fb, (EpdRect){cx - 40, base + 4, 80, 28}, 20, WD[i], EPD_DRAW_ALIGN_CENTER, false);
        if (i == wd_today) ui_fill_rect_fast((EpdRect){cx - 20, base + 34, 40, 3}, 0x00, fb);
    }

    /* month calendar */
    int y, m, first_wd, days; uint32_t marks;
    month_of(today, s_month_off, &y, &m);
    streak_month(l, y, m, today, &first_wd, &days, &marks);
    if (s_month_off < MONTHS_BACK) ui_draw_button(fb, MONTH_PREV, "<", false);
    if (s_month_off > 0) ui_draw_button(fb, MONTH_NEXT, ">", false);
    snprintf(line, sizeof(line), "Tháng %d/%d", m, y);
    ui_text_box(fb, (EpdRect){170, 652, 344, 52}, 28, line, EPD_DRAW_ALIGN_CENTER, false);
    for (int c = 0; c < 7; ++c) ui_text_box(fb, (EpdRect){36 + c * CELL_W, 708, CELL_W, 30}, 19, WD[c], EPD_DRAW_ALIGN_CENTER, false);
    int32_t first = fun_days_from_civil(y, m, 1);
    for (int d = 0; d < days; ++d) {
        int cell = first_wd + d;
        EpdRect c = {36 + cell % 7 * CELL_W + 8, GRID_Y + cell / 7 * CELL_H + 2, CELL_W - 16, CELL_H - 4};
        char num[16]; snprintf(num, sizeof(num), "%d", d + 1);
        bool mark = marks >> d & 1;
        if (mark) { ui_fill_round_rect(fb, c, 8, 0x30); ui_text_box(fb, c, 23, num, EPD_DRAW_ALIGN_CENTER, true); }
        else ui_text_box(fb, c, 23, num, EPD_DRAW_ALIGN_CENTER, false);
        if (first + d == today) ui_draw_control_frame(fb, (EpdRect){c.x - 2, c.y - 2, c.width + 4, c.height + 4}, 10, 0x00);
    }

    /* threshold */
    ui_text_box(fb, (EpdRect){36, 996, 612, 32}, 21, "Một ngày được tính là đã đọc khi đọc từ", EPD_DRAW_ALIGN_LEFT, false);
    for (int i = 0; i < STREAK_THRESHOLD_N; ++i) {
        char t[16]; snprintf(t, sizeof(t), "%d phút", streak_threshold_choices()[i]);
        chip(fb, CHIP(i, THRESH_Y), t, l->threshold_idx == i);
    }
    ui_text_box(fb, (EpdRect){36, 1102, 612, 30}, 18, "Kỷ lục tính trên 6 năm gần nhất máy còn lưu", EPD_DRAW_ALIGN_CENTER, false);
}

static const uint8_t HEAT_FILL[4] = {0xEC, 0xB4, 0x70, 0x28};

static void render_goal(uint8_t *fb, const streak_log_t *l, int32_t today) {
    int goal = app_settings_home_goal_minutes();
    uint32_t sec = streak_seconds(l, today);
    int mins = (int)(sec / 60);
    fun_card(fb, (EpdRect){36, 244, 612, 190});
    ui_text_box(fb, (EpdRect){36, 254, 612, 32}, 22, "Hôm nay", EPD_DRAW_ALIGN_CENTER, false);
    char line[96];
    snprintf(line, sizeof(line), "%d / %d phút", mins, goal);
    ui_text_box(fb, (EpdRect){36, 290, 612, 70}, 54, line, EPD_DRAW_ALIGN_CENTER, false);
    EpdRect track = {66, 372, 552, 16};
    ui_fill_round_rect(fb, track, 8, 0xD0);
    EpdRect fill = track;
    uint32_t goal_sec = (uint32_t)goal * 60;
    fill.width = sec >= goal_sec ? track.width : (int)((uint64_t)track.width * sec / goal_sec);
    if (fill.width >= 8) ui_fill_round_rect(fb, fill, 8, 0x40);
    if (sec >= goal_sec) snprintf(line, sizeof(line), "Đã đạt mục tiêu hôm nay");
    else if (!sec) snprintf(line, sizeof(line), "Hôm nay chưa đọc");
    else snprintf(line, sizeof(line), "Còn %d phút nữa là đạt mục tiêu", (int)((goal_sec - sec + 59) / 60));
    ui_text_box(fb, (EpdRect){36, 396, 612, 32}, 21, line, EPD_DRAW_ALIGN_CENTER, false);

    ui_text_box(fb, (EpdRect){36, 442, 612, 32}, 22, "Mục tiêu mỗi ngày", EPD_DRAW_ALIGN_LEFT, false);
    int gi = streak_goal_index(goal);
    for (int i = 0; i < STREAK_GOAL_N; ++i) {
        char t[16]; snprintf(t, sizeof(t), "%d phút", streak_goal_choices()[i]);
        chip(fb, CHIP(i, GOAL_Y), t, gi == i);
    }
    ui_text_box(fb, (EpdRect){36, 546, 612, 30}, 18, "Cũng là mục tiêu của vòng tròn ở màn hình chính", EPD_DRAW_ALIGN_LEFT, false);

    ui_text_box(fb, (EpdRect){36, 590, 612, 34}, 22, "24 tuần gần đây", EPD_DRAW_ALIGN_LEFT, false);
    for (int r = 0; r < 7; r += 2)
        ui_text_box(fb, (EpdRect){32, HEAT_Y + r * HEAT_P, 44, 22}, 17, WD[r], EPD_DRAW_ALIGN_LEFT, false);
    for (int c = 0; c < STREAK_HEAT_WEEKS; ++c) {
        int cy, cm, cd;
        fun_civil_from_days(streak_heat_day(today, c, 0), &cy, &cm, &cd);
        if (cd <= 7 && c < STREAK_HEAT_WEEKS - 1) {
            char mo[16]; snprintf(mo, sizeof(mo), "Th%d", cm);
            ui_text_box(fb, (EpdRect){HEAT_X + c * HEAT_P - 6, HEAT_Y - 26, 40, 22}, 16, mo, EPD_DRAW_ALIGN_LEFT, false);
        }
        for (int r = 0; r < 7; ++r) {
            int32_t d = streak_heat_day(today, c, r);
            EpdRect cell = {HEAT_X + c * HEAT_P, HEAT_Y + r * HEAT_P, HEAT_P - 3, HEAT_P - 3};
            if (d > today) { ui_draw_control_frame(fb, cell, 1, 0xD8); continue; }
            epd_fill_rect(cell, HEAT_FILL[streak_heat_level(streak_seconds(l, d), goal)], fb);
            if (d == today) ui_draw_control_frame(fb, (EpdRect){cell.x - 2, cell.y - 2, cell.width + 4, cell.height + 4}, 2, 0x00);
        }
    }
    int ly = HEAT_Y + 7 * HEAT_P + 14;
    ui_text_box(fb, (EpdRect){36, ly - 2, 52, 26}, 18, "Ít", EPD_DRAW_ALIGN_LEFT, false);
    for (int k = 0; k < 4; ++k) epd_fill_rect((EpdRect){90 + k * 28, ly, 22, 22}, HEAT_FILL[k], fb);
    ui_text_box(fb, (EpdRect){204, ly - 2, 440, 26}, 18, "Nhiều (ô đậm nhất = đạt mục tiêu)", EPD_DRAW_ALIGN_LEFT, false);

    uint32_t total; int n;
    streak_heat_totals(l, today, &total, &n);
    snprintf(line, sizeof(line), "Tổng 24 tuần: %u giờ %02u phút", (unsigned)(total / 60), (unsigned)(total % 60));
    ui_text_box(fb, (EpdRect){36, ly + 50, 612, 36}, 24, line, EPD_DRAW_ALIGN_LEFT, false);
    snprintf(line, sizeof(line), "%d ngày đạt ngưỡng %d phút%s", n, streak_threshold_minutes(l), n ? "" : " (chưa có)");
    ui_text_box(fb, (EpdRect){36, ly + 90, 612, 32}, 21, line, EPD_DRAW_ALIGN_LEFT, false);
}

static void render(uint8_t *fb) {
    fun_header(fb, "Chuỗi ngày đọc", NULL);
    const char *tabs[2] = {"Chuỗi", "Mục tiêu"};
    for (int i = 0; i < 2; ++i) ui_draw_button(fb, TAB(i), tabs[i], s_tab == i);
    int32_t today = streak_data_today();
    if (today == INT32_MIN) {
        ui_text_box(fb, (EpdRect){36, 480, 612, 50}, 26, "Chưa đặt ngày giờ", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){36, 536, 612, 40}, 20, "Đặt ở Cài đặt > Mạng & giờ; sau đó máy ghi phút đọc từng ngày", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    const streak_log_t *l = streak_data();
    if (s_tab == 0) render_streak(fb, l, today); else render_goal(fb, l, today);
}

static app_redraw_t tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    (void)ctx;
    if (long_press) return APP_REDRAW_NONE;
    for (int i = 0; i < 2; ++i) if (ui_rect_hit(TAB(i), x, y)) {
        if (i == s_tab) return APP_REDRAW_NONE;
        s_tab = i;
        return APP_REDRAW_PAGE;
    }
    if (streak_data_today() == INT32_MIN) return APP_REDRAW_NONE;
    streak_log_t *l = streak_data();
    if (s_tab == 0) {
        if (s_month_off < MONTHS_BACK && ui_rect_hit(MONTH_PREV, x, y)) { ++s_month_off; return APP_REDRAW_PAGE; }
        if (s_month_off > 0 && ui_rect_hit(MONTH_NEXT, x, y)) { --s_month_off; return APP_REDRAW_PAGE; }
        for (int i = 0; i < STREAK_THRESHOLD_N; ++i) if (ui_rect_hit(CHIP(i, THRESH_Y), x, y)) {
            if (l->threshold_idx == i) return APP_REDRAW_NONE;
            streak_set_threshold_index(l, i);
            fun_note_save(streak_data_save());
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    for (int i = 0; i < STREAK_GOAL_N; ++i) if (ui_rect_hit(CHIP(i, GOAL_Y), x, y)) {
        if (app_settings_home_goal_minutes() == streak_goal_choices()[i]) return APP_REDRAW_NONE;
        fun_note_save(app_settings_set_home_goal_minutes(streak_goal_choices()[i]) == ESP_OK);
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

const fun_view_t fun_streak_view = {"Chuỗi đọc", enter, leave, render, tap, NULL, NULL, NULL};
