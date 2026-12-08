/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 6b: KOSync inside the reader (included by app_book.c under KIIKO_VI_PROFILE only).
 *  - toolbar "Thêm" -> sheet READER_PANEL_KOSYNC -> "Đồng bộ tiến độ": pull, then push / ask / nothing by kosync_plan();
 *  - auto (toggle on the settings page): on open a background pull that only speaks up when the other device is
 *    ahead; on close/sleep a fire-and-forget push that runs ONLY when Wi-Fi is already up (it never turns Wi-Fi on,
 *    never waits, never blocks closing). Waking from sleep re-opens the book without a pull (no Wi-Fi on every wake).
 * Position: chapter + whole-book percentage; wave 6c adds the place inside an EPUB chapter (xpointer, kosync_xpath.c).
 */
#include <math.h>
#include "kosync_http.h"
#include "kosync_xpath.h"
#include "zip_reader.h"
#define KS_TOP 700
#define KS_OPEN_WIFI_MS 15000   /* on-open pull: give Wi-Fi at most this long, then stay silent */

typedef enum { KS_MENU, KS_BUSY, KS_ASK, KS_RESULT } ks_state_t;
enum { KS_WAIT_NONE, KS_WAIT_PULL_MANUAL, KS_WAIT_PULL_AUTO, KS_WAIT_PUSH_MANUAL };
static ks_state_t s_ks_state;
static int s_ks_wait;
static bool s_ks_ask_pending, s_ks_login_link, s_ks_push_after_pull;
static unsigned s_ks_rev;
static char s_ks_msg[112], s_ks_line1[96], s_ks_line2[96], s_ks_device_id[33], s_ks_path[BOOK_STORE_PATH_MAX];
static char s_ks_last_path[BOOK_STORE_PATH_MAX];
static float s_ks_last_pct = -1.0f;
static uint32_t s_ks_chapter, s_ks_off;
static kosync_progress_t s_ks_local;

static uint32_t ks_zero(void *c, uint32_t ch) { (void)c; (void)ch; return 0; }
static uint32_t ks_start(void *c, uint32_t ch) { (void)c; return book_chapter_byte_offset(ch); }
/// TXT books are one "chapter" for KOReader (no DocFragment); `real` is always the chapter table of this book.
static bool ks_layouts(kosync_layout_t *sync, kosync_layout_t *real) {
    uint32_t total = book_total_bytes(), count = (uint32_t)book_chapter_count();
    if (!total || !count) return false;
    *real = (kosync_layout_t){count, total, ks_start, NULL};
    *sync = book_kind() == BOOK_KIND_TXT ? (kosync_layout_t){1, total, ks_zero, NULL} : *real;
    return true;
}
static bool ks_local_pos(const kosync_layout_t *sync, kosync_progress_t *p) {
    if (!s_text || !s_path[0] || !book_layout_page_count()) return false;
    uint32_t off = (uint32_t)reader_saved_offset(s_page), chapter = (uint32_t)s_chapter;
    if (sync->chapters == 1) { off += book_chapter_byte_offset(s_chapter); chapter = 0; }
    float pct;
    memset(p, 0, sizeof(*p));
    if (!kosync_to_remote(sync, chapter, off, p->progress, sizeof(p->progress), &pct)) return false;
    p->percentage = pct;
    return true;
}
static bool ks_jump_target(const kosync_layout_t *sync, const kosync_layout_t *real, const kosync_progress_t *r,
                           uint32_t *chapter, uint32_t *off) {
    if (!kosync_from_remote(sync, r->progress, r->percentage, chapter, off, NULL)) return false;
    if (sync->chapters == 1 && real->chapters > 1 && !kosync_split_abs(real, *off, chapter, off)) return false;
    return *chapter < real->chapters;
}

/* ---------- wave 6c: finer position inside an EPUB chapter ----------
 * Push: our text offset -> number of base characters before it (whitespace and combining marks are not counted, so it
 * equals the count in the raw HTML) -> the chapter XHTML is streamed once through kosync_xpath.c -> an xpointer like
 * /body/DocFragment[3]/body/div[2]/p[4]/text().17. Pull: the reverse. Any failure keeps chapter + percentage.
 * Only whole chapters: a chapter read in windows (s_part_*) has no complete text in memory. TXT stays percent-only. */
static char s_ks_remote_xp[sizeof(((kosync_progress_t *)0)->progress)];
static bool ks_html_read(void *ctx, void *buf, size_t cap, size_t *got) {
    return zip_stream_read((zip_stream_t *)ctx, buf, cap, got) == ESP_OK;
}
static bool ks_fine_ok(void) { return book_kind() == BOOK_KIND_EPUB && s_text && !s_part_more && !s_part_base; }
static void ks_add_fine(kosync_progress_t *p) {
    size_t off = reader_page_offset(s_page);
    zip_stream_t *zs;
    char xp[sizeof(p->progress)];
    if (!ks_fine_ok() || off > s_text_len || book_chapter_html_open(s_chapter, &zs) != ESP_OK) return;
    bool ok = kosync_xp_locate(ks_html_read, zs, (uint32_t)s_chapter + 1, kosync_xp_base_count(s_text, off), xp, sizeof(xp));
    zip_stream_close(zs);
    if (ok) memcpy(p->progress, xp, strlen(xp) + 1);
}
/// The chapter is loaded: move to the exact place of the remote xpointer when it resolves inside it.
static void ks_fine_jump(void) {
    uint32_t base;
    size_t at;
    zip_stream_t *zs;
    if (!ks_fine_ok() || kosync_xp_fragment(s_ks_remote_xp) != (uint32_t)s_chapter + 1 ||
        book_chapter_html_open(s_chapter, &zs) != ESP_OK) return;
    bool ok = kosync_xp_resolve(ks_html_read, zs, s_ks_remote_xp, &base);
    zip_stream_close(zs);
    if (!ok || !kosync_xp_text_offset(s_text, s_text_len, base, &at)) return;
    lock_draw();
    invalidate_prep();
    s_page = book_layout_page_for_offset(at);
    s_jump_page = s_page; s_jump_offset = at;
    unlock_draw();
    release_page_images();
    prepare_inline_image();
}
/// Account + doc id for the open book. False sets the result text (and the login link when it helps).
static bool ks_prepare(kosync_cfg_t *cfg, char doc[33]) {
    kosync_store_load(cfg);
    s_ks_login_link = false;
    if (!kosync_cfg_has_account(cfg)) {
        snprintf(s_ks_msg, sizeof(s_ks_msg), "Chưa đăng nhập KOReader Sync");
        s_ks_login_link = true;
        return false;
    }
    if (!s_path[0] || !kosync_doc_id(cfg, s_path, doc)) {
        snprintf(s_ks_msg, sizeof(s_ks_msg), "Không đọc được sách để lấy mã tài liệu");
        return false;
    }
    snprintf(s_ks_device_id, sizeof(s_ks_device_id), "%s", cfg->device_id);
    return true;
}
static void ks_result(const char *text) {
    snprintf(s_ks_msg, sizeof(s_ks_msg), "%s", text);
    s_ks_state = KS_RESULT; s_ks_wait = KS_WAIT_NONE;
}
static void ks_wipe_cfg_doc(kosync_cfg_t *cfg) { kosync_cfg_wipe(cfg); }

/* ---------- starting work ---------- */
static void ks_start_pull(bool manual) {
    kosync_cfg_t cfg;
    char doc[33];
    s_ks_push_after_pull = false;
    if (manual) { s_ks_state = KS_BUSY; s_ks_wait = KS_WAIT_NONE; }
    if (!ks_prepare(&cfg, doc)) {
        kosync_cfg_wipe(&cfg);
        if (manual) s_ks_state = KS_RESULT;
        return;
    }
    snprintf(s_ks_path, sizeof(s_ks_path), "%s", s_path);
    esp_err_t err = kosync_job_pull(&cfg, doc, manual ? 0 : KS_OPEN_WIFI_MS);
    ks_wipe_cfg_doc(&cfg);
    if (err == ESP_OK) {
        kosync_job_status_t st; kosync_job_status(&st);
        s_ks_rev = st.revision;
        s_ks_wait = manual ? KS_WAIT_PULL_MANUAL : KS_WAIT_PULL_AUTO;
        if (manual) snprintf(s_ks_msg, sizeof(s_ks_msg), "Đang đồng bộ tiến độ...");
        return;
    }
    if (manual) {
        kosync_job_status_t st; kosync_job_status(&st);
        ks_result(st.phase == KOSYNC_JOB_FAILED ? st.message : "Đang có tác vụ mạng khác, hãy chờ giây lát");
        if (st.phase == KOSYNC_JOB_FAILED) { kosync_job_result_t r; kosync_job_result(&r); s_ks_login_link = r.err == KOSYNC_NO_ACCOUNT || r.err == KOSYNC_AUTH; kosync_job_ack(); }
    }
}
/// Push `s_ks_local`. `manual`: show progress; otherwise fire and forget (only when Wi-Fi is already up).
static void ks_start_push(bool manual) {
    kosync_cfg_t cfg;
    char doc[33];
    if (!ks_prepare(&cfg, doc)) {
        kosync_cfg_wipe(&cfg);
        if (manual) s_ks_state = KS_RESULT;
        return;
    }
    snprintf(s_ks_path, sizeof(s_ks_path), "%s", s_path);
    if (manual || kosync_net_ready_now()) ks_add_fine(&s_ks_local);   /* close/sleep with Wi-Fi down: no HTML pass for nothing */
    esp_err_t err = kosync_job_push(&cfg, doc, &s_ks_local, !manual);
    ks_wipe_cfg_doc(&cfg);
    if (!manual) return;
    if (err == ESP_OK) {
        kosync_job_status_t st; kosync_job_status(&st);
        s_ks_rev = st.revision; s_ks_state = KS_BUSY; s_ks_wait = KS_WAIT_PUSH_MANUAL;
        snprintf(s_ks_msg, sizeof(s_ks_msg), "Đang gửi tiến độ...");
    } else ks_result("Đang có tác vụ mạng khác, hãy chờ giây lát");
}
static app_redraw_t ks_close_panel(void) {
    s_reader_panel = READER_PANEL_NONE;
    s_ks_state = KS_MENU; s_ks_wait = KS_WAIT_NONE; s_ks_msg[0] = 0; s_ks_login_link = false;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static app_redraw_t ks_menu_open(app_ctx_t *ctx) {
    if (s_ks_state != KS_BUSY && s_ks_state != KS_ASK) { s_ks_state = KS_MENU; s_ks_msg[0] = 0; s_ks_login_link = false; }
    return rc_open(ctx, READER_PANEL_KOSYNC);
}

/* ---------- book open / close ---------- */
static void ks_on_open(app_ctx_t *ctx) {
    (void)ctx;
    s_ks_state = KS_MENU; s_ks_wait = KS_WAIT_NONE; s_ks_ask_pending = false; s_ks_msg[0] = 0;
    s_ks_last_path[0] = 0; s_ks_last_pct = -1.0f; s_ks_remote_xp[0] = 0;
    if (!kosync_store_auto_get()) return;
    ks_start_pull(false);
}
/// Closing the book / going to sleep: fire and forget, skipped when auto sync is off or the position did not move.
static void ks_on_close(void) {
    if (s_ks_wait == KS_WAIT_PULL_AUTO) kosync_job_cancel();   /* no join: closing never waits */
    s_ks_wait = KS_WAIT_NONE; s_ks_ask_pending = false;
    if (s_view != READING || !kosync_store_auto_get()) return;
    kosync_layout_t sync, real;
    if (!ks_layouts(&sync, &real) || !ks_local_pos(&sync, &s_ks_local)) return;
    if (!strcmp(s_ks_last_path, s_path) && fabsf(s_ks_last_pct - s_ks_local.percentage) < 0.001f) return;
    ks_start_push(false);
    snprintf(s_ks_last_path, sizeof(s_ks_last_path), "%s", s_path);
    s_ks_last_pct = s_ks_local.percentage;
}

/* ---------- job results ---------- */
static void ks_on_pull_done(const kosync_job_result_t *r, bool manual) {
    kosync_layout_t sync, real;
    if (strcmp(s_ks_path, s_path) || !ks_layouts(&sync, &real) || !ks_local_pos(&sync, &s_ks_local)) { if (manual) ks_result("Không lấy được vị trí đọc hiện tại"); return; }
    bool self = r->have_remote && s_ks_device_id[0] && !strcmp(r->remote.device_id, s_ks_device_id);
    kosync_plan_t plan = kosync_plan(r->have_remote, s_ks_local.percentage, r->remote.percentage, self);
    if (plan == KOSYNC_PLAN_ASK) {
        if (!ks_jump_target(&sync, &real, &r->remote, &s_ks_chapter, &s_ks_off)) { if (manual) ks_result("Vị trí trên máy chủ không khớp sách này"); return; }
        char there[64], here[64];
        kosync_describe(sync.chapters == 1 ? real.chapters : sync.chapters, s_ks_chapter, r->remote.percentage, there, sizeof(there));
        kosync_describe(real.chapters, s_chapter, s_ks_local.percentage, here, sizeof(here));
        snprintf(s_ks_line1, sizeof(s_ks_line1), "Máy khác đang ở %s.", there);
        snprintf(s_ks_line2, sizeof(s_ks_line2), "Máy này: %s", here);
        snprintf(s_ks_remote_xp, sizeof(s_ks_remote_xp), "%s", sync.chapters > 1 && strlen(r->remote.progress) < sizeof(s_ks_remote_xp) - 1 ? r->remote.progress : "");   /* a cut-off xpointer is never used */
        s_ks_state = KS_ASK; s_ks_wait = KS_WAIT_NONE;
        if (s_reader_panel == READER_PANEL_KOSYNC) return;
        s_ks_ask_pending = true;                 /* auto on open: the sheet opens when the reader is free */
        return;
    }
    if (!manual) { s_ks_wait = KS_WAIT_NONE; return; }                 /* auto: nothing to say */
    if (plan == KOSYNC_PLAN_SAME) { ks_result("Đã đồng bộ"); return; }
    ks_start_push(true);                                               /* ours is ahead (or the server has nothing yet) */
}
static app_redraw_t ks_tick(app_ctx_t *ctx) {
    if (s_ks_ask_pending && s_view == READING && s_text && s_reader_panel == READER_PANEL_NONE && !s_clear_confirm) {
        s_ks_ask_pending = false;
        if (s_ks_state == KS_ASK && !strcmp(s_ks_path, s_path)) return ks_menu_open(ctx);
    }
    if (s_ks_wait == KS_WAIT_NONE) return APP_REDRAW_NONE;
    kosync_job_status_t st; kosync_job_status(&st);
    if (st.revision == s_ks_rev || st.phase == KOSYNC_JOB_BUSY || st.phase == KOSYNC_JOB_IDLE || kosync_job_active()) return APP_REDRAW_NONE;
    s_ks_rev = st.revision;
    kosync_job_result_t r; kosync_job_result(&r);
    int wait = s_ks_wait;
    kosync_job_ack();
    s_ks_wait = KS_WAIT_NONE;
    bool manual = wait != KS_WAIT_PULL_AUTO;
    if (st.phase == KOSYNC_JOB_CANCELLED) { if (manual) ks_result("Đã hủy"); return manual ? APP_REDRAW_PAGE : APP_REDRAW_NONE; }
    if (st.phase == KOSYNC_JOB_FAILED) {
        if (!manual) return APP_REDRAW_NONE;                           /* auto on open never nags */
        s_ks_login_link = r.err == KOSYNC_AUTH;
        ks_result(st.message);
        return APP_REDRAW_PAGE;
    }
    if (wait == KS_WAIT_PUSH_MANUAL) { ks_result("Đã đồng bộ"); return APP_REDRAW_PAGE; }
    ks_on_pull_done(&r, manual);
    return s_reader_panel == READER_PANEL_KOSYNC ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}

/* ---------- panel ---------- */
static EpdRect ks_done_rect(void) { return (EpdRect){36, 1141, 612, 58}; }
static EpdRect ks_btn_rect(int i) { return (EpdRect){36 + i * 312, 1141, 300, 58}; }
static EpdRect ks_card_rect(void) { return (EpdRect){36, KS_TOP + 120, 612, 110}; }
static EpdRect ks_dict_rect(void) { return (EpdRect){36, KS_TOP + 240, 612, 110}; }
static EpdRect ks_login_rect(void) { return (EpdRect){36, KS_TOP + 290, 612, 90}; }
static void ks_black_button(uint8_t *fb, EpdRect r, const char *label) {
    ui_fill_round_rect(fb, r, 20, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){r.x + 8, r.y + 4, r.width - 16, r.height - 8}, 26, label, EPD_DRAW_ALIGN_CENTER, true);
}
static void ks_light_button(uint8_t *fb, EpdRect r, const char *label) {
    ui_fill_round_rect(fb, r, 20, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, r, 20, 0x58);
    ui_text_box(fb, (EpdRect){r.x + 8, r.y + 4, r.width - 16, r.height - 8}, 26, label, EPD_DRAW_ALIGN_CENTER, false);
}
static void ks_draw(uint8_t *fb) {
    draw_sheet(fb, KS_TOP, s_ks_state == KS_MENU ? "Thêm" : "Đồng bộ tiến độ");
    if (s_ks_state == KS_MENU) {
        EpdRect c = ks_card_rect();
        ui_fill_round_rect(fb, c, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, c, 20, 0x68);
        ui_text_box(fb, (EpdRect){c.x + 21, c.y + 12, c.width - 90, 44}, 28, "Đồng bộ tiến độ", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){c.x + 21, c.y + 60, c.width - 90, 40}, 21, "KOReader Sync · chương và phần trăm", EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, c.x + c.width - 30, c.y + c.height / 2, 25, UI_ICON_CHEVRON_RIGHT, 0x38);
        EpdRect d = ks_dict_rect();                          /* wave 20 */
        ui_fill_round_rect(fb, d, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, d, 20, 0x68);
        ui_text_box(fb, (EpdRect){d.x + 21, d.y + 12, d.width - 90, 44}, 28, "Tra từ", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){d.x + 21, d.y + 60, d.width - 90, 40}, 21, "Chọn từ trên trang · Việt–Việt, Anh–Việt", EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, d.x + d.width - 30, d.y + d.height / 2, 25, UI_ICON_CHEVRON_RIGHT, 0x38);
        ks_black_button(fb, ks_done_rect(), "Đóng");
    } else if (s_ks_state == KS_BUSY) {
        ui_text_box(fb, (EpdRect){36, KS_TOP + 190, 612, 56}, 28, s_ks_msg, EPD_DRAW_ALIGN_CENTER, false);
        ks_black_button(fb, ks_done_rect(), "Hủy");
    } else if (s_ks_state == KS_ASK) {
        ui_text_box(fb, (EpdRect){36, KS_TOP + 150, 612, 50}, 28, s_ks_line1, EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){36, KS_TOP + 206, 612, 50}, 28, "Chuyển tới đó?", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){36, KS_TOP + 280, 612, 40}, 21, s_ks_line2, EPD_DRAW_ALIGN_CENTER, false);
        ks_black_button(fb, ks_btn_rect(0), "Chuyển tới");
        ks_light_button(fb, ks_btn_rect(1), "Ở lại");
    } else {
        ui_text_box(fb, (EpdRect){36, KS_TOP + 150, 612, 56}, 28, s_ks_msg, EPD_DRAW_ALIGN_CENTER, false);
        if (s_ks_login_link) {
            EpdRect c = ks_login_rect();
            ui_fill_round_rect(fb, c, 20, UI_GRAY_WHITE);
            ui_draw_control_frame(fb, c, 20, 0x68);
            ui_text_box(fb, (EpdRect){c.x + 21, c.y + 20, c.width - 90, 50}, 26, "Mở trang Đồng bộ KOReader", EPD_DRAW_ALIGN_LEFT, false);
            ui_draw_icon(fb, c.x + c.width - 30, c.y + c.height / 2, 25, UI_ICON_CHEVRON_RIGHT, 0x38);
        }
        ks_black_button(fb, ks_done_rect(), "Đóng");
    }
}
static app_redraw_t ks_jump_now(app_ctx_t *ctx) {
    if (s_ks_chapter < book_chapter_count() && load_chapter(ctx, s_ks_chapter, s_ks_off, false)) {
        ks_fine_jump();
        save_progress();
        s_ks_last_path[0] = 0;
        return ks_close_panel();
    }
    ks_result("Không chuyển được tới vị trí đó");
    return APP_REDRAW_PAGE;
}
static app_redraw_t ks_panel_action(app_ctx_t *ctx, int x, int y) {
    switch (s_ks_state) {
    case KS_MENU:
        if (ui_rect_hit(ks_card_rect(), x, y)) { ks_start_pull(true); return APP_REDRAW_PAGE; }
        if (ui_rect_hit(ks_dict_rect(), x, y)) { ks_close_panel(); return rdict_open(ctx); }
        if (y < KS_TOP || ui_rect_hit(ks_done_rect(), x, y)) return ks_close_panel();
        return APP_REDRAW_NONE;
    case KS_BUSY:
        if (ui_rect_hit(ks_done_rect(), x, y)) { kosync_job_cancel(); ks_result("Đã hủy"); return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    case KS_ASK:
        if (ui_rect_hit(ks_btn_rect(0), x, y)) return ks_jump_now(ctx);
        if (ui_rect_hit(ks_btn_rect(1), x, y)) { ks_start_push(true); return APP_REDRAW_PAGE; }   /* stay: ours goes up */
        return APP_REDRAW_NONE;
    default:
        if (s_ks_login_link && ui_rect_hit(ks_login_rect(), x, y)) {
            extern const app_desc_t app_kosync;
            ks_close_panel();
            ctx->request_app = &app_kosync;
            return APP_REDRAW_NONE;
        }
        if (y < KS_TOP || ui_rect_hit(ks_done_rect(), x, y)) return ks_close_panel();
        return APP_REDRAW_NONE;
    }
}
