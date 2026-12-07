/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 6a: "Đồng bộ KOReader" settings page (opened from Cài đặt > Kết nối và thời gian).
 * One card list (server, user, password, match mode) + "Kiểm tra đăng nhập" / "Xóa tài khoản"; a one-field editor
 * with the shared keyboard (Telex off, password masked). Only the md5 of the password is stored (NVS); the plain
 * password lives in the edit buffer until the editor closes. The check runs on main/kosync/kosync_job.c.
 * E-ink: editing repaints only its rectangles (same pattern as app_opds.c).
 */
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "kosync_job.h"
#include "kosync_store.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_text_input.h"

typedef enum { V_MAIN, V_EDIT } view_t;
typedef enum { F_SERVER, F_USER, F_PASS, F_MATCH, F_AUTO } field_t;
#define CARDS 5
#define CAPTION_PX 20   /* every caption line (card labels, hint under the field, note below the cards) */

#define FIELD_RECT ((EpdRect){36, 242, 612, 82})
#define BTN_LEFT ((EpdRect){36, 976, 360, 84})
#define BTN_RIGHT ((EpdRect){420, 976, 228, 84})
#define CARD_Y(i) (212 + (i) * 116)

static view_t s_view;
static kosync_cfg_t s_cfg;
static field_t s_field;
static bool s_busy, s_clear_confirm, s_auto;
static char s_msg[128];
static char s_edit_buf[KOSYNC_SERVER_MAX];
static ui_text_edit_t s_edit;
static unsigned s_seen_rev;
static EpdRect s_area;
static bool s_input_layout, s_input_settle;

static void fit_utf8(char *out, size_t cap, const char *in, size_t max_bytes) {
    size_t bytes = 0;
    const unsigned char *p = (const unsigned char *)in;
    while (*p) {
        size_t n = *p < 0x80 ? 1 : *p < 0xE0 ? 2 : *p < 0xF0 ? 3 : 4;
        if (bytes + n > max_bytes || bytes + n + 1 >= cap) break;
        memcpy(out + bytes, p, n); bytes += n; p += n;
    }
    if (*p && bytes + 4 < cap) { memcpy(out + bytes, "…", 3); bytes += 3; }
    out[bytes] = 0;
}
static void header(uint8_t *fb, const char *title, const char *action) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){120, 79, 400, 66}, 32, title, EPD_DRAW_ALIGN_CENTER, false);
    if (action) ui_text_box(fb, (EpdRect){520, 79, 128, 66}, 25, action, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
}
static void card(uint8_t *fb, EpdRect r) { ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, r, 22, 0x70); }
static const char *label(field_t f) {
    return f == F_SERVER ? "Máy chủ đồng bộ" : f == F_USER ? "Tên đăng nhập" : f == F_PASS ? "Mật khẩu" : f == F_MATCH ? "Cách khớp sách" : "Tự đồng bộ khi mở/đóng sách";
}

/// Word wrap at spaces into at most `max_lines` lines of `px` text (the last line is cut with "…" when text remains).
static void wrap(uint8_t *fb, int x, int y, int width, int px, const char *text, int max_lines) {
    char line[200];
    const char *p = text;
    for (int n = 0; n < max_lines && *p; ++n, y += px * 3 / 2) {
        size_t best = 0, i = 0;
        while (p[i] && i < sizeof(line) - 4) {
            size_t next = i;
            while (p[next] && p[next] != ' ') next++;
            if (next >= sizeof(line) - 4) break;
            memcpy(line, p, next); line[next] = 0;
            if (ui_text_fixed_width_px(px, line) > width) break;
            best = next; i = next;
            if (p[i] == ' ') i++; else break;
        }
        if (!best) best = strnlen(p, sizeof(line) - 8);        /* one very long word: let the box shrink it */
        memcpy(line, p, best); line[best] = 0;
        p += best;
        while (*p == ' ') ++p;
        if (n == max_lines - 1 && *p) fit_utf8(line, sizeof(line), line, best > 3 ? best - 3 : best), strcat(line, "…");
        ui_text_box(fb, (EpdRect){x, y, width, px * 3 / 2}, px, line, EPD_DRAW_ALIGN_LEFT, false);
    }
}

/* ---------- views ---------- */
static void render_main(uint8_t *fb) {
    header(fb, "Đồng bộ KOReader", s_busy ? "Hủy" : NULL);
    for (int i = 0; i < CARDS; ++i) {
        EpdRect r = {36, CARD_Y(i), 612, 100};
        card(fb, r);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 8, 400, 32}, CAPTION_PX, label((field_t)i), EPD_DRAW_ALIGN_LEFT, false);
        char shown[96];
        if (i == F_SERVER) fit_utf8(shown, sizeof(shown), s_cfg.server, 56);
        else if (i == F_USER) fit_utf8(shown, sizeof(shown), s_cfg.user[0] ? s_cfg.user : "(chưa nhập)", 56);
        else if (i == F_PASS) snprintf(shown, sizeof(shown), "%s", kosync_doc_id_valid(s_cfg.key) ? "********  (đã lưu)" : "(chưa nhập)");
        else if (i == F_MATCH) snprintf(shown, sizeof(shown), "%s", s_cfg.match == KOSYNC_MATCH_FILENAME ? "Theo tên tệp" : "Theo nội dung tệp");
        else snprintf(shown, sizeof(shown), "%s", s_auto ? "Bật" : "Tắt");
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 44, 520, 44}, 24, shown, EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, r.x + r.width - 30, r.y + 50, 22, i >= F_MATCH ? UI_ICON_REFRESH_CW : UI_ICON_CHEVRON_RIGHT, 0x30);
    }
    wrap(fb, 36, CARD_Y(CARDS) + 4, 612, CAPTION_PX,
         s_msg[0] ? s_msg : "Dùng tài khoản KOReader Sync (mặc định sync.koreader.rocks). Chỉ lưu mã băm của mật khẩu. Mật khẩu chỉ gửi qua https:// hoặc IP trong mạng nhà.", 5);
    ui_draw_button(fb, BTN_LEFT, s_busy ? "Đang kiểm tra..." : "Kiểm tra đăng nhập", false);
    ui_draw_button(fb, BTN_RIGHT, s_clear_confirm ? "Xóa thật?" : "Xóa tài khoản", s_clear_confirm);
}
static void render_edit(uint8_t *fb) {
    header(fb, label(s_field), "Xong");
    ui_text(fb, 36, 202, CAPTION_PX, label(s_field), EPD_DRAW_ALIGN_LEFT, false);
    ui_text_input_draw(fb, &s_edit, FIELD_RECT, 29, s_field == F_PASS, NULL);
    const char *hint = s_field == F_SERVER ? "Ví dụ: https://sync.koreader.rocks" :
                       s_field == F_PASS ? "Mật khẩu được che; máy chỉ lưu mã băm md5" : "Bàn phím không dấu, không Telex";
    ui_text_box(fb, (EpdRect){36, 352, 612, 40}, CAPTION_PX, hint, EPD_DRAW_ALIGN_LEFT, false);
    ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
}
static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    if (s_view == V_MAIN) render_main(fb); else render_edit(fb);
}

/* ---------- actions ---------- */
static void say(const char *m) { snprintf(s_msg, sizeof(s_msg), "%s", m); }
static bool persist(void) {
    if (kosync_store_save(&s_cfg) == ESP_OK) return true;
    say("Không lưu được vào bộ nhớ máy, hãy thử lại");
    return false;
}
static void open_editor(field_t f) {
    s_field = f;
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    size_t cap = f == F_SERVER ? sizeof(s_cfg.server) : KOSYNC_USER_MAX;
    if (f == F_SERVER) snprintf(s_edit_buf, cap, "%s", s_cfg.server);
    else if (f == F_USER) snprintf(s_edit_buf, cap, "%s", s_cfg.user);   /* the password field starts empty */
    ui_text_edit_init(&s_edit, s_edit_buf, cap);
    ui_keyboard_begin(&s_edit, true);                                     /* Telex off for every field here */
    s_view = V_EDIT; s_msg[0] = 0; s_clear_confirm = false;
}
static void close_editor(bool commit) {
    if (ui_keyboard_pending() && commit) return;
    ui_keyboard_end();
    s_view = V_MAIN;
    if (commit) {
        if (s_field == F_PASS) {
            if (s_edit_buf[0]) {
                kosync_md5_string(s_edit_buf, s_cfg.key);
                if (persist()) say("Đã lưu mật khẩu. Bấm «Kiểm tra đăng nhập» để thử.");
            }
        } else if (s_field == F_USER) {
            snprintf(s_cfg.user, sizeof(s_cfg.user), "%.*s", (int)sizeof(s_cfg.user) - 1, s_edit_buf);
            kosync_url_normalize(s_cfg.user);
            if (persist()) s_msg[0] = 0;
        } else {
            kosync_url_normalize(s_edit_buf);
            if (!kosync_url_valid(s_edit_buf, sizeof(s_cfg.server))) say("Địa chỉ máy chủ phải bắt đầu bằng http:// hoặc https://");
            else if (!kosync_url_key_allowed(s_edit_buf)) say("http:// chỉ dùng được với địa chỉ IP trong mạng nhà. Hãy dùng https://");
            else { snprintf(s_cfg.server, sizeof(s_cfg.server), "%s", s_edit_buf); if (persist()) s_msg[0] = 0; }
        }
    }
    memset(s_edit_buf, 0, sizeof(s_edit_buf));      /* the plain password never outlives the editor */
}
static void check_login(void) {
    s_msg[0] = 0;
    if (kosync_job_check_login(&s_cfg) == ESP_OK) { s_busy = true; return; }
    kosync_job_status_t st; kosync_job_status(&st);
    say(st.phase == KOSYNC_JOB_FAILED ? st.message : "Đang có tác vụ khác, hãy chờ giây lát");
    if (st.phase == KOSYNC_JOB_FAILED) kosync_job_ack();
}
static void clear_account(void) {
    if (!s_clear_confirm) { s_clear_confirm = true; return; }
    s_clear_confirm = false;
    if (kosync_store_clear() != ESP_OK) { say("Không xóa được, hãy thử lại"); return; }
    kosync_cfg_wipe(&s_cfg);
    kosync_cfg_defaults(&s_cfg);
    say("Đã xóa tài khoản khỏi máy.");
}
static bool go_back(void) {
    if (s_view == V_EDIT) { close_editor(false); return true; }
    return false;
}

static app_redraw_t action_at(app_ctx_t *ctx, int x, int y) {
    if (y < 160 && x < 120) {
        if (go_back()) return APP_REDRAW_PAGE;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    if (y < 160 && x >= 510 && s_busy) { kosync_job_cancel_join(); return APP_REDRAW_PAGE; }
    if (s_busy) return APP_REDRAW_NONE;
    for (int i = 0; i < CARDS; ++i) if (ui_rect_hit((EpdRect){36, CARD_Y(i), 612, 100}, x, y)) {
        if (i == F_MATCH) {
            s_cfg.match = s_cfg.match == KOSYNC_MATCH_FILENAME ? KOSYNC_MATCH_CONTENT : KOSYNC_MATCH_FILENAME;
            s_msg[0] = 0;
            persist();
        } else if (i == F_AUTO) {
            bool next = !s_auto;
            if (kosync_store_auto_set(next) == ESP_OK) {
                s_auto = next;
                say(next ? "Đã bật. Mở sách: tự lấy tiến độ. Đóng sách/ngủ: chỉ gửi khi Wi-Fi đang bật sẵn." : "Đã tắt tự đồng bộ.");
            } else say("Không lưu được vào bộ nhớ máy, hãy thử lại");
        } else open_editor((field_t)i);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(BTN_LEFT, x, y)) { s_clear_confirm = false; check_login(); return APP_REDRAW_PAGE; }
    if (ui_rect_hit(BTN_RIGHT, x, y)) { clear_account(); return APP_REDRAW_PAGE; }
    if (s_clear_confirm) { s_clear_confirm = false; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}

/* ---------- keyboard (same partial-update pattern as app_opds.c) ---------- */
static app_redraw_t edit_paint(app_ctx_t *ctx, bool field) {
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, UI_SYSTEM_KEYBOARD_TOP, FIELD_RECT, 29, s_field == F_PASS, NULL, field);
    s_area = update.area; s_input_layout = update.layout; s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static app_redraw_t edit_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS)
        return ui_keyboard_press(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms) ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    bool feedback = ev->type != UI_GESTURE_LONG_PRESS && ui_keyboard_release();
    if (ev->type != UI_GESTURE_TAP) return feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y < 160 && x < 160) { close_editor(false); return APP_REDRAW_PAGE; }
    if (y < 160 && x > 510) { close_editor(true); return s_view == V_EDIT ? APP_REDRAW_NONE : APP_REDRAW_PAGE; }
    if (ui_text_input_tap(&s_edit, FIELD_RECT, 29, s_field == F_PASS, NULL, x, y)) return edit_paint(ctx, true);
    if (y < UI_SYSTEM_KEYBOARD_TOP) return feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms);
    if (result == UI_KEYBOARD_DONE) { close_editor(true); if (s_view != V_EDIT) return APP_REDRAW_PAGE; result = UI_KEYBOARD_CHANGED; }
    return result == UI_KEYBOARD_CHANGED || feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
}
static app_redraw_t ks_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (s_view == V_EDIT) return edit_gesture(ctx, ev);
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    return action_at(ctx, ev->x0, ev->y0);
}
static bool ks_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_AREA || s_view != V_EDIT) return false;
    if (s_input_settle) {
        guard_draw_result(ctx->hl, update_display_area_full_with(ctx->hl, &E0470_WAVEFORM, MODE_GL16, s_area));
        s_input_settle = false;
        return true;
    }
    guard_draw_result(ctx->hl, update_display_area_diff_with(ctx->hl, s_input_layout ? &E0470_WAVEFORM : &E0470_FOLLOW_WAVEFORM,
                                                             s_input_layout ? MODE_GL16 : MODE_DU, s_area));
    return true;
}
static EpdRect ks_area(app_ctx_t *ctx) { (void)ctx; return s_area; }
static app_redraw_t ks_tick(app_ctx_t *ctx) {
    if (s_view == V_EDIT && !ctx->consumed) {
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0, ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED ||
            ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return edit_paint(ctx, false);
    }
    kosync_job_status_t st; kosync_job_status(&st);
    if (st.revision == s_seen_rev) return APP_REDRAW_NONE;
    s_seen_rev = st.revision;
    if (!s_busy || st.phase == KOSYNC_JOB_IDLE || st.phase == KOSYNC_JOB_BUSY) return APP_REDRAW_NONE;
    s_busy = false;
    say(st.message);
    kosync_job_ack();
    return APP_REDRAW_PAGE;
}
static app_redraw_t ks_key(app_ctx_t *ctx, int key) {
    if (key != UI_KEY_1) return APP_REDRAW_NONE;
    if (go_back()) return APP_REDRAW_PAGE;
    ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static bool ks_edge_back(app_ctx_t *ctx) { (void)ctx; return true; }
static bool ks_back_swipe_area(app_ctx_t *ctx, const ui_gesture_event_t *ev) { (void)ctx; return s_view != V_EDIT || ev->y0 < UI_SYSTEM_KEYBOARD_TOP; }

static void ks_stop(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
    kosync_job_cancel_join();
    kosync_job_ack();
    s_busy = false;
}
static void ks_enter(app_ctx_t *ctx) {
    (void)ctx;
    kosync_store_load(&s_cfg);
    s_auto = kosync_store_auto_get();
    s_view = V_MAIN; s_busy = s_clear_confirm = false; s_msg[0] = 0;
    kosync_job_status_t st; kosync_job_status(&st); s_seen_rev = st.revision;
}
static void ks_exit(app_ctx_t *ctx) {
    ks_stop(ctx);
    kosync_cfg_wipe(&s_cfg);
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    s_view = V_MAIN;
}
static void ks_before_lock(app_ctx_t *ctx) {
    ks_stop(ctx);
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    s_view = V_MAIN;
}

const app_desc_t app_kosync = {
    .title = "Đồng bộ KOReader",
    .detail = "Đồng bộ tiến độ đọc với KOReader",
    .enter_full = true,
    .binary_ui = false,
    .edge_back_enabled = ks_edge_back,
    .back_swipe_area = ks_back_swipe_area,
    .on_enter = ks_enter,
    .on_exit = ks_exit,
    .on_media_lost = ks_stop,
    .on_before_lock = ks_before_lock,
    .render = render,
    .present = ks_present,
    .area_hint = ks_area,
    .on_tick = ks_tick,
    .on_gesture = ks_gesture,
    .on_key = ks_key,
};
