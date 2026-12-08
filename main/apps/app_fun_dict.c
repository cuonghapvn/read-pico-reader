/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 20: dictionary pages (own code).
 *  - "Tra từ" view of the Ghi chú tile (header action "Tra từ"): type any word with the Telex editor, read the entry (shared
 *    result view main/apps/dict_ui.c), save it as a note. Also the entry the reader sheet uses for the same result.
 *  - app_dict_settings: Cài đặt › Kết nối & thời gian › "Từ điển": the dictionaries installed on the TF card (info.txt written by
 *    tools/dict_build.py), their size, date and entry count, and where to copy them.
 */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "app.h"
#include "dict.h"
#include "dict_ui.h"
#include "fun_ui.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"

#define BODY ((EpdRect){36, 250, 612, 0})
#define FIELD ((EpdRect){36, 172, 612, 64})

/* ---------- "Tra từ" view ---------- */
static void commit(const char *text) { dv_set_book(NULL); dv_lookup(text); }
static void open_editor(void) { fun_edit_open("Tra từ", "Gõ Telex được; từ ghép gõ cách nhau bằng dấu cách", 63, commit); }
static void enter(void) { dv_release(); }
static void leave(void) { dv_release(); }
static void render(uint8_t *fb) {
    fun_header(fb, "Tra từ", "Gõ từ");
    fun_card(fb, FIELD);
    const char *w = dv_word();
    ui_text_box(fb, (EpdRect){FIELD.x + 20, FIELD.y + 6, FIELD.width - 40, FIELD.height - 12}, 28, w[0] ? w : "Chạm vào đây để gõ từ cần tra", EPD_DRAW_ALIGN_LEFT, false);
    dv_draw(fb, BODY, "Gõ từ khác");
}
static app_redraw_t tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    (void)ctx;
    if (long_press) return APP_REDRAW_NONE;
    if (fun_header_action_hit(x, y) || ui_rect_hit(FIELD, x, y)) { open_editor(); return APP_REDRAW_PAGE; }
    dv_act_t a = dv_tap(x, y, BODY);
    if (a == DV_RIGHT) { open_editor(); return APP_REDRAW_PAGE; }
    return a == DV_REDRAW ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
static app_redraw_t swipe(app_ctx_t *ctx, int dir) {
    (void)ctx;
    return (dir == 2 || dir == 3) && dv_swipe(dir) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
const fun_view_t fun_dict_view = {"Tra từ", enter, leave, render, tap, NULL, NULL, swipe};

/* ---------- settings page ---------- */
#define MAX_DICTS 4
typedef struct {
    char id[40], name[96], date[24];
    unsigned long entries;
    long long bytes;
    bool ok;
} dict_card_t;
static dict_card_t s_cards[MAX_DICTS];
static int s_ncards;

static void info_value(const char *text, const char *key, char *out, size_t cap) {
    size_t kl = strlen(key);
    out[0] = 0;
    for (const char *p = text; *p;) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n > kl && !strncmp(p, key, kl) && p[kl] == '=') {
            n -= kl + 1;
            if (n >= cap) n = cap - 1;
            memcpy(out, p + kl + 1, n); out[n] = 0;
            return;
        }
        if (!e) break;
        p = e + 1;
    }
}
static long long file_bytes(const char *dir, const char *name) {
    char path[160];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return stat(path, &st) == 0 ? (long long)st.st_size : 0;
}
static void scan(void) {
    s_ncards = 0;
    DIR *d = opendir(DICT_ROOT);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && s_ncards < MAX_DICTS) {
        if (e->d_name[0] == '.' || strlen(e->d_name) > 32) continue;
        dict_card_t *c = &s_cards[s_ncards];
        memset(c, 0, sizeof(*c));
        char dir[96], path[160], text[600], num[24];
        snprintf(c->id, sizeof(c->id), "%.39s", e->d_name);
        snprintf(dir, sizeof(dir), "%s/%.40s", DICT_ROOT, e->d_name);
        dict_t *dt = NULL;
        if (dict_open(dir, &dt) == DICT_OK) { c->ok = true; dict_close(dt); } else if (!file_bytes(dir, "dict.idx")) continue;   /* not a dictionary folder */
        snprintf(path, sizeof(path), "%s/info.txt", dir);
        FILE *f = fopen(path, "rb");
        if (f) {
            size_t n = fread(text, 1, sizeof(text) - 1, f); text[n] = 0; fclose(f);
            info_value(text, "name", c->name, sizeof(c->name));
            info_value(text, "date", c->date, sizeof(c->date));
            info_value(text, "entries", num, sizeof(num));
            c->entries = strtoul(num, NULL, 10);
        }
        if (!c->name[0]) memcpy(c->name, c->id, strlen(c->id) + 1);
        c->bytes = file_bytes(dir, "dict.idx") + file_bytes(dir, "dict.dat");
        ++s_ncards;
    }
    closedir(d);
}
static void settings_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){120, 79, 444, 66}, 32, "Từ điển", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_separator(fb, 157, 36, 612, 0x90);
    char line[260];
    if (!s_ncards) {
        ui_text_box(fb, (EpdRect){36, 200, 612, 44}, 26, "Chưa có từ điển trên thẻ nhớ", EPD_DRAW_ALIGN_CENTER, false);
    }
    for (int i = 0; i < s_ncards; ++i) {
        const dict_card_t *c = &s_cards[i];
        EpdRect r = {36, 190 + i * 134, 612, 122};
        ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE); ui_draw_control_frame(fb, r, 22, 0x70);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 8, r.width - 48, 40}, 26, c->name, EPD_DRAW_ALIGN_LEFT, false);
        snprintf(line, sizeof(line), "%s%lu mục · %.1f MB%s%s", c->ok ? "" : "HỎNG · ", c->entries, (double)c->bytes / 1048576.0, c->date[0] ? " · " : "", c->date);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 52, r.width - 48, 32}, 20, line, EPD_DRAW_ALIGN_LEFT, false);
        snprintf(line, sizeof(line), "/.readpico/dict/%.39s/", c->id);
        ui_text_box(fb, (EpdRect){r.x + 24, r.y + 84, r.width - 48, 30}, 18, line, EPD_DRAW_ALIGN_LEFT, false);
    }
    const int y = 190 + (s_ncards ? s_ncards : 1) * 134 + 12;
    ui_text_box(fb, (EpdRect){36, y, 612, 32}, 22, "Cách thêm từ điển", EPD_DRAW_ALIGN_LEFT, false);
    static const char *const how[] = {
        "1. Trên máy Mac: python3 tools/dict_build.py",
        "    --id vi-vi --src vi-vi.tar.zst (Việt–Việt)",
        "    --id en-vi --src en-vi.tar.zst (Anh–Việt)",
        "2. Chép thư mục build/dict/vi-vi và en-vi vào thẻ TF,",
        "    đặt trong /.readpico/dict/ rồi gắn lại thẻ.",
        "3. Đang đọc: Thêm › Tra từ, hoặc Ghi chú › Tra từ.",
    };
    for (int i = 0; i < 6; ++i) ui_text_box(fb, (EpdRect){36, y + 38 + i * 32, 612, 30}, 19, how[i], EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, y + 38 + 6 * 32 + 10, 612, 30}, 18, "Dữ liệu: Wiktionary, CC BY-SA 4.0 / GFDL (không kèm trong máy)", EPD_DRAW_ALIGN_LEFT, false);
}
static app_redraw_t settings_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_TAP && ev->y0 < 160 && ev->x0 < 160) ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static app_redraw_t settings_key(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_1) ctx->request_return = true;
    return APP_REDRAW_NONE;
}
static bool settings_edge_back(app_ctx_t *ctx) { (void)ctx; return true; }
static void settings_enter(app_ctx_t *ctx) { (void)ctx; scan(); }

const app_desc_t app_dict_settings = {
    .title = "Từ điển",
    .detail = "Từ điển Việt–Việt, Anh–Việt trên thẻ nhớ",
    .enter_full = true,
    .binary_ui = false,
    .edge_back_enabled = settings_edge_back,
    .on_enter = settings_enter,
    .render = settings_render,
    .on_gesture = settings_gesture,
    .on_key = settings_key,
};
