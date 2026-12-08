/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 25: system pages opened from Cài đặt: "Tự tắt máy" (auto power-off tiers, from Nguồn & ngủ),
 * "Thông tin pin" (from Nguồn & ngủ and the battery % on the status bar) and "Nhật ký khởi động lại" (from
 * Cập nhật & khôi phục). Logic in main/app/system25.[ch], device glue in system25_store.[ch]. Vietnamese text written
 * directly like app_vi_prefs.c.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "app.h"
#include "local_time.h"
#include "system25_store.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"

static void header(uint8_t *fb, const char *title) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){120, 79, 444, 66}, 32, title, EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
}
static void card(uint8_t *fb, EpdRect r, bool active) {
    ui_fill_round_rect(fb, r, 22, active ? 0xd0 : UI_GRAY_WHITE);
    ui_draw_control_frame(fb, r, 22, 0x70);
}
static void note(uint8_t *fb, int y, const char *text) {
    ui_text_box(fb, (EpdRect){36, y, 612, 32}, 20, text, EPD_DRAW_ALIGN_LEFT, false);
}
static bool back_tap(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->y0 < 160) { if (ev->x0 < 120) ctx->request_return = true; return true; }
    return false;
}
static app_redraw_t on_key_back(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_1) ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static bool edge_back(app_ctx_t *ctx) { (void)ctx; return true; }

/* ---------------------------------------------------------------- Tự tắt máy */
static const char *const PO_LABEL[SYS25_PO_TIERS] = {"Theo chế độ Nguồn & ngủ (mặc định)", "10 phút", "30 phút", "60 phút",
                                                      "120 phút", "Không bao giờ (chỉ ngủ nhẹ)"};
#define PO_Y(i) (232 + (i) * 104)
static char s_po_msg[80];
static void po_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    header(fb, "Tự tắt máy");
    note(fb, 176, "Tắt hẳn máy sau khi không chạm hay bấm phím trong:");
    for (int i = 0; i < SYS25_PO_TIERS; ++i) {
        EpdRect r = {36, PO_Y(i), 612, 92};
        bool on = sys25_po_tier() == i;
        card(fb, r, on);
        ui_text_vc(fb, 64, r.y + r.height / 2, 26, PO_LABEL[i], EPD_DRAW_ALIGN_LEFT, false);
        if (on) epd_fill_circle(609, r.y + r.height / 2, 8, UI_GRAY_BLACK, fb);
    }
    note(fb, PO_Y(SYS25_PO_TIERS) + 4, "Tính từ lần chạm hoặc bấm phím cuối cùng.");
    note(fb, PO_Y(SYS25_PO_TIERS) + 40, "Không tắt khi đang truyền tệp, cập nhật hoặc nối USB.");
    note(fb, PO_Y(SYS25_PO_TIERS) + 76, "Đã khóa màn hình: máy ngủ nhẹ rồi tắt đúng giờ này.");
    if (s_po_msg[0]) note(fb, PO_Y(SYS25_PO_TIERS) + 112, s_po_msg);
}
static app_redraw_t po_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (back_tap(ctx, ev)) return APP_REDRAW_NONE;
    for (int i = 0; i < SYS25_PO_TIERS; ++i)
        if (ui_rect_hit((EpdRect){36, PO_Y(i), 612, 92}, ev->x0, ev->y0)) {
            s_po_msg[0] = 0;
            if (!sys25_po_set_tier(i)) snprintf(s_po_msg, sizeof(s_po_msg), "Không lưu được vào bộ nhớ máy, hãy thử lại");
            return APP_REDRAW_PAGE;
        }
    return APP_REDRAW_NONE;
}
static void po_enter(app_ctx_t *ctx) { (void)ctx; s_po_msg[0] = 0; }
const app_desc_t app_vi_power = {
    .title = "Tự tắt máy", .detail = "Tắt hẳn máy sau 10, 30, 60, 120 phút không dùng",
    .enter_full = true, .binary_ui = false, .edge_back_enabled = edge_back, .on_enter = po_enter,
    .render = po_render, .on_gesture = po_gesture, .on_key = on_key_back,
};

/* ---------------------------------------------------------------- Thông tin pin */
static int s_batt_sig = -2;
static void when_text(char *out, size_t cap, uint32_t epoch) {
    if (!epoch) { snprintf(out, cap, "chưa ghi nhận"); return; }
    time_t t = (time_t)epoch + KIIKO_LOCAL_UTC_OFFSET;
    struct tm tm;
    if (!gmtime_r(&t, &tm)) { snprintf(out, cap, "—"); return; }
    snprintf(out, cap, "%02d/%02d/%04d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900, tm.tm_hour, tm.tm_min);
}
static void batt_row(uint8_t *fb, int i, const char *label, const char *value) {
    EpdRect r = {36, 200 + i * 96, 612, 84};
    card(fb, r, false);
    ui_text_box(fb, (EpdRect){r.x + 24, r.y + 8, 560, 30}, 20, label, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){r.x + 24, r.y + 38, 560, 38}, 28, value, EPD_DRAW_ALIGN_LEFT, false);
}
static int batt_sig(const sys25_batt_t *b) { return b->valid ? b->pct * 8 + (b->charging ? 4 : 0) + (b->charge_state & 3) : -1; }
static void batt_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    sys25_batt_t b;
    sys25_batt_get(&b);
    s_batt_sig = batt_sig(&b);
    header(fb, "Thông tin pin");
    char v[64], w[48];
    if (b.valid) snprintf(v, sizeof(v), "%d%%", b.pct); else snprintf(v, sizeof(v), "Chưa đọc được");
    batt_row(fb, 0, "Dung lượng", v);
    if (b.valid && b.mv > 0) snprintf(v, sizeof(v), "%d.%02d V (%d mV)", b.mv / 1000, (b.mv % 1000) / 10, b.mv); else snprintf(v, sizeof(v), "—");
    batt_row(fb, 1, "Điện áp", v);
    const char *state = !b.valid ? "—" : b.charge_state == 4 ? "Lỗi sạc" : b.charging ? "Đang sạc" : b.charge_state == 3 ? "Đã đầy" : "Không sạc";
    batt_row(fb, 2, "Trạng thái", state);
    if (!b.valid || b.charge_state == 3) snprintf(v, sizeof(v), "—");
    else if (b.eta_min < 0) snprintf(v, sizeof(v), "Đang đo (cần khoảng 15 phút)");
    else { sys25_fmt_minutes(w, sizeof(w), b.eta_min); snprintf(v, sizeof(v), "%s%s", w, b.charging ? " nữa đầy" : " nữa hết"); }
    batt_row(fb, 3, b.charging ? "Ước tính thời gian sạc" : "Ước tính thời gian dùng", v);
    when_text(w, sizeof(w), b.last_full_epoch);
    batt_row(fb, 4, "Lần sạc đầy gần nhất", w);
    if (b.temp_c10 != INT16_MIN) snprintf(v, sizeof(v), "%d.%d °C", b.temp_c10 / 10, (b.temp_c10 < 0 ? -b.temp_c10 : b.temp_c10) % 10);
    else snprintf(v, sizeof(v), "—");
    batt_row(fb, 5, "Nhiệt độ chip quản lý nguồn", v);
    note(fb, 200 + 6 * 96 + 4, "Số chu kỳ sạc và độ chai pin: chip pin của máy không báo.");
    note(fb, 200 + 6 * 96 + 40, "Ước tính dựa trên mức pin đo trong lúc bật máy.");
}
static app_redraw_t batt_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (back_tap(ctx, ev)) return APP_REDRAW_NONE;
    return APP_REDRAW_PAGE;   /* any tap re-reads the gauge */
}
static app_redraw_t batt_tick(app_ctx_t *ctx) {
    static int64_t next_ms;
    if (ctx->now_ms < next_ms) return APP_REDRAW_NONE;
    next_ms = ctx->now_ms + 30000;
    sys25_batt_t b;
    sys25_batt_get(&b);
    return batt_sig(&b) != s_batt_sig ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
const app_desc_t app_vi_battery = {
    .title = "Thông tin pin", .detail = "Mức pin, điện áp, sạc, ước tính thời gian",
    .enter_full = true, .binary_ui = false, .edge_back_enabled = edge_back,
    .render = batt_render, .on_gesture = batt_gesture, .on_key = on_key_back, .on_tick = batt_tick,
};

/* ---------------------------------------------------------------- Nhật ký khởi động lại */
#define LOG_SHOWN 6
#define LOG_BUF 3072
static char s_log_buf[LOG_BUF];
static size_t s_log_n;
static bool s_log_ok, s_log_confirm;
static char s_log_msg[64];
static void log_load(void) { s_log_ok = sys25_log_read_tail(s_log_buf, sizeof(s_log_buf), &s_log_n); }
static EpdRect log_clear_button(void) { return (EpdRect){36, 1000, 612, 62}; }
static void log_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    header(fb, "Nhật ký khởi động lại");
    if (!s_log_ok || s_log_n == 0) {
        note(fb, 190, s_log_ok ? "Chưa có lần khởi động lại bất thường nào." : "Chưa có nhật ký (hoặc chưa đọc được thẻ nhớ).");
        note(fb, 236, "Khi máy khởi động lại vì lỗi (panic, watchdog, sụt áp),");
        note(fb, 272, "máy ghi một dòng vào thẻ nhớ: /.metalio_s31/recovery.log.");
    } else {
        size_t start = sys25_log_tail_start(s_log_buf, s_log_n, LOG_SHOWN);
        /* newest first: collect line starts, then draw backwards */
        const char *lines[LOG_SHOWN]; size_t lens[LOG_SHOWN]; int cnt = 0;
        for (size_t i = start; i < s_log_n && cnt < LOG_SHOWN;) {
            const char *nl = memchr(s_log_buf + i, '\n', s_log_n - i);
            size_t len = nl ? (size_t)(nl - (s_log_buf + i)) : s_log_n - i;
            lines[cnt] = s_log_buf + i; lens[cnt++] = len;
            i += len + 1;
        }
        for (int k = 0; k < cnt; ++k) {
            int idx = cnt - 1 - k;
            EpdRect r = {36, 190 + k * 134, 612, 122};
            card(fb, r, false);
            sys25_log_entry_t e;
            char l1[96], l2[96];
            if (sys25_log_parse(lines[idx], lens[idx], &e)) {
                snprintf(l1, sizeof(l1), "%s · %s · chạy %u s", e.when, e.reset, e.up_s);
                snprintf(l2, sizeof(l2), "RAM thấp nhất %u KB · PSRAM %u KB", e.heap_min / 1024, e.psram_min / 1024);
                ui_text_box(fb, (EpdRect){r.x + 20, r.y + 8, 572, 32}, 22, l1, EPD_DRAW_ALIGN_LEFT, false);
                ui_text_box(fb, (EpdRect){r.x + 20, r.y + 44, 572, 30}, 20, l2, EPD_DRAW_ALIGN_LEFT, false);
                ui_text_box(fb, (EpdRect){r.x + 20, r.y + 80, 572, 30}, 18, e.note[0] ? e.note : "(không có địa chỉ lỗi)", EPD_DRAW_ALIGN_LEFT, false);
            } else {
                snprintf(l1, sizeof(l1), "%.*s", (int)(lens[idx] < 90 ? lens[idx] : 90), lines[idx]);
                ui_text_box(fb, (EpdRect){r.x + 20, r.y + 40, 572, 40}, 20, l1, EPD_DRAW_ALIGN_LEFT, false);
            }
        }
        ui_draw_button(fb, log_clear_button(), s_log_confirm ? "Chạm lần nữa để xóa nhật ký" : "Xóa nhật ký", s_log_confirm);
    }
    if (s_log_msg[0]) note(fb, 960, s_log_msg);
}
static app_redraw_t log_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (back_tap(ctx, ev)) return APP_REDRAW_NONE;
    if (s_log_ok && s_log_n && ui_rect_hit(log_clear_button(), ev->x0, ev->y0)) {
        if (!s_log_confirm) { s_log_confirm = true; return APP_REDRAW_PAGE; }
        s_log_confirm = false;
        snprintf(s_log_msg, sizeof(s_log_msg), "%s", sys25_log_clear() ? "Đã xóa nhật ký" : "Không xóa được nhật ký");
        log_load();
        return APP_REDRAW_PAGE;
    }
    if (s_log_confirm) { s_log_confirm = false; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}
static void log_enter(app_ctx_t *ctx) { (void)ctx; s_log_confirm = false; s_log_msg[0] = 0; log_load(); }
const app_desc_t app_vi_reclog = {
    .title = "Nhật ký khởi động lại", .detail = "Các lần máy khởi động lại vì lỗi",
    .enter_full = true, .binary_ui = false, .edge_back_enabled = edge_back, .on_enter = log_enter,
    .render = log_render, .on_gesture = log_gesture, .on_key = on_key_back,
};
