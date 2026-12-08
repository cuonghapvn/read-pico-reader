/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 4b: "Thư viện trực tuyến" (OPDS 1.x catalogs). Own page for lab-eink-reader.
 * Views: catalog list (presets + the owner's) -> add/edit form -> one-field editor with the shared keyboard;
 * feed page (entries, local pages of 6, feed prev/next links, bounded back stack, search) -> entry detail with
 * download progress, cancel and "Đọc ngay". Network work runs in main/opds/opds_client.c (one background job);
 * this file only polls its status on the UI thread. A 401 opens a login form that saves the credentials to the
 * catalog (NVS, https:// only, never logged) and retries.
 * E-ink: page changes use the normal page refresh (entering is the only full refresh); keyboard input and the
 * download progress bar repaint only their own rectangles.
 */
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "app_content_open.h"
#include "book_library.h"
#include "book_store.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "opds.h"
#include "opds_client.h"
#include "opds_store.h"
#include "opds_ui.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "big_text.h"
#include "ui_nav.h"
#include "ui_text_input.h"

extern const app_desc_t app_book;

typedef enum { V_LIST, V_FORM, V_EDIT, V_FEED, V_DETAIL } view_t;
typedef enum { F_NAME, F_URL, F_USER, F_PASS, F_SEARCH } field_t;
typedef enum { NAV_PUSH, NAV_BACK, NAV_REPLACE } nav_t;
typedef enum { REQ_FEED, REQ_SEARCH, REQ_DOWNLOAD } req_t;
typedef enum { D_NONE, D_RUN, D_DONE, D_FAIL } dl_t;

/* wave 13 "Chữ to": the catalog list and the feed list show fewer, taller rows while the switch is on
 * (ui_big_text_active() is true only inside render/gesture of those two views, see big_scope()). */
static big_rows_t list_layout(void) { return big_rows(ui_big_text_active(), 640, 5, 120, 104); }
static big_rows_t feed_layout(void) { return big_rows(ui_big_text_active(), 646, 6, 106, 96); }
#define LIST_ROWS (list_layout().rows)
#define FEED_ROWS (feed_layout().rows)
static EpdRect list_row(int i) { big_rows_t l = list_layout(); return (EpdRect){36, 212 + i * l.pitch, 612, l.h}; }
/* wave 17: the add/edit form (4 fields at most) and the book detail page use the same switch. */
static big_rows_t form_layout(void) { return big_rows(ui_big_text_active(), 4 * 145, 4, 116, 100); }
static EpdRect form_field_rect(int i) { big_rows_t l = form_layout(); return (EpdRect){36, 212 + i * l.pitch, 612, l.h}; }
static EpdRect feed_row(int i) { big_rows_t l = feed_layout(); return (EpdRect){36, 206 + i * l.pitch, 612, l.h}; }
#define PAGER_TOP 852
#define FIELD_RECT ((EpdRect){36, 242, 612, 82})
#define BTN_CENTER ((EpdRect){180, 976, 324, 84})
#define BTN_LEFT ((EpdRect){36, 976, 288, 84})
#define BTN_RIGHT ((EpdRect){360, 976, 288, 84})
#define PROGRESS_RECT ((EpdRect){36, 860, 612, 100})

static view_t s_view, s_form_return, s_edit_return;
static opds_catalog_t s_cats[OPDS_CATALOG_MAX], s_form;
static unsigned s_cat_count;
static int s_cat = -1, s_list_page, s_form_index = -1, s_feed_page;
static bool s_form_login, s_delete_confirm, s_busy, s_have_feed;
static char s_form_msg[112], s_msg[112];
static field_t s_edit_field;
static char s_edit_buf[256];
static ui_text_edit_t s_edit;
static char s_search[128];
static opds_back_t s_back;
static char s_cur_url[OPDS_URL_MAX], s_req_url[OPDS_URL_MAX], s_nav_url[OPDS_URL_MAX], s_detail_url[OPDS_URL_MAX];
static bool s_req_template;
static req_t s_req;
static nav_t s_nav;
static opds_entry_t s_detail;
static dl_t s_dl;
static char s_done_path[288];
static unsigned s_seen_rev, s_painted_percent;
static EpdRect s_area;
static bool s_input_layout, s_input_settle;

/* ---------- small drawing helpers ---------- */
static void fit_utf8(char *out, size_t cap, const char *in, size_t max_bytes) {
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
/// Word-wrapped text in `box` (fixed size, no system scaling); the last line ends with "…" when cut.
static void wrap_text(uint8_t *fb, EpdRect box, int px, const char *text, int max_lines) {
    char line[200];
    const char *p = text ? text : "";
    if (ui_big_text_active()) px = big_text_px(px);   /* wave 17: callers give fewer lines in big mode */
    int y = box.y, line_h = px * 3 / 2;
    for (int n = 0; n < max_lines && *p; ++n, y += line_h) {
        while (*p == ' ') ++p;
        size_t best = 0, i = 0;
        while (p[i] && i < sizeof(line) - 4) {
            size_t next = i;
            while (p[next] && p[next] != ' ') next++;                    /* through the next word */
            if (next >= sizeof(line) - 4) next = sizeof(line) - 4;
            memcpy(line, p, next); line[next] = 0;
            if (ui_text_fixed_width_px(px, line) > box.width) break;
            best = i = next;
            if (p[i] == ' ') i++; else break;
        }
        if (!best) {                                                      /* one word longer than the line */
            while (p[best] && best < sizeof(line) - 8) {
                size_t step = ((unsigned char)p[best] < 0x80) ? 1 : ((unsigned char)p[best] < 0xE0) ? 2 : ((unsigned char)p[best] < 0xF0) ? 3 : 4;
                memcpy(line, p, best + step); line[best + step] = 0;
                if (ui_text_fixed_width_px(px, line) > box.width && best) break;
                best += step;
            }
        }
        memcpy(line, p, best); line[best] = 0;
        p += best;
        if (n == max_lines - 1 && *p) {                                  /* cut: end with an ellipsis that fits */
            size_t k = best;
            for (;;) {
                memcpy(line + k, "…", 4);
                if (!k || ui_text_fixed_width_px(px, line) <= box.width) break;
                do --k; while (k && ((unsigned char)line[k] & 0xC0) == 0x80);
            }
        }
        ui_text_fixed(fb, box.x, y, px, line, EPD_DRAW_ALIGN_LEFT, false);
    }
}
static void header(uint8_t *fb, const char *title, const char *action) {
    const bool big = ui_big_text_suspend();   /* wave 13: the header keeps its size */
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    char t[96]; fit_utf8(t, sizeof(t), title, 60);
    ui_text_box(fb, (EpdRect){120, 79, 400, 66}, 32, t, EPD_DRAW_ALIGN_CENTER, false);
    if (action) ui_text_box(fb, (EpdRect){520, 79, 128, 66}, 25, action, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
    ui_big_text_end(big);
}
static void card(uint8_t *fb, EpdRect r) { ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, r, 22, 0x70); }
static const char *field_label(field_t f) {
    return f == F_NAME ? "Tên thư viện" : f == F_URL ? "Địa chỉ OPDS" : f == F_USER ? "Tên đăng nhập" : f == F_PASS ? "Mật khẩu" : "Tìm kiếm";
}
static char *form_field(field_t f) { return f == F_NAME ? s_form.name : f == F_URL ? s_form.url : f == F_USER ? s_form.user : s_form.pass; }
static size_t form_cap(field_t f) { return f == F_NAME ? sizeof(s_form.name) : f == F_URL ? sizeof(s_form.url) : f == F_USER ? sizeof(s_form.user) : sizeof(s_form.pass); }

/* ---------- client requests ---------- */
static void issue(void) {
    if (s_cat < 0 || s_cat >= (int)s_cat_count) return;
    esp_err_t err;
    s_msg[0] = 0;
    if (s_req == REQ_FEED) err = opds_client_fetch(&s_cats[s_cat], s_req_url);
    else if (s_req == REQ_SEARCH) err = opds_client_search(&s_cats[s_cat], s_req_url, s_req_template, s_search);
    else {
        err = opds_client_download(&s_cats[s_cat], s_detail_url, s_detail.title, s_detail.acq_type, s_detail.acq_length);
        s_painted_percent = 0;
        if (err == ESP_OK) s_dl = D_RUN;
    }
    s_busy = err == ESP_OK;
    if (!s_busy) {                            /* refused at start: show the client's reason now */
        opds_status_t st; opds_client_status(&st);
        snprintf(s_msg, sizeof(s_msg), "%s", st.phase == OPDS_FAILED ? st.message : "Đang có tác vụ khác, hãy chờ giây lát");
        if (s_req == REQ_DOWNLOAD) s_dl = D_FAIL;
        if (st.phase == OPDS_FAILED) { opds_client_ack(); opds_client_status(&st); s_seen_rev = st.revision; }
    }
}
static void open_feed(const char *url, nav_t nav) {
    snprintf(s_req_url, sizeof(s_req_url), "%s", url);
    s_req = REQ_FEED; s_nav = nav;
    issue();
}
static void open_catalog(int index) {
    s_cat = index; s_have_feed = false; s_cur_url[0] = 0; s_feed_page = 0;
    opds_back_clear(&s_back);
    s_view = V_FEED;
    open_feed(s_cats[index].url, NAV_REPLACE);
}
static void cancel_job(void) {
    opds_client_cancel_join();
}

/* ---------- views ---------- */
static void render_list(uint8_t *fb) {
    header(fb, "Thư viện trực tuyến", NULL);
    int pages = ((int)s_cat_count + LIST_ROWS - 1) / LIST_ROWS;
    if (s_list_page >= pages) s_list_page = pages ? pages - 1 : 0;
    if (!s_cat_count) ui_text_vc(fb, 342, 430, 24, "Chưa có thư viện nào. Bấm «Thêm thư viện»", EPD_DRAW_ALIGN_CENTER, false);
    else ui_text_box(fb, (EpdRect){36, 166, 612, 34}, 19, "Chọn một thư viện OPDS để duyệt và tải sách", EPD_DRAW_ALIGN_LEFT, false);
    for (int i = 0; i < LIST_ROWS; ++i) {
        int index = s_list_page * LIST_ROWS + i;
        if (index >= (int)s_cat_count) break;
        EpdRect r = list_row(i);
        const bool big = ui_big_text_active();
        card(fb, r);
        ui_draw_icon(fb, r.x + 44, r.y + r.height / 2, 34, UI_ICON_LIBRARY_BIG, 0x30);
        char name[80], host[140], line[160];
        fit_utf8(name, sizeof(name), s_cats[index].name, 48);
        ui_text_box(fb, (EpdRect){r.x + 84, r.y + 10, 400, big_len(big, 44)}, 26, name, EPD_DRAW_ALIGN_LEFT, false);
        if (!opds_url_host(s_cats[index].url, host, sizeof(host))) snprintf(host, sizeof(host), "%s", s_cats[index].url);
        snprintf(line, sizeof(line), "%s%s", host, s_cats[index].user[0] ? " · có tài khoản" : "");
        fit_utf8(name, sizeof(name), line, 56);
        ui_text_box(fb, (EpdRect){r.x + 84, r.y + big_len(big, 58), 400, big_len(big, 32)}, 18, name, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){r.x + 492, r.y + (r.height - 44) / 2, 104, 44}, 22, "Sửa", EPD_DRAW_ALIGN_CENTER, false);
    }
    if (pages > 1) {
        char label[32]; snprintf(label, sizeof(label), "%d/%d", s_list_page + 1, pages);
        ui_pager_draw_at(fb, label, s_list_page, pages, false, -1, PAGER_TOP);
    }
    ui_draw_button(fb, BTN_CENTER, "Thêm thư viện", false);
}

static void render_form(uint8_t *fb) {
    header(fb, s_form_login ? "Đăng nhập" : s_form_index < 0 ? "Thêm thư viện" : "Sửa thư viện", NULL);
    field_t fields[4]; int n = 0;
    if (s_form_login) { fields[n++] = F_USER; fields[n++] = F_PASS; }
    else { fields[n++] = F_NAME; fields[n++] = F_URL; fields[n++] = F_USER; fields[n++] = F_PASS; }
    if (s_form_login) {
        char t[120]; snprintf(t, sizeof(t), "%s cần tài khoản", s_form.name);
        ui_text_box(fb, (EpdRect){36, 166, 612, 34}, 20, t, EPD_DRAW_ALIGN_LEFT, false);
    }
    for (int i = 0; i < n; ++i) {
        EpdRect r = form_field_rect(i);
        const bool big = ui_big_text_active();
        card(fb, r);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 8, 400, big_len(big, 32)}, 19, field_label(fields[i]), EPD_DRAW_ALIGN_LEFT, false);
        const char *value = form_field(fields[i]);
        char shown[96];
        if (fields[i] == F_PASS && value[0]) { size_t k = strlen(value); if (k > 16) k = 16; memset(shown, '*', k); shown[k] = 0; }
        else fit_utf8(shown, sizeof(shown), value[0] ? value : !s_form_login && (fields[i] == F_USER || fields[i] == F_PASS) ? "(không bắt buộc)" : "(chưa nhập)", 56);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + big_len(big, 44), 540, big_len(big, 44)}, 24, shown, EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, r.x + r.width - 30, r.y + r.height / 2, 22, UI_ICON_CHEVRON_RIGHT, 0x30);
    }
    const bool bigf = ui_big_text_active();
    int y = form_field_rect(n - 1).y + form_field_rect(n - 1).height + 24;
    wrap_text(fb, (EpdRect){36, y, 612, 120}, 20,
              s_form_msg[0] ? s_form_msg : "Tài khoản chỉ dùng cho địa chỉ https://, lưu trong máy và không gửi đi nơi khác.", 3);
    if (!s_form_login && s_form_index < 0) ui_text_box(fb, (EpdRect){36, y + (bigf ? 122 : 96), 612, bigf ? 40 : 32}, 18, "Ví dụ Calibre: https://<máy>:8080/opds", EPD_DRAW_ALIGN_LEFT, false);
    if (s_form_index >= 0 && !s_form_login) {
        ui_draw_button(fb, (EpdRect){36, 976, 188, 84}, "Lưu", false);
        ui_draw_button(fb, (EpdRect){248, 976, 188, 84}, s_delete_confirm ? "Xóa thật?" : "Xóa", s_delete_confirm);
        ui_draw_button(fb, (EpdRect){460, 976, 188, 84}, "Hủy", false);
    } else {
        ui_draw_button(fb, BTN_LEFT, s_form_login ? "Đăng nhập" : "Lưu", false);
        ui_draw_button(fb, BTN_RIGHT, "Hủy", false);
    }
}

static void render_edit(uint8_t *fb) {
    header(fb, field_label(s_edit_field), "Xong");
    ui_text(fb, 36, 202, 22, s_edit_field == F_SEARCH ? "Từ khóa (gõ Telex được)" : field_label(s_edit_field), EPD_DRAW_ALIGN_LEFT, false);
    ui_text_input_draw(fb, &s_edit, FIELD_RECT, 29, s_edit_field == F_PASS, NULL);
    const char *hint = s_edit_field == F_URL ? "Ví dụ: https://khosach.mnd.vn/api/opds" :
                       s_edit_field == F_PASS ? "Mật khẩu được che; chỉ gửi qua https://" :
                       s_edit_field == F_USER ? "Bàn phím không dấu cho tên đăng nhập" : "Phím góc phải dưới bật/tắt Telex";
    ui_text_box(fb, (EpdRect){36, 352, 612, 40}, 20, hint, EPD_DRAW_ALIGN_LEFT, false);
    ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
}

static const opds_feed_t *feed(void) { return s_have_feed ? opds_client_feed() : NULL; }
static void entry_meta(const opds_entry_t *e, char *out, size_t cap) {
    char size[24]; opds_format_size(e->acq_length, size, sizeof(size));
    const char *kind = e->acq_type == OPDS_ACQ_EPUB ? "EPUB" : e->acq_type == OPDS_ACQ_TXT ? "TXT" : e->nav[0] ? "Danh mục" : "";
    char author[64]; fit_utf8(author, sizeof(author), e->author, 40);
    snprintf(out, cap, "%s%s%s%s%s", author, author[0] && kind[0] ? " · " : "", kind, size[0] ? " · " : "", size);
}
static void draw_progress(uint8_t *fb) {
    opds_status_t st; opds_client_status(&st);
    ui_fill_rect_fast(PROGRESS_RECT, UI_GRAY_WHITE, fb);
    unsigned percent = st.total ? (unsigned)((uint64_t)st.received * 100u / st.total) : 0;
    if (percent > 100) percent = 100;
    EpdRect bar = {60, 872, 564, 24};
    epd_draw_rect(bar, 0, fb);
    int filled = st.total ? (int)((uint64_t)(bar.width - 4) * percent / 100u) : 0;
    if (filled) epd_fill_rect((EpdRect){bar.x + 2, bar.y + 2, filled, bar.height - 4}, 0, fb);
    char got[24], all[24], line[80];
    opds_format_size(st.received ? st.received : 1, got, sizeof(got));
    opds_format_size(st.total, all, sizeof(all));
    if (st.total) snprintf(line, sizeof(line), "%u%% · %s / %s", percent, st.received ? got : "0 KB", all);
    else snprintf(line, sizeof(line), "Đã tải %s", st.received ? got : "0 KB");
    const bool keep = ui_big_text_suspend();   /* wave 17: this line is also repainted from the tick, outside the big scope */
    ui_text_box(fb, (EpdRect){36, 906, 612, 40}, 21, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_big_text_end(keep);
    s_painted_percent = st.total ? percent : st.received / 65536u;
}

static void render_feed(uint8_t *fb) {
    const opds_feed_t *f = feed();
    bool search = f && f->search[0] && !s_busy;
    header(fb, f && f->title[0] ? f->title : s_cat >= 0 ? s_cats[s_cat].name : "", s_busy ? "Hủy" : search ? "Tìm" : NULL);
    const char *status = s_busy ? "Đang tải danh mục…" : s_msg;
    if (status[0]) ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, status, EPD_DRAW_ALIGN_CENTER, false);
    if (!f) {
        if (!s_busy) ui_draw_button(fb, BTN_CENTER, "Thử lại", false);
        return;
    }
    int count = (int)f->count, pages = (count + FEED_ROWS - 1) / FEED_ROWS;
    if (s_feed_page >= pages) s_feed_page = pages ? pages - 1 : 0;
    if (!count) ui_text_vc(fb, 342, 430, 24, "Trang này không có mục nào", EPD_DRAW_ALIGN_CENTER, false);
    for (int i = 0; i < FEED_ROWS; ++i) {
        int index = s_feed_page * FEED_ROWS + i;
        if (index >= count) break;
        const opds_entry_t *e = &f->entries[index];
        EpdRect r = feed_row(i);
        const bool big = ui_big_text_active();
        card(fb, r);
        char title[120], meta[140];
        fit_utf8(title, sizeof(title), e->title[0] ? e->title : "(không tên)", 72);
        ui_text_box(fb, (EpdRect){r.x + 22, r.y + 8, 540, big_len(big, 42)}, 23, title, EPD_DRAW_ALIGN_LEFT, false);
        entry_meta(e, meta, sizeof(meta));
        ui_text_box(fb, (EpdRect){r.x + 22, r.y + big_len(big, 54), 540, big_len(big, 32)}, 18, meta, EPD_DRAW_ALIGN_LEFT, false);
        ui_draw_icon(fb, r.x + r.width - 28, r.y + r.height / 2, 22, e->acq[0] ? UI_ICON_DOWNLOAD : UI_ICON_CHEVRON_RIGHT, 0x30);
    }
    if (pages > 1) {
        char label[64]; snprintf(label, sizeof(label), "%d/%d · %d mục%s", s_feed_page + 1, pages, count, f->skipped ? "+" : "");
        ui_pager_draw_at(fb, label, s_feed_page, pages, false, -1, PAGER_TOP);
    }
    if (f->prev[0]) ui_draw_button(fb, BTN_LEFT, "Trang trước", false);
    if (f->next[0]) ui_draw_button(fb, BTN_RIGHT, "Trang sau", false);
}

static void render_detail(uint8_t *fb) {
    header(fb, "Chi tiết sách", NULL);
    const bool big = ui_big_text_active();   /* wave 17: 2 title lines + 9 summary lines + 2 message lines fit the same page */
    wrap_text(fb, (EpdRect){36, 180, 612, 140}, 30, s_detail.title[0] ? s_detail.title : "(không tên)", big ? 2 : 3);
    char meta[160]; entry_meta(&s_detail, meta, sizeof(meta));
    ui_text_box(fb, (EpdRect){36, big ? 304 : 322, 612, big ? 50 : 38}, 22, meta, EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_separator(fb, 372, 36, 612, 0x90);
    wrap_text(fb, (EpdRect){36, 388, 612, 420}, 22, s_detail.summary[0] ? s_detail.summary : "Không có tóm tắt.", big ? 9 : 12);
    if (s_msg[0] && s_dl != D_RUN) wrap_text(fb, (EpdRect){36, 862, 612, 100}, 21, s_msg, big ? 2 : 3);
    if (s_dl == D_RUN) { draw_progress(fb); ui_draw_button(fb, BTN_CENTER, "Hủy", false); }
    else if (s_dl == D_DONE) { ui_draw_button(fb, BTN_LEFT, "Đọc ngay", false); ui_draw_button(fb, BTN_RIGHT, "Quay lại", false); }
    else ui_draw_button(fb, BTN_CENTER, s_dl == D_FAIL ? "Thử lại" : "Tải về", false);
}

static bool big_scope(void) { return s_view == V_LIST || s_view == V_FEED || s_view == V_FORM || s_view == V_DETAIL; }
static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    const bool prev = big_scope() ? ui_big_text_begin() : ui_big_text_suspend();
    if (s_view == V_LIST) render_list(fb);
    else if (s_view == V_FORM) render_form(fb);
    else if (s_view == V_EDIT) render_edit(fb);
    else if (s_view == V_FEED) render_feed(fb);
    else render_detail(fb);
    ui_big_text_end(prev);
}

/* ---------- actions ---------- */
static void open_form(int index, bool login) {
    s_form_index = index; s_form_login = login; s_delete_confirm = false; s_form_msg[0] = 0;
    if (index >= 0) s_form = s_cats[index];
    else { opds_catalog_wipe(&s_form); }
    s_form_return = s_view;
    s_view = V_FORM;
}
static void open_editor(field_t field) {
    s_edit_return = s_view; s_edit_field = field;
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    if (field == F_SEARCH) snprintf(s_edit_buf, sizeof(s_search), "%s", s_search);
    else snprintf(s_edit_buf, form_cap(field), "%s", form_field(field));
    ui_text_edit_init(&s_edit, s_edit_buf, field == F_SEARCH ? sizeof(s_search) : form_cap(field));
    ui_keyboard_begin(&s_edit, field == F_URL || field == F_USER || field == F_PASS);  /* Telex off for URL/user/password */
    s_view = V_EDIT;
}
static void close_editor(bool commit) {
    if (ui_keyboard_pending() && commit) return;
    ui_keyboard_end();
    s_view = s_edit_return;
    if (commit) {
        opds_trim(s_edit_buf);
        if (s_edit_field == F_SEARCH) {
            const opds_feed_t *f = feed();
            snprintf(s_search, sizeof(s_search), "%.*s", (int)sizeof(s_search) - 1, s_edit_buf);
            if (s_search[0] && f && f->search[0] && opds_url_resolve(s_cur_url, f->search, s_req_url, sizeof(s_req_url))) {
                s_req_template = f->search_template; s_req = REQ_SEARCH; s_nav = NAV_PUSH;
                issue();
            }
        } else {
            snprintf(form_field(s_edit_field), form_cap(s_edit_field), "%s", s_edit_buf);
            s_form_msg[0] = 0;
        }
    }
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
}
static void form_save(void) {
    opds_trim(s_form.name); opds_trim(s_form.url); opds_trim(s_form.user);
    const char *bad = opds_form_check(s_form.name, s_form.url, s_form.user, s_form.pass, sizeof(s_form.url));
    if (bad) { snprintf(s_form_msg, sizeof(s_form_msg), "%s", bad); return; }
    if (s_form_login && !s_form.user[0]) { snprintf(s_form_msg, sizeof(s_form_msg), "%s", "Hãy nhập tên đăng nhập"); return; }
    unsigned count = s_cat_count;
    int index = s_form_index;
    if (index < 0) {
        if (count >= OPDS_CATALOG_MAX) { snprintf(s_form_msg, sizeof(s_form_msg), "Tối đa %d thư viện; hãy xóa bớt", OPDS_CATALOG_MAX); return; }
        index = (int)count++;
    }
    opds_catalog_t old = s_cats[index];
    s_cats[index] = s_form;
    if (opds_store_save(s_cats, count) != ESP_OK) {
        s_cats[index] = old; opds_catalog_wipe(&old);
        snprintf(s_form_msg, sizeof(s_form_msg), "%s", "Không lưu được vào bộ nhớ máy, hãy thử lại");
        return;
    }
    opds_catalog_wipe(&old);
    s_cat_count = count;
    bool login = s_form_login;
    opds_catalog_wipe(&s_form);
    s_view = s_form_return;
    if (login) issue();                       /* retry the request that needed the login */
    else { const bool prev = ui_big_text_begin(); s_list_page = index / LIST_ROWS; ui_big_text_end(prev); }   /* rows per page of the list view */
}
static void form_delete(void) {
    if (!s_delete_confirm) { s_delete_confirm = true; return; }
    int index = s_form_index;
    opds_catalog_t list[OPDS_CATALOG_MAX];
    unsigned n = 0;
    for (unsigned i = 0; i < s_cat_count; ++i) if ((int)i != index) list[n++] = s_cats[i];
    if (opds_store_save(list, n) != ESP_OK) {
        snprintf(s_form_msg, sizeof(s_form_msg), "%s", "Không xóa được, hãy thử lại");
        s_delete_confirm = false;
    } else {
        for (unsigned i = 0; i < s_cat_count; ++i) opds_catalog_wipe(&s_cats[i]);
        memcpy(s_cats, list, n * sizeof(list[0]));
        s_cat_count = n;
        opds_catalog_wipe(&s_form);
        s_view = V_LIST;
    }
    for (unsigned i = 0; i < OPDS_CATALOG_MAX; ++i) opds_catalog_wipe(&list[i]);
}

/// Back one level; returns false when the page itself should be left.
static bool go_back(void) {
    if (s_view == V_EDIT) { close_editor(false); return true; }
    if (s_view == V_FORM) { opds_catalog_wipe(&s_form); s_view = s_form_return; return true; }
    if (s_view == V_DETAIL) {
        if (s_dl == D_RUN) { cancel_job(); return true; }
        s_view = V_FEED; s_msg[0] = 0; return true;
    }
    if (s_view == V_FEED) {
        if (s_busy) { cancel_job(); return true; }
        if (s_back.count && opds_back_pop(&s_back, s_nav_url, sizeof(s_nav_url))) { open_feed(s_nav_url, NAV_BACK); return true; }
        s_view = V_LIST; s_msg[0] = 0; s_have_feed = false; return true;
    }
    return false;
}

static void open_entry(int index) {
    const opds_feed_t *f = feed();
    if (!f || index < 0 || index >= (int)f->count) return;
    const opds_entry_t *e = &f->entries[index];
    char url[OPDS_URL_MAX];
    if (e->acq[0] && e->acq_type != OPDS_ACQ_NONE) {
        if (!opds_url_resolve(s_cur_url, e->acq, s_detail_url, sizeof(s_detail_url))) { snprintf(s_msg, sizeof(s_msg), "%s", "Liên kết tải sách không hợp lệ"); return; }
        s_detail = *e; s_dl = D_NONE; s_msg[0] = 0; s_done_path[0] = 0;
        s_view = V_DETAIL;
    } else if (e->nav[0]) {
        if (opds_url_resolve(s_cur_url, e->nav, url, sizeof(url))) open_feed(url, NAV_PUSH);
        else snprintf(s_msg, sizeof(s_msg), "%s", "Liên kết danh mục không hợp lệ");
    } else snprintf(s_msg, sizeof(s_msg), "%s", "Mục này không có sách để tải (chỉ hỗ trợ EPUB và TXT)");
}

static app_redraw_t action_at(app_ctx_t *ctx, int x, int y) {
    if (y < 160 && x < 120) {
        if (go_back()) return APP_REDRAW_PAGE;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    bool header_action = y < 160 && x >= 510;
    if (s_view == V_LIST) {
        int pages = ((int)s_cat_count + LIST_ROWS - 1) / LIST_ROWS;
        int target = pages > 1 ? ui_pager_target(ui_pager_hit_at(x, y, PAGER_TOP), s_list_page, pages) : -1;
        if (target >= 0 && target != s_list_page) { s_list_page = target; return APP_REDRAW_PAGE; }
        if (ui_rect_hit(BTN_CENTER, x, y)) { open_form(-1, false); return APP_REDRAW_PAGE; }
        for (int i = 0; i < LIST_ROWS; ++i) {
            int index = s_list_page * LIST_ROWS + i;
            EpdRect r = list_row(i);
            if (index >= (int)s_cat_count || !ui_rect_hit(r, x, y)) continue;
            if (x >= r.x + 480) open_form(index, false);
            else open_catalog(index);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == V_FORM) {
        int n = s_form_login ? 2 : 4;
        for (int i = 0; i < n; ++i) if (ui_rect_hit(form_field_rect(i), x, y)) {
            open_editor(s_form_login ? (field_t)(F_USER + i) : (field_t)i); return APP_REDRAW_PAGE;
        }
        if (s_form_index >= 0 && !s_form_login) {
            if (ui_rect_hit((EpdRect){36, 976, 188, 84}, x, y)) { form_save(); return APP_REDRAW_PAGE; }
            if (ui_rect_hit((EpdRect){248, 976, 188, 84}, x, y)) { form_delete(); return APP_REDRAW_PAGE; }
            if (ui_rect_hit((EpdRect){460, 976, 188, 84}, x, y)) { go_back(); return APP_REDRAW_PAGE; }
        } else {
            if (ui_rect_hit(BTN_LEFT, x, y)) { form_save(); return APP_REDRAW_PAGE; }
            if (ui_rect_hit(BTN_RIGHT, x, y)) { go_back(); return APP_REDRAW_PAGE; }
        }
        if (s_delete_confirm) { s_delete_confirm = false; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (s_view == V_FEED) {
        const opds_feed_t *f = feed();
        if (header_action) {
            if (s_busy) { cancel_job(); return APP_REDRAW_PAGE; }
            if (f && f->search[0]) { open_editor(F_SEARCH); return APP_REDRAW_PAGE; }
            return APP_REDRAW_NONE;
        }
        if (s_busy) return APP_REDRAW_NONE;
        if (!f) { if (ui_rect_hit(BTN_CENTER, x, y)) { issue(); return APP_REDRAW_PAGE; } return APP_REDRAW_NONE; }
        int count = (int)f->count, pages = (count + FEED_ROWS - 1) / FEED_ROWS;
        int target = pages > 1 ? ui_pager_target(ui_pager_hit_at(x, y, PAGER_TOP), s_feed_page, pages) : -1;
        if (target >= 0 && target != s_feed_page) { s_feed_page = target; return APP_REDRAW_PAGE; }
        char url[OPDS_URL_MAX];
        if (f->prev[0] && ui_rect_hit(BTN_LEFT, x, y) && opds_url_resolve(s_cur_url, f->prev, url, sizeof(url))) { open_feed(url, NAV_REPLACE); return APP_REDRAW_PAGE; }
        if (f->next[0] && ui_rect_hit(BTN_RIGHT, x, y) && opds_url_resolve(s_cur_url, f->next, url, sizeof(url))) { open_feed(url, NAV_REPLACE); return APP_REDRAW_PAGE; }
        for (int i = 0; i < FEED_ROWS; ++i) {
            int index = s_feed_page * FEED_ROWS + i;
            if (index < count && ui_rect_hit(feed_row(i), x, y)) { open_entry(index); return APP_REDRAW_PAGE; }
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == V_DETAIL) {
        if (s_dl == D_RUN) { if (ui_rect_hit(BTN_CENTER, x, y)) { cancel_job(); return APP_REDRAW_PAGE; } return APP_REDRAW_NONE; }
        if (s_dl == D_DONE) {
            if (ui_rect_hit(BTN_LEFT, x, y) && s_done_path[0]) {
                app_book_request_open(s_done_path);
                ctx->request_app = &app_book;
                return APP_REDRAW_NONE;
            }
            if (ui_rect_hit(BTN_RIGHT, x, y)) { go_back(); return APP_REDRAW_PAGE; }
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit(BTN_CENTER, x, y)) { s_req = REQ_DOWNLOAD; issue(); return APP_REDRAW_PAGE; }
    }
    return APP_REDRAW_NONE;
}

/* ---------- keyboard (same partial-update pattern as the file rename editor) ---------- */
static app_redraw_t edit_paint(app_ctx_t *ctx, bool field) {
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, UI_SYSTEM_KEYBOARD_TOP, FIELD_RECT, 29, s_edit_field == F_PASS, NULL, field);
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
    if (ui_text_input_tap(&s_edit, FIELD_RECT, 29, s_edit_field == F_PASS, NULL, x, y)) return edit_paint(ctx, true);
    if (y < UI_SYSTEM_KEYBOARD_TOP) return feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms);
    if (result == UI_KEYBOARD_DONE) { close_editor(true); if (s_view != V_EDIT) return APP_REDRAW_PAGE; result = UI_KEYBOARD_CHANGED; }
    return result == UI_KEYBOARD_CHANGED || feedback ? edit_paint(ctx, false) : APP_REDRAW_NONE;
}

static bool opds_present(app_ctx_t *ctx, app_redraw_t redraw) {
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
static EpdRect opds_area(app_ctx_t *ctx) { (void)ctx; return s_area; }

/* ---------- client status polling (UI thread) ---------- */
static app_redraw_t opds_tick(app_ctx_t *ctx) {
    if (s_view == V_EDIT && !ctx->consumed) {
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0, ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED ||
            ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return edit_paint(ctx, false);
    }
    opds_status_t st; opds_client_status(&st);
    if (st.revision == s_seen_rev) return APP_REDRAW_NONE;
    s_seen_rev = st.revision;
    if (st.phase == OPDS_IDLE || !s_busy) return APP_REDRAW_NONE;
    if (st.phase == OPDS_BUSY) {
        if (st.job != OPDS_JOB_DOWNLOAD || s_view != V_DETAIL) return APP_REDRAW_NONE;
        unsigned percent = st.total ? (unsigned)((uint64_t)st.received * 100u / st.total) : st.received / 65536u;
        if (percent == s_painted_percent) return APP_REDRAW_NONE;
        draw_progress(ctx->fb);                 /* only the bar and its label */
        s_area = PROGRESS_RECT;
        return APP_REDRAW_AREA;
    }
    s_busy = false;
    snprintf(s_msg, sizeof(s_msg), "%s", st.message);
    if (st.job == OPDS_JOB_DOWNLOAD) {
        if (st.phase == OPDS_DONE && st.path[0]) {
            snprintf(s_done_path, sizeof(s_done_path), "%s", st.path);
            if (book_library_include(s_done_path) != ESP_OK) snprintf(s_msg, sizeof(s_msg), "%s", "Đã tải xong; mở tab Tệp để thêm vào kệ sách");
            book_store_notify_changed();
            s_dl = D_DONE;
        } else s_dl = st.phase == OPDS_CANCELLED ? D_NONE : D_FAIL;
    } else if (st.phase == OPDS_DONE) {
        bool had = s_have_feed;
        opds_client_take_feed();
        if (s_nav == NAV_PUSH && had && s_cur_url[0]) opds_back_push(&s_back, s_cur_url);
        snprintf(s_cur_url, sizeof(s_cur_url), "%s", st.url);
        s_have_feed = true; s_feed_page = 0; s_msg[0] = 0;
    } else if (s_nav == NAV_BACK) opds_back_push(&s_back, s_nav_url);     /* failed back: keep the page in the stack */
    if (st.phase == OPDS_NEED_AUTH && s_cat >= 0) {
        opds_client_ack();
        open_form(s_cat, true);
        snprintf(s_form_msg, sizeof(s_form_msg), "%s", st.message);
        if (s_req == REQ_DOWNLOAD) s_dl = D_NONE;
        return APP_REDRAW_PAGE;
    }
    opds_client_ack();
    return APP_REDRAW_PAGE;
}

static app_redraw_t opds_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (s_view == V_EDIT) return edit_gesture(ctx, ev);
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    const bool prev = big_scope() ? ui_big_text_begin() : ui_big_text_suspend();
    app_redraw_t r = action_at(ctx, ev->x0, ev->y0);
    ui_big_text_end(prev);
    return r;
}
static app_redraw_t opds_key(app_ctx_t *ctx, int key) {
    if (key != UI_KEY_1) return APP_REDRAW_NONE;
    if (go_back()) return APP_REDRAW_PAGE;
    ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static bool opds_edge_back(app_ctx_t *ctx) { (void)ctx; return true; }
static bool opds_back_swipe_area(app_ctx_t *ctx, const ui_gesture_event_t *ev) { (void)ctx; return s_view != V_EDIT || ev->y0 < UI_SYSTEM_KEYBOARD_TOP; }

static void wipe_all(void) {
    for (unsigned i = 0; i < OPDS_CATALOG_MAX; ++i) opds_catalog_wipe(&s_cats[i]);
    opds_catalog_wipe(&s_form);
    memset(s_edit_buf, 0, sizeof(s_edit_buf));
    s_cat_count = 0;
}
static void opds_enter(app_ctx_t *ctx) {
    (void)ctx;
    s_cat_count = opds_store_load(s_cats);
    s_view = V_LIST; s_list_page = 0; s_cat = -1; s_busy = s_have_feed = false; s_msg[0] = 0; s_dl = D_NONE;
    opds_back_clear(&s_back);
    opds_status_t st; opds_client_status(&st); s_seen_rev = st.revision;
}
static void opds_stop(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
    cancel_job();
    opds_client_ack();
    s_busy = false;
    if (s_dl == D_RUN) s_dl = D_NONE;
}
static void opds_exit(app_ctx_t *ctx) { opds_stop(ctx); wipe_all(); s_view = V_LIST; }
static void opds_before_lock(app_ctx_t *ctx) {
    opds_stop(ctx);
    if (s_view == V_EDIT) s_view = s_edit_return;
}

const app_desc_t app_opds = {
    .title = "Thư viện trực tuyến",
    .detail = "Duyệt và tải sách từ thư viện OPDS",
    .enter_full = true,
    .binary_ui = false,
    .edge_back_enabled = opds_edge_back,
    .back_swipe_area = opds_back_swipe_area,
    .on_enter = opds_enter,
    .on_exit = opds_exit,
    .on_media_lost = opds_stop,
    .on_before_lock = opds_before_lock,
    .render = render,
    .present = opds_present,
    .area_hint = opds_area,
    .on_tick = opds_tick,
    .on_gesture = opds_gesture,
    .on_key = opds_key,
};
