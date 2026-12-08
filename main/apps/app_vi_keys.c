/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 25b: "Gán phím" page (opened from Cài đặt > Giao diện & bàn phím). Two sections: "Khi đọc" (upstream's
 * reader controls live in the open book's toolbar, so this is only a pointer) and "Ngoài sách": what the two hardware
 * page keys and the orange key short press do when no book is being read. Logic in main/app/keymap25.[ch], storage in
 * keymap25_store.[ch]. Vietnamese text written directly like app_vi_prefs.c.
 */
#include <stdio.h>
#include "app.h"
#include "keymap25_store.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"

static const char *const ACTION_LABEL[KM_ACTION_COUNT] = {"Mặc định", "Không làm gì", "Về Trang chủ", "Quay lại", "Làm mới màn hình",
                                                           "Chuyển tab trước", "Chuyển tab sau", "Bật/tắt đèn nền", "Ngủ ngay"};
static const char *const SLOT_LABEL[KM_SLOTS] = {"Phím trang trên", "Phím trang dưới", "Phím cam (bấm ngắn)"};
#define ROW_Y(i) (420 + (i) * 104)
static char s_msg[80];

static const char *vi_keys_action_label(int a) { return km_action_valid(a) ? ACTION_LABEL[a] : ACTION_LABEL[0]; }

static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){120, 79, 444, 66}, 32, "Gán phím", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
    ui_text_box(fb, (EpdRect){36, 176, 612, 36}, 24, "Khi đọc", EPD_DRAW_ALIGN_LEFT, false);
    EpdRect info = {36, 218, 612, 120};
    ui_fill_round_rect(fb, info, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, info, 22, 0x70);
    ui_text_box(fb, (EpdRect){info.x + 24, info.y + 12, 564, 32}, 22, "Phím, vùng chạm, vuốt, giữ phím", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){info.x + 24, info.y + 52, 564, 28}, 19, "Mở sách, bật thanh công cụ rồi chọn Cử chỉ", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){info.x + 24, info.y + 82, 564, 28}, 19, "hoặc Phím. Chỉnh ngay trong lúc đọc.", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, 366, 612, 36}, 24, "Ngoài sách", EPD_DRAW_ALIGN_LEFT, false);
    for (int i = 0; i < KM_SLOTS; ++i) {
        EpdRect r = {36, ROW_Y(i), 612, 92};
        ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, r, 22, 0x70);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 8, 540, 32}, 20, SLOT_LABEL[i], EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 42, 540, 40}, 26, vi_keys_action_label(km_get((km_slot_t)i)), EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, r.x + r.width - 30, r.y + r.height / 2, 22, UI_ICON_REFRESH_CW, 0x30);
    }
    ui_text_box(fb, (EpdRect){36, ROW_Y(KM_SLOTS) + 4, 612, 32}, 20, "Chạm một dòng để đổi sang lựa chọn kế tiếp.", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, ROW_Y(KM_SLOTS) + 40, 612, 32}, 20, "Phím trang chỉ đổi ở 4 trang chính; trang con giữ như cũ.", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, ROW_Y(KM_SLOTS) + 76, 612, 32}, 20, "Giữ phím cam = Trang chủ (cố định).", EPD_DRAW_ALIGN_LEFT, false);
    if (s_msg[0]) ui_text_box(fb, (EpdRect){36, ROW_Y(KM_SLOTS) + 112, 612, 32}, 20, s_msg, EPD_DRAW_ALIGN_LEFT, false);
}
static app_redraw_t on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (ev->y0 < 160) { if (ev->x0 < 120) ctx->request_return = true; return APP_REDRAW_NONE; }
    for (int i = 0; i < KM_SLOTS; ++i) if (ui_rect_hit((EpdRect){36, ROW_Y(i), 612, 92}, ev->x0, ev->y0)) {
        km_action_t list[KM_ACTION_COUNT];
        size_t n = km_choices(i, list, KM_ACTION_COUNT), at = 0;
        for (size_t k = 0; k < n; ++k) if (list[k] == km_get((km_slot_t)i)) at = k;
        s_msg[0] = 0;
        if (!km_set((km_slot_t)i, list[(at + 1) % n])) snprintf(s_msg, sizeof(s_msg), "Không lưu được vào bộ nhớ máy, hãy thử lại");
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t on_key(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_1) ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static bool edge_back(app_ctx_t *ctx) { (void)ctx; return true; }
static void on_enter(app_ctx_t *ctx) { (void)ctx; s_msg[0] = 0; }

const app_desc_t app_vi_keys = {
    .title = "Gán phím",
    .detail = "Phím trang và phím cam ngoài sách",
    .enter_full = true,
    .binary_ui = false,
    .edge_back_enabled = edge_back,
    .on_enter = on_enter,
    .render = render,
    .on_gesture = on_gesture,
    .on_key = on_key,
};
