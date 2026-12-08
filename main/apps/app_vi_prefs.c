/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 9: "Giao diện & bàn phím" settings page (opened from Cài đặt > Kết nối và thời gian). Four on/off cards:
 * lunar date on the status bar, battery % on the status bar, auto-capitalise on the keyboard, paper-edge page frame in the
 * reader, and (wave 13) "Chữ to": larger text on Ghi chú, Việc cần làm, Cài đặt, thư viện OPDS and Thẻ ID. Values live in main/app/vi_prefs.c. Own page, Vietnamese text written directly like app_kosync.c.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "app.h"
#include "local_time.h"
#include "lunar_vi.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "big_text.h"
#include "vi_prefs.h"
#include "reader_rotate.h"

#define CARDS 7
#define CARD_KEYS 6    /* wave 25b: opens the "Gán phím" page */
extern const app_desc_t app_vi_keys;
#define CARD_TILES 5   /* wave 23: tile overview of Kệ sách (NVS byte in app_book.c, not a vi_prefs bit: all bits are used) */
extern bool app_book_library_tiles_get(void);
extern bool app_book_library_tiles_set(bool on);
/* wave 13: with big text the cards are taller so the larger label + value fit; this page itself is drawn big
 * (render/gesture below), so the switch shows its effect at once. Wave 23: six cards, pitch 100 (125 big). */
static big_rows_t card_layout(void) { return big_rows(ui_big_text_active(), 7 * 125, CARDS, 100, 88); }
#define CARD_Y(i) (212 + (i) * card_layout().pitch)
#define CARD_H (card_layout().h)
static const vi_pref_t PREF[CARDS] = {VI_PREF_LUNAR, VI_PREF_BATTERY_PCT, VI_PREF_AUTOCAP, VI_PREF_PAGE_FRAME, VI_PREF_BIG_TEXT, VI_PREF_LUNAR, VI_PREF_LUNAR};
static const char *const LABEL[CARDS] = {"Âm lịch trên thanh trạng thái", "Hiện % pin trên thanh trạng thái",
                                         "Tự viết hoa đầu câu", "Viền trang khi đọc (chạm để đổi kiểu)", "Chữ to ở Ghi chú, Việc, Cài đặt…",
                                         "Kệ sách dạng ô (Đang đọc, tuần này…)", "Gán phím (phím trang, phím cam)"};
static char s_msg[96];

static void lunar_today(char *out, size_t cap) {
    out[0] = 0;
    time_t now = time(NULL);
    if (now < 1704067200) return;  /* clock not set */
    time_t local = now + KIIKO_LOCAL_UTC_OFFSET; struct tm date;
    if (!gmtime_r(&local, &date)) return;
    lunar_date_t lunar = lunar_vi_from_solar(date.tm_mday, date.tm_mon + 1, date.tm_year + 1900);
    lunar_vi_full(&lunar, out, cap);
}
static void render_inner(uint8_t *fb) {
    const bool big = ui_big_text_active();
    const bool prev = ui_big_text_suspend();      /* the header keeps its size */
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){120, 79, 444, 66}, 32, "Giao diện & bàn phím", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
    ui_big_text_end(prev);
    for (int i = 0; i < CARDS; ++i) {
        EpdRect r = {36, CARD_Y(i), 612, CARD_H};
        ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, r, 22, 0x70);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + big_len(big, 8), 520, big_len(big, 32)}, 20, LABEL[i], EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + big_len(big, 44), 520, big_len(big, 44)}, 24, i == CARD_KEYS ? "Mở trang gán phím" : i == CARD_TILES ? (app_book_library_tiles_get() ? "Bật" : "Tắt (kệ sách kiểu cũ)")
                              : PREF[i] == VI_PREF_PAGE_FRAME ? rr_frame_name(vi_page_frame_style()) : vi_pref_get(PREF[i]) ? "Bật" : "Tắt", EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, r.x + r.width - 30, r.y + r.height / 2, 22, UI_ICON_REFRESH_CW, 0x30);
    }
    char lunar[64]; lunar_today(lunar, sizeof(lunar));
    char line[128];
    snprintf(line, sizeof(line), "Hôm nay (âm lịch Việt Nam): %s", lunar[0] ? lunar : "chưa đặt giờ máy");
    ui_text_box(fb, (EpdRect){36, CARD_Y(CARDS) + 4, 612, 32}, 20, line, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, CARD_Y(CARDS) + 44, 612, 32}, 20,
                "Viền trang: Tắt, Mép giấy, Viền mảnh, Viền đôi, Góc trang trí. Áp dụng khi quay lại sách; số trang sẽ đổi.",
                EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, CARD_Y(CARDS) + 84, 612, 32}, 20,
                "Tự viết hoa không áp dụng cho ô mật khẩu, địa chỉ web và tên đăng nhập.", EPD_DRAW_ALIGN_LEFT, false);
    if (s_msg[0]) ui_text_box(fb, (EpdRect){36, CARD_Y(CARDS) + 84, 612, 32}, 20, s_msg, EPD_DRAW_ALIGN_LEFT, false);   /* replaces the last note */
}
static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    const bool prev = ui_big_text_begin();
    render_inner(fb);
    ui_big_text_end(prev);
}
static app_redraw_t on_gesture_inner(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y < 160) { if (x < 120) ctx->request_return = true; return APP_REDRAW_NONE; }
    for (int i = 0; i < CARDS; ++i) if (ui_rect_hit((EpdRect){36, CARD_Y(i), 612, CARD_H}, x, y)) {
        s_msg[0] = 0;
        if (i == CARD_KEYS) { ctx->request_app = &app_vi_keys; return APP_REDRAW_NONE; }
        const bool ok = i == CARD_TILES ? app_book_library_tiles_set(!app_book_library_tiles_get()) :
                        PREF[i] == VI_PREF_PAGE_FRAME ? vi_page_frame_set_style((vi_page_frame_style() + 1) % RR_FRAME_COUNT)
                                                      : vi_pref_set(PREF[i], !vi_pref_get(PREF[i]));
        if (!ok) snprintf(s_msg, sizeof(s_msg), "Không lưu được vào bộ nhớ máy, hãy thử lại");
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    const bool prev = ui_big_text_begin();       /* card pitch follows the saved switch, also right after a toggle */
    app_redraw_t r = on_gesture_inner(ctx, ev);
    ui_big_text_end(prev);
    return r;
}
static app_redraw_t on_key(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_1) ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static bool edge_back(app_ctx_t *ctx) { (void)ctx; return true; }
static void on_enter(app_ctx_t *ctx) { (void)ctx; s_msg[0] = 0; }

const app_desc_t app_vi_prefs = {
    .title = "Giao diện & bàn phím",
    .detail = "Âm lịch, % pin, tự viết hoa, viền trang, chữ to",
    .enter_full = true,
    .binary_ui = false,
    .edge_back_enabled = edge_back,
    .on_enter = on_enter,
    .render = render,
    .on_gesture = on_gesture,
    .on_key = on_key,
};
