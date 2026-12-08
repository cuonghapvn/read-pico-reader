/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7b: lock-screen "Ghi chú ghim", see lock_note.h. Wave 24: four decorative frames (lock_extra.h geometry),
 * drawn with primitives at any scale so the settings preview and the lock screen share one code path. */
#include "lock_note.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lock_extra.h"
#include "lock_plate_store.h"
#include "notes_store.h"
#include "notes_text.h"
#include "ui_kit.h"

#define MAX_LINES 40
#define GREY_SHADOW 0x50
#define GREY_FLAP 0xC0

/* canvas: base coordinates (684x1216) mapped to the framebuffer by origin + num/den */
typedef struct { uint8_t *fb; int ox, oy, num, den; } cv_t;
static int X(const cv_t *c, int v) { return c->ox + v * c->num / c->den; }
static int Y(const cv_t *c, int v) { return c->oy + v * c->num / c->den; }
static int Z(const cv_t *c, int v) { const int r = v * c->num / c->den; return r < 1 && v > 0 ? 1 : r; }
static EpdRect E(const cv_t *c, le_rect_t r) { return (EpdRect){X(c, r.x), Y(c, r.y), Z(c, r.w), Z(c, r.h)}; }
static void fr(const cv_t *c, int x, int y, int w, int h, uint8_t g) { ui_fill_rect_fast((EpdRect){X(c, x), Y(c, y), Z(c, w), Z(c, h)}, g, c->fb); }
static void box(const cv_t *c, le_rect_t r, int t, uint8_t g) {
    fr(c, r.x, r.y, r.w, t, g); fr(c, r.x, r.y + r.h - t, r.w, t, g);
    fr(c, r.x, r.y, t, r.h, g); fr(c, r.x + r.w - t, r.y, t, r.h, g);
}
static void ln(const cv_t *c, int x0, int y0, int x1, int y1, int t, uint8_t g) {
    const bool flat = abs(x1 - x0) >= abs(y1 - y0);
    for (int k = 0; k < Z(c, t); ++k) epd_draw_line(X(c, x0) + (flat ? 0 : k), Y(c, y0) + (flat ? k : 0), X(c, x1) + (flat ? 0 : k), Y(c, y1) + (flat ? k : 0), g, c->fb);
}
static void disc(const cv_t *c, int x, int y, int r, uint8_t g) { epd_fill_circle(X(c, x), Y(c, y), Z(c, r), g, c->fb); }
static void tri(const cv_t *c, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t g) {
    const int px[3] = {x0, x1, x2}, py[3] = {y0, y1, y2};
    int lo = INT_MAX, hi = INT_MIN;
    for (int i = 0; i < 3; ++i) { if (py[i] < lo) lo = py[i]; if (py[i] > hi) hi = py[i]; }
    for (int y = lo; y <= hi; ++y) {
        int xl = INT_MAX, xr = INT_MIN;
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            if (py[i] == py[j] || y < (py[i] < py[j] ? py[i] : py[j]) || y > (py[i] < py[j] ? py[j] : py[i])) continue;
            const int x = px[i] + (y - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
            if (x < xl) xl = x;
            if (x > xr) xr = x;
        }
        if (xl <= xr) fr(c, xl, y, xr - xl + 1, 1, g);
    }
}

static void deco(const cv_t *c, int frame, const le_note_geom_t *g) {
    const le_rect_t p = g->paper;
    fr(c, p.x, p.y, p.w, p.h, UI_GRAY_WHITE);
    switch (frame) {
    case 1:                                                   /* kẹp giấy */
        fr(c, g->deco[1].x, g->deco[1].y, g->deco[1].w, g->deco[1].h, GREY_SHADOW);
        fr(c, g->deco[2].x, g->deco[2].y, g->deco[2].w, g->deco[2].h, GREY_SHADOW);
        box(c, p, 3, UI_GRAY_BLACK);
        ui_draw_round_rect(c->fb, E(c, (le_rect_t){96, 56, 72, 190}), Z(c, 36), UI_GRAY_BLACK);
        ui_draw_round_rect(c->fb, E(c, (le_rect_t){97, 57, 70, 188}), Z(c, 35), UI_GRAY_BLACK);
        ui_draw_round_rect(c->fb, E(c, (le_rect_t){112, 92, 40, 108}), Z(c, 20), UI_GRAY_BLACK);
        ui_draw_round_rect(c->fb, E(c, (le_rect_t){113, 93, 38, 106}), Z(c, 19), UI_GRAY_BLACK);
        break;
    case 2:                                                   /* sổ lò xo */
        box(c, p, 3, UI_GRAY_BLACK);
        fr(c, g->deco[1].x, g->deco[1].y, 3, g->deco[1].h, GREY_SHADOW);
        for (int i = 0; i < 9; ++i) {
            const int x = p.x + (i + 1) * p.w / 10;
            disc(c, x, 118, 9, UI_GRAY_BLACK);
            disc(c, x, 118, 5, UI_GRAY_WHITE);
            ui_draw_round_rect(c->fb, E(c, (le_rect_t){x - 8, 64, 16, 70}), Z(c, 8), UI_GRAY_BLACK);
            ui_draw_round_rect(c->fb, E(c, (le_rect_t){x - 7, 65, 14, 68}), Z(c, 7), UI_GRAY_BLACK);
        }
        break;
    case 3:                                                   /* giấy nhớ */
        fr(c, g->deco[2].x, g->deco[2].y, g->deco[2].w, g->deco[2].h - 90, GREY_SHADOW);
        fr(c, g->deco[3].x, g->deco[3].y, g->deco[3].w - 90, g->deco[3].h, GREY_SHADOW);
        box(c, p, 3, UI_GRAY_BLACK);
        fr(c, g->deco[0].x + 3, g->deco[0].y + 3, g->deco[0].w - 6, g->deco[0].h - 3, 0xD8);
        fr(c, g->deco[0].x, g->deco[0].y + g->deco[0].h, g->deco[0].w, 3, UI_GRAY_BLACK);
        {
            const le_rect_t f = g->deco[1];                   /* cut the corner, then draw the folded flap */
            tri(c, f.x + f.w, f.y, f.x + f.w, f.y + f.h, f.x, f.y + f.h, UI_GRAY_WHITE);
            tri(c, f.x, f.y, f.x + f.w - 3, f.y + 3, f.x, f.y + f.h - 3, GREY_FLAP);
            ln(c, f.x + f.w - 2, f.y, f.x, f.y + f.h - 2, 3, UI_GRAY_BLACK);
            ln(c, f.x, f.y, f.x + f.w - 2, f.y, 3, UI_GRAY_BLACK);
            ln(c, f.x, f.y, f.x, f.y + f.h - 2, 3, UI_GRAY_BLACK);
        }
        break;
    default: {                                                /* vé xé */
        const int n = p.w / 24;
        const int top = p.y, bot = g->deco[1].y + 6;
        for (int i = 0; i < n; ++i) {
            const int x0 = p.x + i * 24, x1 = x0 + 24 > p.x + p.w ? p.x + p.w : x0 + 24;
            ln(c, x0, top + (i & 1) * 16, x1, top + (1 - (i & 1)) * 16, 3, UI_GRAY_BLACK);
            ln(c, x0, bot + (i & 1) * 16, x1, bot + (1 - (i & 1)) * 16, 3, UI_GRAY_BLACK);
        }
        const int ny = g->deco[2].y + g->deco[2].h / 2;        /* notches on both sides at the perforation */
        fr(c, p.x, top + 8, 3, ny - 22 - top - 8, UI_GRAY_BLACK);
        fr(c, p.x, ny + 22, 3, bot + 8 - ny - 22, UI_GRAY_BLACK);
        fr(c, p.x + p.w - 3, top + 8, 3, ny - 22 - top - 8, UI_GRAY_BLACK);
        fr(c, p.x + p.w - 3, ny + 22, 3, bot + 8 - ny - 22, UI_GRAY_BLACK);
        disc(c, p.x, ny, 22, UI_GRAY_BLACK); disc(c, p.x, ny, 19, UI_GRAY_WHITE);
        disc(c, p.x + p.w, ny, 22, UI_GRAY_BLACK); disc(c, p.x + p.w, ny, 19, UI_GRAY_WHITE);
        fr(c, p.x - 30, ny - 24, 30, 48, UI_GRAY_WHITE);       /* the half of the ring outside the sheet */
        fr(c, p.x + p.w, ny - 24, 30, 48, UI_GRAY_WHITE);
        for (int x = p.x + 40; x + 14 <= p.x + p.w - 40; x += 24) fr(c, x, ny - 1, 14, 3, UI_GRAY_BLACK);
    }
    }
}

static int width_px(const char *s, size_t len, void *ctx) {
    char b[300];
    if (len > sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len); b[len] = 0;
    return ui_text_fixed_width_px(*(const int *)ctx, b);
}
static void line_out(const cv_t *c, le_rect_t body, int y, int px, int pitch, const char *s, size_t len, bool more, enum EpdFontFlags align) {
    char b[300];
    if (len > sizeof(b) - 5) { len = sizeof(b) - 5; while (len && ((unsigned char)s[len] & 0xC0) == 0x80) --len; }
    memcpy(b, s, len); b[len] = 0;
    if (more) strcat(b, "…");
    ui_text_box(c->fb, (EpdRect){X(c, body.x), y, Z(c, body.w), pitch}, px, b, align, false);
}
static void text_at(const cv_t *c, le_rect_t r, int px, const char *s, enum EpdFontFlags al) {
    ui_text_box(c->fb, E(c, r), Z(c, px) < 12 ? 12 : Z(c, px), s, al, false);
}

/* `meta`/`chap` only for a quote; text = NULL draws the "nothing pinned" placeholder */
static void paint(cv_t *c, int frame, const char *head, const char *text, const char *meta, const char *chap) {
    le_note_geom_t g;
    le_note_geom(frame, &g);
    deco(c, frame, &g);
    text_at(c, g.head, 28, head, EPD_DRAW_ALIGN_CENTER);
    if (frame == 0 && !meta) text_at(c, (le_rect_t){g.foot.x, g.foot.y + 20, g.foot.w, 40}, 24, "· GHI CHÚ ·", EPD_DRAW_ALIGN_CENTER);
    if (!text) {
        const int cy = g.body.y + g.body.h / 2;
        text_at(c, (le_rect_t){g.body.x, cy - 60, g.body.w, 50}, 30, "Chưa ghim ghi chú nào", EPD_DRAW_ALIGN_CENTER);
        text_at(c, (le_rect_t){g.body.x, cy + 10, g.body.w, 36}, 22, "Mở Ghi chú, chọn một mục", EPD_DRAW_ALIGN_CENTER);
        text_at(c, (le_rect_t){g.body.x, cy + 48, g.body.w, 36}, 22, "rồi bấm «Ghim lên màn khóa»", EPD_DRAW_ALIGN_CENTER);
        return;
    }
    /* biggest size whose wrapped text fits the body; the smallest size cuts with an ellipsis */
    static const int SIZES[] = {46, 40, 34, 30, 26};
    text_span_t sp[MAX_LINES];
    int px = SIZES[4], n = 0, pitch = 0;
    bool more = false;
    const int bw = Z(c, g.body.w), bt = Y(c, g.body.y), bh = Z(c, g.body.h);
    for (unsigned s = 0; s < sizeof(SIZES) / sizeof(SIZES[0]); ++s) {
        px = Z(c, SIZES[s]);
        int eff = ui_text_effective_px(px);
        pitch = eff * 14 / 10;
        int fit = bh / pitch;
        if (fit > MAX_LINES) fit = MAX_LINES;
        n = text_wrap(text, strlen(text), bw, width_px, &eff, sp, MAX_LINES);
        more = n >= MAX_LINES;
        if (n <= fit && !more) break;
        if (s == sizeof(SIZES) / sizeof(SIZES[0]) - 1) { n = fit; more = true; }
    }
    pitch = ui_text_effective_px(px) * 14 / 10;
    int y = bt + (bh - n * pitch) / 2;                        /* short text sits in the middle of the body */
    if (y < bt) y = bt;
    const enum EpdFontFlags align = n <= 6 ? EPD_DRAW_ALIGN_CENTER : EPD_DRAW_ALIGN_LEFT;
    for (int i = 0; i < n; ++i)
        line_out(c, g.body, y + i * pitch, px, pitch, text + sp[i].start, sp[i].end - sp[i].start, more && i == n - 1, align);
    if (meta) {
        text_at(c, (le_rect_t){g.foot.x, g.foot.y, g.foot.w, 38}, 26, meta, EPD_DRAW_ALIGN_CENTER);
        if (chap && chap[0]) text_at(c, (le_rect_t){g.foot.x, g.foot.y + 44, g.foot.w, 32}, 22, chap, EPD_DRAW_ALIGN_CENTER);
    }
}

bool lock_note_draw(uint8_t *fb) {
    cv_t c = {fb, 0, 0, 1, 1};
    ui_fill_rect_fast((EpdRect){0, 0, 684, 1216}, UI_GRAY_WHITE, fb);
    const int frame = lock_plate_get()->note_frame;
    note_list_t l;
    note_list_init(&l, NOTES_KIND_NOTE);
    const bool ok = note_list_load(&l, NOTES_DIR, NOTE_PINNED_NAME) && l.count > 0;
    if (!ok) {
        paint(&c, frame, "Ghi chú ghim", NULL, NULL, NULL);
        note_list_free(&l);
        return true;
    }
    const note_item_t *it = l.items[0];
    const bool quote = it->title[0] != 0;
    char meta[200];
    snprintf(meta, sizeof(meta), "%s%s%s", it->author, it->author[0] ? " · " : "", it->title);
    paint(&c, frame, quote ? "Trích dẫn" : "Ghi chú", it->text, quote ? meta : NULL, quote ? it->chap : NULL);
    note_list_free(&l);
    return true;
}

void lock_note_preview(uint8_t *fb, int frame, int ox, int oy, int num, int den, const char *text) {
    cv_t c = {fb, ox, oy, num, den};
    paint(&c, frame, "Ghi chú", text, NULL, NULL);
}
