/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 11: see lock_plate_draw.h. */
#include "lock_plate_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lock_avatar.h"
#include "lock_plate_store.h"
#include "ui_kit.h"

#define MAX_LINES 8

static int eff_px(int px) { return ui_text_effective_px(px); }
static int width_px(int eff, const char *s, size_t len, void *ctx) {
    (void)ctx;
    char b[LP_BUF + 8];
    if (len > sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len);
    b[len] = 0;
    return ui_text_fixed_width_px(eff, b);
}
static const lp_metrics_t METRICS = {eff_px, width_px};
static const int BIG[] = {198, 170, 150, 130, 112, 96, 84, 72, 62, 54, 46, 40, 34};
static const int SMALL[] = {46, 40, 34, 30, 26, 22};
static const int NAME[] = {72, 64, 56, 48, 42, 36};
static const int NOTE[] = {32, 28, 26, 24, 22};
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

static void rect(uint8_t *fb, int x, int y, int w, int h, uint8_t gray) { ui_fill_rect_fast((EpdRect){x, y, w, h}, gray, fb); }
static void ring(uint8_t *fb, lp_rect_t r, int t, uint8_t gray) {
    rect(fb, r.x, r.y, r.w, t, gray); rect(fb, r.x, r.y + r.h - t, r.w, t, gray);
    rect(fb, r.x, r.y, t, r.h, gray); rect(fb, r.x + r.w - t, r.y, t, r.h, gray);
}
/* 0 thin, 1 double, 2 rounded, 3 bold block */
static void draw_frame(uint8_t *fb, lp_rect_t r, int style) {
    const EpdRect er = {r.x, r.y, r.w, r.h};
    switch (style) {
    case 1:
        ring(fb, r, 3, UI_GRAY_BLACK);
        ring(fb, (lp_rect_t){r.x + 14, r.y + 14, r.w - 28, r.h - 28}, 3, UI_GRAY_BLACK);
        break;
    case 2:
        for (int i = 0; i < 4; ++i) ui_draw_round_rect(fb, ui_inset_rect(er, i), 44 - i, UI_GRAY_BLACK);
        break;
    case 3:
        ring(fb, r, 30, UI_GRAY_BLACK);
        ring(fb, (lp_rect_t){r.x + 40, r.y + 40, r.w - 80, r.h - 80}, 3, UI_GRAY_BLACK);
        break;
    default:
        ring(fb, r, 4, UI_GRAY_BLACK);
    }
}

/* wrapped text centred in the box; returns the height used */
static int draw_block(uint8_t *fb, lp_rect_t b, const char *text, const int *sizes, int ns, bool centre_v, bool top_only) {
    text_span_t sp[MAX_LINES];
    int px = sizes[ns - 1];
    bool fits = false;
    int n = lp_fit(text, b.w, b.h, sizes, ns, &METRICS, NULL, sp, MAX_LINES, &px, &fits);
    const int pitch = ui_text_effective_px(px) * 14 / 10;
    int fit_lines = b.h / pitch;
    if (fit_lines < 1) fit_lines = 1;
    const bool more = n > fit_lines;                     /* the smallest size can still overflow: cut with an ellipsis */
    if (n > fit_lines) n = fit_lines;
    int y = b.y + (centre_v ? (b.h - n * pitch) / 2 : 0);
    if (y < b.y) y = b.y;
    (void)top_only;
    for (int i = 0; i < n; ++i) {
        char line[LP_BUF + 8];
        size_t len = sp[i].end - sp[i].start;
        if (len > LP_BUF) len = LP_BUF;
        memcpy(line, text + sp[i].start, len);
        line[len] = 0;
        if (more && i == n - 1) strcat(line, "…");
        ui_text_box(fb, (EpdRect){b.x, y + i * pitch, b.w, pitch}, px, line, EPD_DRAW_ALIGN_CENTER, false);
    }
    return n * pitch;
}

static void plate(uint8_t *fb, const lock_plate_t *p, int W, int H) {
    lp_rect_t fr, mr, lr;
    const bool has2 = p->line2[0] != 0;
    lp_layout(W, H, p->frame, has2, &fr, &mr, &lr);
    draw_frame(fb, fr, p->frame);
    draw_block(fb, mr, lp_plate_text(p), BIG, N(BIG), true, false);
    if (has2) {
        ui_hairline(fb, lr.y - 8, lr.x + lr.w / 4, lr.w / 2, 0x70);
        draw_block(fb, lr, p->line2, SMALL, N(SMALL), true, false);
    }
}

static bool qr_block(uint8_t *fb, const lock_plate_t *p, lp_rect_t area) {
    char *vc = malloc(LP_VCARD_MAX);
    uint8_t *qr = malloc(LP_QR_BUF), *tmp = malloc(LP_QR_BUF);
    int side = 0;
    if (vc && qr && tmp && lp_vcard(p, vc, LP_VCARD_MAX)) side = lp_qr_encode(vc, qr, tmp);
    if (vc) { memset(vc, 0, LP_VCARD_MAX); free(vc); }           /* personal data: do not leave it in the heap */
    bool ok = side > 0;
    if (ok) {
        const int cells = side + 8;                              /* 4-module quiet zone each side */
        int scale = (area.w < area.h ? area.w : area.h) / cells;
        if (scale < 1) scale = 1;
        const int size = cells * scale, x0 = area.x + (area.w - size) / 2, y0 = area.y + (area.h - size) / 2;
        rect(fb, x0, y0, size, size, UI_GRAY_WHITE);
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
                if (lp_qr_module(qr, x, y)) rect(fb, x0 + (x + 4) * scale, y0 + (y + 4) * scale, scale, scale, UI_GRAY_BLACK);
    }
    free(qr); free(tmp);
    return ok;
}

/* wave 24: Code 128 barcode (bars + the number under it) centred in `a`; module width = as wide as fits, quiet zone 10 modules */
static void barcode(uint8_t *fb, const char *id, lp_rect_t a) {
    uint8_t m[LE_C128_MAX_MODULES];
    const int n = le_c128_encode(id, m, sizeof(m));
    if (!n) return;
    int scale = a.w / (n + 20);
    if (scale < 1) scale = 1;
    const int x0 = a.x + (a.w - n * scale) / 2;
    int bh = a.h - 44;
    if (bh > 110) bh = 110;
    for (int i = 0; i < n;) {
        if (!m[i]) { ++i; continue; }
        int j = i;
        while (j < n && m[j]) ++j;
        rect(fb, x0 + i * scale, a.y, (j - i) * scale, bh, UI_GRAY_BLACK);
        i = j;
    }
    ui_text_box(fb, (EpdRect){a.x, a.y + bh + 8, a.w, 34}, 24, id, EPD_DRAW_ALIGN_CENTER, false);
}
/* wave 24: the cached 2-bit photo, 1:1, with a frame */
static void avatar(uint8_t *fb, const uint8_t *packed, int x, int y) {
    for (int py = 0; py < LE_AV; ++py)
        for (int px = 0; px < LE_AV; ++px) epd_draw_pixel(x + px, y + py, le_avatar_gray(le_avatar_px(packed, px, py)), fb);
    ui_draw_control_frame(fb, (EpdRect){x - 5, y - 5, LE_AV + 10, LE_AV + 10}, 8, UI_GRAY_BLACK);
}

static void card_empty(uint8_t *fb, lp_rect_t in) {
    ui_text_box(fb, (EpdRect){in.x, in.y + in.h / 2 - 70, in.w, 70}, 40, "Thẻ ID", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){in.x, in.y + in.h / 2 + 10, in.w, 40}, 26, "Chưa nhập thông tin", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){in.x, in.y + in.h / 2 + 56, in.w, 34}, 20, "Cài đặt › Kiểu màn hình khóa › Thẻ ID", EPD_DRAW_ALIGN_CENTER, false);
}

static void card(uint8_t *fb, const lock_plate_t *p, int W, int H) {
    lp_rect_t fr, mr, lr;
    lp_layout(W, H, 2, false, &fr, &mr, &lr);
    draw_frame(fb, fr, 2);
    const lp_rect_t in = mr;
    const bool any = p->name[0] || p->phone[0] || p->email[0] || p->note[0] || p->idnum[0] || p->avatar_rev;
    if (!any) { card_empty(fb, in); return; }
    if (p->card_back) {
        const bool wide = W > H;
        const lp_rect_t qa = wide ? (lp_rect_t){in.x, in.y, in.h, in.h} : (lp_rect_t){in.x, in.y, in.w, in.h - 150};
        if (!qr_block(fb, p, qa)) {
            ui_text_box(fb, (EpdRect){in.x, in.y + in.h / 2 - 30, in.w, 60}, 28, "Không tạo được mã QR", EPD_DRAW_ALIGN_CENTER, false);
            return;
        }
        const lp_rect_t tb = wide ? (lp_rect_t){in.x + in.h + 24, in.y + in.h / 2 - 120, in.w - in.h - 24, 150}
                                  : (lp_rect_t){in.x, in.y + in.h - 140, in.w, 90};
        if (p->name[0]) draw_block(fb, tb, p->name, NAME, N(NAME), false, false);
        const lp_rect_t hint = {tb.x, tb.y + tb.h + 8, tb.w, 40};
        ui_text_box(fb, (EpdRect){hint.x, hint.y, hint.w, hint.h}, 24, "Quét để lưu danh bạ", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    /* front: [photo], name, rule, phone, email, note, [barcode]; the text stack is centred in what the photo and barcode leave */
    const bool wide = W > H;
    uint8_t *av = NULL;
    if (p->avatar_rev && (av = malloc(LE_AV_BYTES)) != NULL && !lock_avatar_load(av)) { free(av); av = NULL; }
    const bool bar = p->idnum[0] && le_c128_valid(p->idnum);
    lp_rect_t tr = in;
    if (av) {
        if (wide) {
            avatar(fb, av, in.x + 5, in.y + (in.h - LE_AV) / 2);
            tr.x += LE_AV + 46; tr.w -= LE_AV + 46;
        } else {
            avatar(fb, av, in.x + (in.w - LE_AV) / 2, in.y + 8);
            tr.y += LE_AV + 36; tr.h -= LE_AV + 36;
        }
        free(av);
    }
    if (bar) {
        barcode(fb, p->idnum, (lp_rect_t){tr.x, in.y + in.h - 160, tr.w, 160});
        tr.h -= 176;
    }
    const int pitch_s = ui_text_effective_px(30) * 14 / 10;
    text_span_t sp[MAX_LINES];
    int px = 28, nn = 0, name_px = NAME[N(NAME) - 1], name_lines = 0;
    bool fits;
    if (p->name[0]) name_lines = lp_fit(p->name, tr.w, tr.h / 4, NAME, N(NAME), &METRICS, NULL, sp, MAX_LINES, &name_px, &fits);
    if (name_lines > 2) name_lines = 2;
    const int name_h = name_lines * (ui_text_effective_px(name_px) * 14 / 10);
    if (p->note[0]) nn = lp_fit(p->note, tr.w, tr.h / 5, NOTE, N(NOTE), &METRICS, NULL, sp, MAX_LINES, &px, &fits);
    int note_h = nn * (ui_text_effective_px(px) * 14 / 10) > tr.h / 5 ? tr.h / 5 : nn * (ui_text_effective_px(px) * 14 / 10);
    bool show_email = p->email[0] != 0;
    int total = name_h + (name_h ? 48 : 0) + (p->phone[0] ? pitch_s + 12 : 0) + (show_email ? pitch_s + 12 : 0) + (note_h ? note_h + 24 : 0);
    if (total > tr.h && note_h) { total -= note_h + 24; note_h = 0; }                /* never overflow: drop the note, then the email */
    if (total > tr.h && show_email) { total -= pitch_s + 12; show_email = false; }
    int y = tr.y + (tr.h - total) / 2;
    if (y < tr.y) y = tr.y;
    if (name_h) {
        draw_block(fb, (lp_rect_t){tr.x, y, tr.w, name_h}, p->name, NAME, N(NAME), false, false);
        y += name_h + 20;
        ui_hairline(fb, y, tr.x + tr.w / 6, tr.w * 2 / 3, UI_GRAY_BLACK);
        y += 28;
    }
    if (p->phone[0]) { ui_text_box(fb, (EpdRect){tr.x, y, tr.w, pitch_s}, 34, p->phone, EPD_DRAW_ALIGN_CENTER, false); y += pitch_s + 12; }
    if (show_email) { ui_text_box(fb, (EpdRect){tr.x, y, tr.w, pitch_s}, 28, p->email, EPD_DRAW_ALIGN_CENTER, false); y += pitch_s + 12; }
    if (note_h) draw_block(fb, (lp_rect_t){tr.x, y + 12, tr.w, note_h}, p->note, NOTE, N(NOTE), false, false);
}

bool lock_plate_draw(uint8_t *fb, int style) {
    const lock_plate_t *p = lock_plate_get();
    const enum EpdRotation saved = epd_get_rotation();
    const uint8_t orient = style == LP_STYLE_CARD ? p->card_orient : p->orient;
    if (orient == 1) epd_set_rotation(EPD_ROT_LANDSCAPE);
    else if (orient == 2) epd_set_rotation(EPD_ROT_INVERTED_LANDSCAPE);
    const int W = epd_rotated_display_width(), H = epd_rotated_display_height();
    rect(fb, 0, 0, W, H, UI_GRAY_WHITE);
    if (style == LP_STYLE_CARD) card(fb, p, W, H);
    else plate(fb, p, W, H);
    epd_set_rotation(saved);
    return true;
}
