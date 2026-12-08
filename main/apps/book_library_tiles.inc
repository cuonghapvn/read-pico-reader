/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 23: tile overview at the top level of the Kệ sách tab (included by app_book.c under KIIKO_VI_PROFILE,
 * after book_library_ui.inc). The overview is a flag over the normal SHELF view, like the library setup prompt: render,
 * gesture, key and tick check tiles_active() first. Counts and the picks come from the in-memory shelf index (s_shelf),
 * the week minutes from the wave 8 streak log (already in RAM), covers from the shared cover job queue (4 small slots,
 * own generation). Nothing here scans the card. Pure layout/pick code: library_tiles.c. Vietnamese text is written
 * directly like the other vi pages. Switch: NVS byte `vi_libtiles` (absent/0 = tiles, 1 = upstream landing).
 */
#include "kiiko_board_config.h"
#include "nvs.h"
#include "library_tiles.h"
#include "streak.h"
#include "streak_data.h"
#include "big_text.h"

#define big_len_px(on, n) big_len((on), (n))
#define TILES_PREF_KEY "vi_libtiles"
#define TILES_SLOTS (1 + LT_NEW_COVERS)

typedef struct {
    int cur, newi[LT_NEW_COVERS], newn, total, fav, folders;
    unsigned week;
    bool scanning;
} tiles_data_t;
typedef struct {
    char path[BOOK_STORE_PATH_MAX];
    uint8_t *pixels;
    unsigned w, h;
    bool fast, failed;
} tiles_cover_t;

static bool s_tiles_overview, s_tiles_pref_loaded, s_tiles_classic, s_tdata_valid;
static tiles_data_t s_tdata;
static tiles_cover_t s_tcov[TILES_SLOTS];
static lt_item_t *s_titems;
static int s_titems_cap;
static unsigned s_tgen;
static int64_t s_tiles_next_ms;

static int shelf_category_available(void);
static app_redraw_t queue_shelf_open(const char *path);
static bool shelf_order_apply(app_ctx_t *ctx, int mode, bool desc);
static void sort_shelf(app_ctx_t *ctx);

static bool tiles_pref_on(void) {
    if (!s_tiles_pref_loaded) {
        nvs_handle_t h;
        uint8_t v = 0;
        if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
            if (nvs_get_u8(h, TILES_PREF_KEY, &v) != ESP_OK) v = 0;
            nvs_close(h);
        }
        s_tiles_classic = v == 1;
        s_tiles_pref_loaded = true;
    }
    return !s_tiles_classic;
}
bool app_book_library_tiles_get(void) { return tiles_pref_on(); }
bool app_book_library_tiles_set(bool on) {
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, TILES_PREF_KEY, on ? 0 : 1);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return false;
    s_tiles_classic = !on;
    s_tiles_pref_loaded = true;
    return true;
}

static bool tiles_active(void) {
    return s_tiles_overview && s_view == SHELF && !s_library_setup_pending && !s_rescan_prompt && !s_import_candidates &&
           !s_manage_books && !s_requested_open[0];
}
static void tiles_free_covers(void) {
    if (s_tgen) book_cover_jobs_cancel(s_tgen);
    s_tgen = 0;
    for (int i = 0; i < TILES_SLOTS; ++i) { free(s_tcov[i].pixels); memset(&s_tcov[i], 0, sizeof(s_tcov[i])); }
}
static void tiles_leave(void) {
    s_tiles_overview = false;
    tiles_free_covers();
}
static void tiles_enter(void) {
    s_tiles_overview = s_view == SHELF && tiles_pref_on();
    s_tdata_valid = false;
    s_tiles_next_ms = 0;
    tiles_free_covers();
}

static void tiles_collect(tiles_data_t *d) {
    memset(d, 0, sizeof(*d));
    d->cur = -1;
    d->scanning = s_scan_pending && !s_shelf_cache_valid;   /* a finished scan or a loaded index: the background re-check stays silent */
    if (s_count > s_titems_cap) {
        lt_item_t *next = heap_caps_realloc(s_titems, (size_t)s_count * sizeof(*next), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!next) return;
        s_titems = next;
        s_titems_cap = s_count;
    }
    for (int i = 0; i < s_count && s_titems; ++i) {
        const shelf_entry_t *e = &s_shelf[i];
        const bool live = !e->removed && !e->is_dir;
        s_titems[i] = (lt_item_t){live ? e->recent : 0, live ? e->added : 0};
        if (!live) continue;
        ++d->total;
        if (e->favorite) ++d->fav;
    }
    if (s_titems) {
        d->cur = lt_pick_current(s_titems, s_count);
        d->newn = lt_pick_new(s_titems, s_count, d->newi);
    }
    d->folders = shelf_category_available() - 2;
    if (d->folders < 0) d->folders = 0;
    const int32_t today = streak_data_today();
    if (today != INT32_MIN) {
        uint16_t minutes[7];
        bool future[7];
        streak_week(streak_data(), today, minutes, future);
        d->week = lt_week_minutes(minutes);
    }
}
static int tiles_slot_index(const tiles_data_t *d, int slot) {
    if (slot == 0) return d->cur;
    return slot - 1 < d->newn ? d->newi[slot - 1] : -1;
}
/* Keeps the slot paths in step with the picks; a changed path drops the old pixels. */
static void tiles_sync_slots(void) {
    for (int s = 0; s < TILES_SLOTS; ++s) {
        const int index = tiles_slot_index(&s_tdata, s);
        const char *want = index >= 0 && index < s_count ? s_shelf[index].path : "";
        if (!strcmp(s_tcov[s].path, want)) continue;
        free(s_tcov[s].pixels);
        memset(&s_tcov[s], 0, sizeof(s_tcov[s]));
        copy_text(s_tcov[s].path, sizeof(s_tcov[s].path), want);
    }
}
static bool tiles_load_slot(int slot) {
    tiles_cover_t *c = &s_tcov[slot];
    const int index = tiles_slot_index(&s_tdata, slot);
    if (index < 0 || index >= s_count || !pico_boot_asset_allowed(c->path)) { c->failed = true; return false; }
    book_cover_job_t request = {.list = true, .natural = true, .fast = app_settings_main_fast_refresh(),
#if KIIKO_BOARD_METALIO47
        .artwork_only = true,
#endif
        .contrast = app_settings_system_contrast(), .phase = 17};
    copy_text(request.path, sizeof(request.path), c->path);
    copy_text(request.title, sizeof(request.title), s_shelf[index].name);
    copy_text(request.author, sizeof(request.author), s_shelf[index].author);
    if (!s_tgen) s_tgen = book_cover_jobs_begin();
    if (!book_cover_jobs_submit(s_tgen, (unsigned)slot, &request)) {
        s_tgen = book_cover_jobs_begin();
        if (!book_cover_jobs_submit(s_tgen, (unsigned)slot, &request)) return false;
    }
    book_cover_result_t result = {0};
    const int state = book_cover_jobs_take(s_tgen, (unsigned)slot, &result);
    if (!state) return false;
    if (state < 0) { c->failed = true; return false; }
    free(c->pixels);
    c->pixels = result.pixels;
    c->w = result.width;
    c->h = result.height;
    c->fast = result.fast;
    return true;
}
/* Runs from on_tick while the overview is up: refresh the data when it changed (throttled), then load one cover per tick. */
static app_redraw_t tiles_tick(app_ctx_t *ctx) {
    bool changed = false;
    if (!s_tdata_valid || ctx->now_ms >= s_tiles_next_ms) {
        s_tiles_next_ms = ctx->now_ms + 500;
        tiles_data_t now;
        tiles_collect(&now);
        if (!s_tdata_valid || memcmp(&now, &s_tdata, sizeof(now))) { s_tdata = now; s_tdata_valid = true; changed = true; }
        tiles_sync_slots();
    }
    if (changed) return APP_REDRAW_PAGE;
    if (ctx->consumed || (ctx->touch && ctx->touch->touched)) return APP_REDRAW_NONE;
    for (int s = 0; s < TILES_SLOTS; ++s) {
        if (!s_tcov[s].path[0] || s_tcov[s].pixels || s_tcov[s].failed) continue;
        return tiles_load_slot(s) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
    }
    return APP_REDRAW_NONE;
}

static EpdRect tiles_r(lt_rect_t r) { return (EpdRect){r.x, r.y, r.w, r.h}; }
static void tiles_card(uint8_t *fb, lt_rect_t r) {
    const EpdRect box = tiles_r(r);
    ui_fill_round_rect(fb, box, 22, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, box, 22, 0x70);
}
static void tiles_cover(uint8_t *fb, int slot, lt_rect_t r, const char *name) {
    const EpdRect box = tiles_r(r);
    const tiles_cover_t *c = &s_tcov[slot];
    if (c->pixels && c->w && c->h) {
        const book_crop_t crop = book_cover_crop(c->w, c->h, (unsigned)box.width, (unsigned)box.height);
        for (int y = 0; y < box.height; ++y) {
            const unsigned sy = crop.y + (uint64_t)(unsigned)y * crop.height / (unsigned)box.height;
            for (int x = 0; x < box.width; ++x) {
                const unsigned sx = crop.x + (uint64_t)(unsigned)x * crop.width / (unsigned)box.width;
                const uint8_t g = c->fast ? ((c->pixels[sy * ((c->w + 7) / 8) + sx / 8] & (1u << (sx & 7))) ? 255 : 0)
                                          : ui_image_dither_gray(ui_contrast_gray(c->pixels[sy * c->w + sx]), box.x + x, box.y + y);
                epd_draw_pixel(box.x + x, box.y + y, g, fb);
            }
        }
    } else {
        ui_fill_rect_fast(box, UI_GRAY_LIGHT, fb);
        char title[80];
        copy_text(title, sizeof(title), name);
        char *dot = strrchr(title, '.');
        if (dot) *dot = 0;
        fit_text(title, 18, box.width - 12);
        ui_text_vc(fb, box.x + box.width / 2, box.y + box.height / 2, 18, title, EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_draw_round_rect(fb, box, 0, UI_GRAY_BLACK);
}
/* Heading + big value + small caption of a stat tile; the value shrinks to fit through ui_text_box. */
static void tiles_stat(uint8_t *fb, lt_rect_t r, ui_icon_t icon, const char *head, const char *value, int value_px, const char *caption, bool big) {
    tiles_card(fb, r);
    ui_draw_icon(fb, r.x + r.w - 34, r.y + 34, 32, icon, 0x30);
    ui_text_box(fb, (EpdRect){r.x + 18, r.y + 12, r.w - 76, big_len_px(big, 30)}, 22, head, EPD_DRAW_ALIGN_LEFT, false);
    const int vy = r.y + big_len_px(big, 46);
    ui_text_box(fb, (EpdRect){r.x + 18, vy, r.w - 36, big_len_px(big, value_px + 14)}, value_px, value, EPD_DRAW_ALIGN_LEFT, false);
    if (caption[0]) ui_text_box(fb, (EpdRect){r.x + 18, r.y + r.h - big_len_px(big, 36), r.w - 36, big_len_px(big, 28)}, 20, caption, EPD_DRAW_ALIGN_LEFT, false);
}

static int tiles_span_width(const char *s, size_t len, void *ctx) {
    char t[200];
    if (len > sizeof(t) - 1) len = sizeof(t) - 1;
    memcpy(t, s, len);
    t[len] = 0;
    return ui_text_fixed_width_px(*(const int *)ctx, t);
}
static void tiles_draw(uint8_t *fb) {
    const bool prev = ui_big_text_begin();
    const bool big = ui_big_text_active();
    lt_layout_t L;
    lt_layout(&L, big);
    if (!s_tdata_valid) { tiles_collect(&s_tdata); s_tdata_valid = true; tiles_sync_slots(); }
    ui_clear_page(fb);
    if (shelf_display_style() != 5) ui_root_background(fb);
    ui_nav_status(fb);
    const bool inner = ui_big_text_suspend();
    ui_text(fb, 36, 90, 52, "Kệ sách", EPD_DRAW_ALIGN_LEFT, false);
    ui_big_text_end(inner);
    const tiles_data_t *d = &s_tdata;
    char value[48];

    /* Đang đọc */
    tiles_card(fb, L.tile[LT_CONTINUE]);
    ui_text_box(fb, tiles_r(L.label), 22, "Đang đọc", EPD_DRAW_ALIGN_LEFT, false);
    if (d->cur >= 0 && d->cur < s_count) {
        const shelf_entry_t *e = &s_shelf[d->cur];
        tiles_cover(fb, 0, L.cover, e->name);
        char title[200];
        copy_text(title, sizeof(title), e->name);
        char *dot = strrchr(title, '.');
        if (dot) *dot = 0;
        text_span_t sp[2];
        const int px = 22;
        int n = 0;
        {
            size_t len = strlen(title);
            text_span_t tmp[3];
            int got = text_wrap(title, len, L.title.w, tiles_span_width, (void *)&px, tmp, 3);
            n = got > 2 ? 2 : got;
            for (int i = 0; i < n; ++i) sp[i] = tmp[i];
            for (int i = 0; i < n; ++i) {
                char line[200];
                size_t m = sp[i].end - sp[i].start;
                if (m >= sizeof(line) - 4) m = sizeof(line) - 4;
                memcpy(line, title + sp[i].start, m);
                line[m] = 0;
                if (got > 2 && i == n - 1) { fit_text(line, px, L.title.w - 20); strlcat(line, "…", sizeof(line)); }
                ui_text_box(fb, (EpdRect){L.title.x, L.title.y + i * L.title_line, L.title.w, L.title_line}, px, line, EPD_DRAW_ALIGN_CENTER, false);
            }
        }
        unsigned pct = e->has_progress ? e->pct : 0;
        if (pct > 100) pct = 100;
        snprintf(value, sizeof(value), "Đã đọc %u%%", pct);
        ui_text_box(fb, tiles_r(L.percent), 22, value, EPD_DRAW_ALIGN_CENTER, false);
        EpdRect track = tiles_r(L.bar);
        ui_fill_round_rect(fb, track, 3, 0xcc);
        track.width = L.bar.w * (int)pct / 100;
        if (track.width >= 6) ui_fill_round_rect(fb, track, 3, 0x30);
    } else {
        ui_draw_icon(fb, L.tile[LT_CONTINUE].x + L.tile[LT_CONTINUE].w / 2, L.cover.y + 70, 64, UI_ICON_BOOK_OPEN, 0x90);
        ui_text_box(fb, (EpdRect){L.title.x, L.cover.y + 120, L.title.w, L.title_line}, 22, "Chưa đọc sách nào", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){L.title.x, L.cover.y + 120 + L.title_line + 4, L.title.w, L.title_line}, 20,
                    d->scanning ? "Đang quét thư viện…" : "Chạm để mở kệ sách", EPD_DRAW_ALIGN_CENTER, false);
    }

    /* Tất cả sách / thời gian đọc tuần này */
    snprintf(value, sizeof(value), "%d", d->total);
    tiles_stat(fb, L.tile[LT_ALL], UI_ICON_LIBRARY_BIG, "Tất cả sách", value, 56, d->scanning ? "Đang quét…" : "quyển trên kệ", big);
    lt_format_minutes(value, sizeof(value), d->week);
    tiles_stat(fb, L.tile[LT_WEEK], UI_ICON_BOOK_OPEN, "Thời gian đọc tuần này", value, 38, "Chạm xem chuỗi đọc", big);

    /* Bộ sưu tập (sách yêu thích) / Thư mục */
    snprintf(value, sizeof(value), "%d yêu thích", d->fav);
    tiles_stat(fb, L.tile[LT_COLLECT], UI_ICON_BOOK_BOOKMARK, "Bộ sưu tập", value, 30, "", big);
    snprintf(value, sizeof(value), "%d thư mục", d->folders);
    tiles_stat(fb, L.tile[LT_FOLDERS], UI_ICON_FOLDER_OPEN, "Thư mục", value, 30, "", big);

    /* Sách mới thêm */
    tiles_card(fb, L.tile[LT_NEW]);
    ui_text_box(fb, tiles_r(L.new_label), 22, "Sách mới thêm", EPD_DRAW_ALIGN_LEFT, false);
    if (d->newn > 0) {
        for (int i = 0; i < d->newn && i < LT_NEW_COVERS; ++i)
            if (d->newi[i] < s_count) tiles_cover(fb, 1 + i, L.new_cover[i], s_shelf[d->newi[i]].name);
    } else {
        ui_text_box(fb, (EpdRect){L.tile[LT_NEW].x + 18, L.new_cover[0].y + 50, L.tile[LT_NEW].w - 36, 40}, 22,
                    d->scanning ? "Đang quét thư viện…" : "Chưa có sách mới", EPD_DRAW_ALIGN_CENTER, false);
    }

    /* Quét lại */
    {
        const EpdRect b = tiles_r(L.tile[LT_RESCAN]);
        ui_fill_round_rect(fb, b, 20, 0x20);
        ui_draw_icon(fb, b.x + b.width / 2 - 110, b.y + b.height / 2, 30, UI_ICON_REFRESH_CW, 0xff);
        ui_text_box(fb, (EpdRect){b.x + b.width / 2 - 80, b.y + 8, 200, b.height - 16}, 26, "Quét lại", EPD_DRAW_ALIGN_LEFT, true);
    }
    ui_nav_draw(fb, 1);
    ui_big_text_end(prev);
}

/* Taps on the overview; everything else (press, swipes, other tabs' touches) is ignored or goes to the tab bar. */
static app_redraw_t tiles_open_shelf(app_ctx_t *ctx, int filter, bool order_added, bool folder_menu) {
    s_tiles_overview = false;
    tiles_free_covers();
    s_filter = filter;
    s_category_selected = 0;
    s_category_menu = folder_menu;
    s_category_menu_page = 0;
    s_query[0] = s_message[0] = 0;
    if (order_added) (void)shelf_order_apply(ctx, 2, true);
    else sort_shelf(ctx);
    return APP_REDRAW_PAGE;
}
static app_redraw_t tiles_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    const int tab = ui_nav_hit(ev->x0, ev->y0);
    if (tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
    const bool prev = ui_big_text_begin();
    lt_layout_t L;
    lt_layout(&L, ui_big_text_active());
    ui_big_text_end(prev);
    switch (lt_hit(&L, ev->x0, ev->y0)) {
    case LT_CONTINUE:
        if (s_tdata.cur >= 0 && s_tdata.cur < s_count) {
#if KIIKO_BOARD_METALIO47
            (void)metalio_haptic_click();
#endif
            return queue_shelf_open(s_shelf[s_tdata.cur].path);
        }
        return tiles_open_shelf(ctx, 0, false, false);
    case LT_ALL: return tiles_open_shelf(ctx, 0, false, false);
    case LT_WEEK: {
        extern const app_desc_t app_fun;
        extern void app_fun_open_streak(int tab);
        app_fun_open_streak(0);
        ctx->request_app = &app_fun;
        return APP_REDRAW_NONE;
    }
    case LT_COLLECT: return tiles_open_shelf(ctx, 3, false, false);
    case LT_FOLDERS: return tiles_open_shelf(ctx, 0, false, true);
    case LT_NEW: return tiles_open_shelf(ctx, 0, true, false);
    case LT_RESCAN:
        library_scan_again(ctx);
        s_tdata_valid = false;
        return APP_REDRAW_PAGE;
    default: return APP_REDRAW_NONE;
    }
}
/* Tab bar tap on "Kệ sách" while the classic shelf is up (entered from a tile): back to the overview. */
static bool tiles_return_requested(app_ctx_t *ctx, int tab) {
    if (tab != 1 || s_view != SHELF || s_tiles_overview || !tiles_pref_on() || s_library_setup_pending || s_rescan_prompt ||
        s_import_candidates || s_manage_books || s_category_menu || s_sort_menu)
        return false;
    s_filter = 0;
    s_category_selected = 0;
    sort_shelf(ctx);
    tiles_enter();
    return true;
}
