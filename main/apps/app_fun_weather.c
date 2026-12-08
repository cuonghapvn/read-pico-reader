/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: "Thời tiết" tile of the "Tiện ích & Trò chơi" hub (own code). Open-Meteo forecast (no API key) for one place:
 * tab "Hôm nay" (now, today's range, humidity, wind, UV, next 24 hours) and tab "7 ngày". The place is a preset city or a name
 * searched with the Telex editor (geocoding), kept in NVS (weather_store.c). Network only on a tap ("Làm mới", picking a place):
 * weather_job.c brings Wi-Fi up, fetches, brings it down. The last answer is cached on the TF card and shown when offline.
 * Data: Open-Meteo.com (CC BY 4.0), credited at the bottom of both tabs.
 */
#include <stdio.h>
#include <string.h>
#include "fun_blob.h"
#include "fun_ui.h"
#include "local_time.h"
#include "ui_kit.h"
#include "weather_icons.h"
#include "weather_job.h"
#include "weather_store.h"

#define TAB(i) ((EpdRect){36 + (i) * 312, 170, 300, 60})
#define LOC_ROW ((EpdRect){36, 244, 612, 64})
#define ROW_Y(i) (180 + (i) * 84)
#define SEARCH_Y 940
enum { M_MAIN, M_CITIES, M_RESULTS };
static int s_mode, s_tab;
static char s_msg[112];
static unsigned s_rev;
static wx_place_t s_found[WX_PLACES_MAX];
static int s_found_n;
static bool s_searching;

static const wx_data_t *current(void) {
    const wx_loc_t *loc = weather_loc();
    const wx_data_t *d = weather_cache();
    return d && wx_data_matches(d, loc->lat_e4, loc->lon_e4) ? d : NULL;
}
static void enter(void) {
    s_mode = M_MAIN; s_tab = 0; s_msg[0] = 0; s_searching = false;
    wx_job_status_t st; weather_job_status(&st); s_rev = st.revision;
    if (st.phase == WX_JOB_BUSY) snprintf(s_msg, sizeof(s_msg), "%s", st.message);
}
static void leave(void) { if (weather_job_active()) weather_job_cancel(); }
static bool back(void) { if (s_mode != M_MAIN) { s_mode = M_MAIN; return true; } return false; }

static void say_start(esp_err_t e, const char *busy) {
    snprintf(s_msg, sizeof(s_msg), "%s", e == ESP_OK ? busy : e == ESP_ERR_INVALID_STATE ? "Đang bận, thử lại sau vài giây" : "Không bắt đầu được");
}
static void refresh(const wx_loc_t *loc) { say_start(weather_job_forecast(loc->name, loc->lat_e4, loc->lon_e4), "Đang lấy thời tiết..."); }
static void choose(int preset, const wx_place_t *p) {
    wx_loc_t loc = {.preset = (uint8_t)preset, .lat_e4 = p->lat_e4, .lon_e4 = p->lon_e4};
    snprintf(loc.name, sizeof(loc.name), "%s", p->name);
    s_mode = M_MAIN; s_tab = 0;
    if (!weather_loc_set(&loc)) { snprintf(s_msg, sizeof(s_msg), "Không lưu được lựa chọn"); return; }
    if (current()) s_msg[0] = 0; else refresh(weather_loc());   /* same place as the cache: keep it, no network */
}
static void commit_search(const char *text) {
    esp_err_t e = weather_job_geocode(text);
    s_found_n = 0; s_mode = M_RESULTS; s_searching = e == ESP_OK;
    say_start(e, "Đang tìm thành phố...");
}

/* ---------- drawing ---------- */
static void chip(uint8_t *fb, EpdRect r, const char *text, bool on) {
    fun_cell_text(fb, r, 22, text, on ? 0x30 : 0xF4);
    ui_draw_control_frame(fb, r, 4, on ? 0x00 : 0x90);
}
static void stat_cell(uint8_t *fb, int i, const char *label, const char *value) {
    EpdRect r = {36 + i * 208, 584, 196, 88};
    fun_card(fb, r);
    ui_text_box(fb, (EpdRect){r.x, r.y + 6, r.width, 28}, 18, label, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){r.x + 4, r.y + 34, r.width - 8, 46}, 21, value, EPD_DRAW_ALIGN_CENTER, false);
}
static void footer(uint8_t *fb, const wx_data_t *d) {
    char line[128] = "";
    int64_t now = fun_now();
    if (s_msg[0]) snprintf(line, sizeof(line), "%s", s_msg);
    else if (!d) snprintf(line, sizeof(line), "Chưa có dữ liệu: bấm Làm mới (cần Wi-Fi đã lưu)");
    else {
        int64_t local = d->fetched_utc + KIIKO_LOCAL_UTC_OFFSET;
        int sod = (int)(local % 86400), y, m, dd;
        int32_t fday = fun_local_day(d->fetched_utc, KIIKO_LOCAL_UTC_OFFSET);
        fun_civil_from_days(fday, &y, &m, &dd);
        if (now >= 1704067200 && fun_local_day(now, KIIKO_LOCAL_UTC_OFFSET) == fday) snprintf(line, sizeof(line), "Cập nhật lúc %02d:%02d", sod / 3600, sod % 3600 / 60);
        else snprintf(line, sizeof(line), "Cập nhật lúc %02d:%02d, %d/%d", sod / 3600, sod % 3600 / 60, dd, m);
        if (!wx_fresh(d, now, WX_FRESH_CLOCK_SEC)) strncat(line, " · dữ liệu đã cũ", sizeof(line) - strlen(line) - 1);
    }
    ui_text_box(fb, (EpdRect){36, 1070, 612, 32}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 1104, 612, 30}, 18, "Dữ liệu: Open-Meteo.com (CC BY 4.0)", EPD_DRAW_ALIGN_CENTER, false);
}
static void head_tabs(uint8_t *fb, const wx_loc_t *loc) {
    chip(fb, TAB(0), "Hôm nay", s_tab == 0);
    chip(fb, TAB(1), "7 ngày", s_tab == 1);
    fun_card(fb, LOC_ROW);
    char name[WX_NAME_MAX + 4];
    fun_fit(name, sizeof(name), loc->name, 36);
    ui_text_box(fb, (EpdRect){56, LOC_ROW.y, 440, LOC_ROW.height}, 26, name, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){500, LOC_ROW.y, 128, LOC_ROW.height}, 22, "Đổi ›", EPD_DRAW_ALIGN_RIGHT, false);
}
static void render_empty(uint8_t *fb) {
    fun_card(fb, (EpdRect){36, 320, 612, 250});
    weather_icon_draw(fb, 342, 445, 110, WX_ICON_PARTLY, 0x60);
}
static void render_today(uint8_t *fb, const wx_data_t *d) {
    char b[64], c[24];
    fun_card(fb, (EpdRect){36, 320, 612, 250});
    weather_icon_draw(fb, 146, 445, 130, wx_code_icon(d->cur_code), 0x20);
    snprintf(b, sizeof(b), "%d°C", wx_round(d->cur_temp_x10));
    ui_text_box(fb, (EpdRect){250, 336, 380, 110}, 88, b, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){250, 450, 380, 40}, 28, wx_code_text(d->cur_code), EPD_DRAW_ALIGN_LEFT, false);
    snprintf(b, sizeof(b), "Cao %d° · Thấp %d°", wx_round(d->d_max_x10[0]), wx_round(d->d_min_x10[0]));
    ui_text_box(fb, (EpdRect){250, 496, 380, 36}, 23, b, EPD_DRAW_ALIGN_LEFT, false);
    snprintf(b, sizeof(b), "%d%%", d->cur_hum);
    stat_cell(fb, 0, "Độ ẩm", b);
    wx_fmt_x10(c, sizeof(c), d->cur_wind_x10);
    snprintf(b, sizeof(b), "%s km/h", c);
    stat_cell(fb, 1, "Gió", b);
    wx_fmt_x10(c, sizeof(c), d->cur_uv_x10);
    snprintf(b, sizeof(b), "%s · %s", c, wx_uv_label(d->cur_uv_x10));
    stat_cell(fb, 2, "Chỉ số UV", b);
    ui_text_box(fb, (EpdRect){36, 688, 612, 36}, 22, "24 giờ tới", EPD_DRAW_ALIGN_LEFT, false);
    for (int i = 0; i < d->hr_n; ++i) {
        int32_t day; int hour;
        wx_hour_at(d, i, &day, &hour);
        EpdRect r = {36 + (i % 8) * 76, 730 + (i / 8) * 108, 76, 100};
        snprintf(b, sizeof(b), "%dh", hour);
        ui_text_box(fb, (EpdRect){r.x, r.y, r.width, 28}, 19, b, EPD_DRAW_ALIGN_CENTER, false);
        weather_icon_draw(fb, r.x + 38, r.y + 52, 44, wx_code_icon(d->hr_code[i]), 0x30);
        snprintf(b, sizeof(b), "%d°", wx_round(d->hr_temp_x10[i]));
        ui_text_box(fb, (EpdRect){r.x, r.y + 76, r.width, 26}, 21, b, EPD_DRAW_ALIGN_CENTER, false);
    }
}
static void render_week(uint8_t *fb, const wx_data_t *d) {
    static const char *const WD[7] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
    for (int i = 0; i < d->d_n; ++i) {
        EpdRect r = {36, 330 + i * 106, 612, 98};
        int32_t day = d->day0 + i;
        int y, m, dd;
        char b[64], c[24];
        fun_civil_from_days(day, &y, &m, &dd);
        fun_card(fb, r);
        ui_text_box(fb, (EpdRect){r.x + 14, r.y + 12, 130, 38}, 25, i == 0 ? "Hôm nay" : WD[fun_weekday(day)], EPD_DRAW_ALIGN_LEFT, false);
        snprintf(b, sizeof(b), "%d/%d", dd, m);
        ui_text_box(fb, (EpdRect){r.x + 14, r.y + 52, 130, 32}, 21, b, EPD_DRAW_ALIGN_LEFT, false);
        weather_icon_draw(fb, r.x + 190, r.y + 50, 62, wx_code_icon(d->d_code[i]), 0x30);
        ui_text_box(fb, (EpdRect){r.x + 240, r.y + 12, 210, 38}, 22, wx_code_text(d->d_code[i]), EPD_DRAW_ALIGN_LEFT, false);
        wx_fmt_x10(c, sizeof(c), d->d_uv_x10[i]);
        snprintf(b, sizeof(b), "UV %s", c);
        ui_text_box(fb, (EpdRect){r.x + 240, r.y + 52, 210, 32}, 20, b, EPD_DRAW_ALIGN_LEFT, false);
        snprintf(b, sizeof(b), "%d° / %d°", wx_round(d->d_max_x10[i]), wx_round(d->d_min_x10[i]));
        ui_text_box(fb, (EpdRect){r.x + 440, r.y, 160, r.height}, 27, b, EPD_DRAW_ALIGN_RIGHT, false);
    }
}
static void place_row(uint8_t *fb, int y, const char *text, bool on) {
    EpdRect r = {36, y, 612, 76};
    fun_card(fb, r);
    char name[WX_NAME_MAX + 4];
    fun_fit(name, sizeof(name), text, 38);
    ui_text_box(fb, (EpdRect){56, y, 500, 76}, 25, name, EPD_DRAW_ALIGN_LEFT, false);
    if (on) epd_fill_circle(r.x + r.width - 38, y + 38, 9, 0x20, fb);
}
static void render(uint8_t *fb) {
    const wx_loc_t *loc = weather_loc();
    if (s_mode == M_CITIES) {
        fun_header(fb, "Chọn thành phố", NULL);
        for (int i = 0; i < WX_PRESET_COUNT; ++i) place_row(fb, ROW_Y(i), wx_presets[i].name, loc->preset == i);
        if (loc->preset == 0xFF) place_row(fb, ROW_Y(WX_PRESET_COUNT), loc->name, true);
        EpdRect r = {36, SEARCH_Y, 612, 84};
        fun_card(fb, r);
        ui_text_box(fb, r, 25, "Tìm thành phố khác...", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){36, 1040, 612, 34}, 19, "Tìm theo tên qua Open-Meteo, cần Wi-Fi đã lưu", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    if (s_mode == M_RESULTS) {
        fun_header(fb, "Kết quả tìm kiếm", NULL);
        for (int i = 0; i < s_found_n; ++i) place_row(fb, ROW_Y(i), s_found[i].name, false);
        if (!s_found_n) ui_text_box(fb, (EpdRect){36, 300, 612, 80}, 24, s_msg[0] ? s_msg : "Không có kết quả", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    const wx_data_t *d = current();
    fun_header(fb, "Thời tiết", "Làm mới");
    head_tabs(fb, loc);
    if (!d) render_empty(fb); else if (s_tab == 0) render_today(fb, d); else render_week(fb, d);
    footer(fb, d);
}

/* ---------- input ---------- */
static app_redraw_t tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    (void)ctx;
    if (long_press) return APP_REDRAW_NONE;
    const wx_loc_t *loc = weather_loc();
    if (s_mode == M_CITIES) {
        for (int i = 0; i < WX_PRESET_COUNT; ++i) if (y >= ROW_Y(i) && y < ROW_Y(i) + 76) { choose(i, &wx_presets[i]); return APP_REDRAW_PAGE; }
        if (y >= SEARCH_Y && y < SEARCH_Y + 84) { fun_edit_open("Tìm thành phố", "Gõ tên thành phố, ví dụ: Hạ Long, Sapporo", 33, commit_search); return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (s_mode == M_RESULTS) {
        for (int i = 0; i < s_found_n; ++i) if (y >= ROW_Y(i) && y < ROW_Y(i) + 76) { choose(0xFF, &s_found[i]); return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (fun_header_action_hit(x, y)) { if (!weather_job_active()) refresh(loc); return APP_REDRAW_PAGE; }
    if (ui_rect_hit(TAB(0), x, y) && s_tab != 0) { s_tab = 0; return APP_REDRAW_PAGE; }
    if (ui_rect_hit(TAB(1), x, y) && s_tab != 1) { s_tab = 1; return APP_REDRAW_PAGE; }
    if (ui_rect_hit(LOC_ROW, x, y)) { s_mode = M_CITIES; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}
static app_redraw_t tick(app_ctx_t *ctx) {
    (void)ctx;
    wx_job_status_t st;
    weather_job_status(&st);
    if (st.revision == s_rev) return APP_REDRAW_NONE;
    s_rev = st.revision;
    if (st.phase == WX_JOB_DONE) {
        if (s_searching) { s_found_n = weather_job_places(s_found, WX_PLACES_MAX); s_searching = false; s_msg[0] = 0; }
        else {
            wx_data_t d;
            weather_job_forecast_result(&d);
            d.fetched_utc = fun_now();
            if (wx_valid(&d)) { s_msg[0] = 0; fun_note_save(weather_cache_put(&d)); }
            else snprintf(s_msg, sizeof(s_msg), "Chưa đặt giờ máy nên không lưu được dữ liệu");
        }
        weather_job_ack();
    } else if (st.phase == WX_JOB_FAILED) { s_searching = false; snprintf(s_msg, sizeof(s_msg), "%s", st.message); weather_job_ack(); }
    else if (st.phase == WX_JOB_BUSY) snprintf(s_msg, sizeof(s_msg), "%s", st.message);
    else if (st.phase == WX_JOB_CANCELLED) { s_searching = false; s_msg[0] = 0; }
    return APP_REDRAW_PAGE;
}

const fun_view_t fun_weather_view = {"Thời tiết", enter, leave, render, tap, tick, back, NULL};
