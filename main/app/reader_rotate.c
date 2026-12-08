/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 21: see reader_rotate.h.
 */
#include "reader_rotate.h"

#define GRAY_EDGE 0x60
#define GRAY_SOFT 0x90
#define SHEET_SIDE 6              /* border distance from the screen edge */
#define PORTRAIT_SHEET_TOP 164    /* wave 9b: UI_READER_FRAME_TOP / BOTTOM */
#define PORTRAIT_SHEET_BOTTOM 1042
#define LAND_SHEET_BOTTOM_GAP 20  /* above the 12 px progress strip */
#define STRIP 12

int rr_clamp_orient(int o) { return o >= 0 && o < RR_ORIENT_COUNT ? o : RR_PORTRAIT; }
int rr_next_orient(int o) { return (rr_clamp_orient(o) + 1) % RR_ORIENT_COUNT; }
void rr_dims(int o, int *w, int *h) {
    const bool land = rr_clamp_orient(o) != RR_PORTRAIT;
    if (w) *w = land ? RR_PORTRAIT_H : RR_PORTRAIT_W;
    if (h) *h = land ? RR_PORTRAIT_W : RR_PORTRAIT_H;
}
/* Panel native frame is 1216x684 (landscape). The system portrait frame is PORTRAIT or INVERTED_PORTRAIT (the real board is
 * inverted, the simulator is not); touch arrives in that frame. Go touch -> physical panel point -> target logical point. */
static void sys_to_phys(int inverted, int x, int y, int *px, int *py) {
    if (inverted) { *px = y; *py = RR_PORTRAIT_W - 1 - x; }
    else { *px = RR_PORTRAIT_H - 1 - y; *py = x; }
}
bool rr_touch(int inverted, int o, int tx, int ty, int *lx, int *ly) {
    if (tx < 0 || tx >= RR_PORTRAIT_W || ty < 0 || ty >= RR_PORTRAIT_H) return false;
    int px, py, x, y;
    sys_to_phys(inverted, tx, ty, &px, &py);
    switch (rr_clamp_orient(o)) {
        case RR_LAND_A: x = px; y = py; break;                                              /* EPD_ROT_LANDSCAPE */
        case RR_LAND_B: x = RR_PORTRAIT_H - 1 - px; y = RR_PORTRAIT_W - 1 - py; break;     /* EPD_ROT_INVERTED_LANDSCAPE */
        default: x = tx; y = ty; break;
    }
    if (lx) *lx = x;
    if (ly) *ly = y;
    return true;
}
int rr_swipe(int inverted, int o, int d) {
    int ax, ay, bx, by;
    if (d < 0 || d > 3 || rr_clamp_orient(o) == RR_PORTRAIT) return d;
    const int dx = d == RR_SWIPE_L ? -40 : d == RR_SWIPE_R ? 40 : 0, dy = d == RR_SWIPE_U ? -40 : d == RR_SWIPE_D ? 40 : 0;
    if (!rr_touch(inverted, o, 300, 600, &ax, &ay) || !rr_touch(inverted, o, 300 + dx, 600 + dy, &bx, &by)) return d;
    if (bx != ax) return bx < ax ? RR_SWIPE_L : RR_SWIPE_R;
    return by < ay ? RR_SWIPE_U : RR_SWIPE_D;
}

int rr_frame_inset(int style) {
    switch (style) {
        case RR_FRAME_PAPER: return 18;
        case RR_FRAME_THIN: return 12;
        case RR_FRAME_DOUBLE: return 20;
        case RR_FRAME_CORNER: return 18;
        default: return 0;
    }
}
const char *rr_frame_name(int style) {
    switch (style) {
        case RR_FRAME_PAPER: return "Mép giấy";
        case RR_FRAME_THIN: return "Viền mảnh";
        case RR_FRAME_DOUBLE: return "Viền đôi";
        case RR_FRAME_CORNER: return "Góc trang trí";
        default: return "Tắt";
    }
}
void rr_sheet(int o, int *x0, int *y0, int *x1, int *y1) {
    int w, h;
    rr_dims(o, &w, &h);
    if (x0) *x0 = SHEET_SIDE;
    if (x1) *x1 = w - 1 - SHEET_SIDE;
    if (rr_clamp_orient(o) == RR_PORTRAIT) {
        if (y0) *y0 = PORTRAIT_SHEET_TOP;
        if (y1) *y1 = PORTRAIT_SHEET_BOTTOM;
    } else {
        if (y0) *y0 = SHEET_SIDE;
        if (y1) *y1 = h - LAND_SHEET_BOTTOM_GAP;
    }
}
rr_rect_t rr_body(int o, int style, int margin, int margin_y) {
    int w, h, x0, y0, x1, y1;
    rr_dims(o, &w, &h);
    const int f = rr_frame_inset(style);
    if (f) {
        rr_sheet(o, &x0, &y0, &x1, &y1);
        return (rr_rect_t){margin + f, y0 + f + margin_y, w - 2 * (margin + f), (y1 - y0) - 2 * (f + margin_y)};
    }
    /* immersive layout: 16 px above and below inside the area that ends at the progress strip */
    return (rr_rect_t){margin, 16 + margin_y, w - 2 * margin, (h - STRIP - 32) - 2 * margin_y};
}

static int add(rr_seg_t *out, int n, int cap, int x0, int y0, int x1, int y1, uint8_t g) {
    if (n < cap) out[n] = (rr_seg_t){x0, y0, x1, y1, g};
    return n + 1;
}
static int rect4(rr_seg_t *o, int n, int cap, int x0, int y0, int x1, int y1, uint8_t g) {
    n = add(o, n, cap, x0, y0, x1, y0, g); n = add(o, n, cap, x0, y0, x0, y1, g);
    n = add(o, n, cap, x1, y0, x1, y1, g); return add(o, n, cap, x0, y1, x1, y1, g);
}
int rr_frame_lines(int orient, int style, rr_seg_t *out, int cap) {
    int x0, y0, x1, y1, n = 0;
    if (!out || cap <= 0) return 0;
    rr_sheet(orient, &x0, &y0, &x1, &y1);
    switch (style) {
        case RR_FRAME_PAPER: {           /* wave 9b: border with a folded corner at the bottom right */
            const int fold = 16;   /* inside the 18 px inset so no text line can touch it */
            n = add(out, n, cap, x0, y0, x1, y0, GRAY_EDGE); n = add(out, n, cap, x0, y0, x0, y1, GRAY_EDGE);
            n = add(out, n, cap, x1, y0, x1, y1 - fold, GRAY_EDGE); n = add(out, n, cap, x0, y1, x1 - fold, y1, GRAY_EDGE);
            n = add(out, n, cap, x1, y1 - fold, x1 - fold, y1, GRAY_EDGE);
            n = add(out, n, cap, x1 - fold, y1, x1 - fold, y1 - fold, GRAY_EDGE);
            n = add(out, n, cap, x1 - fold, y1 - fold, x1, y1 - fold, GRAY_EDGE);
            break;
        }
        case RR_FRAME_THIN:
            n = rect4(out, n, cap, x0, y0, x1, y1, GRAY_EDGE);
            break;
        case RR_FRAME_DOUBLE:
            n = rect4(out, n, cap, x0, y0, x1, y1, GRAY_EDGE);
            n = rect4(out, n, cap, x0 + 5, y0 + 5, x1 - 5, y1 - 5, GRAY_SOFT);
            break;
        case RR_FRAME_CORNER: {          /* L brackets in each corner, a short second one 6 px inside */
            const int a = 40, b = 22, d = 6;
            n = add(out, n, cap, x0, y0, x0 + a, y0, GRAY_EDGE); n = add(out, n, cap, x0, y0, x0, y0 + a, GRAY_EDGE);
            n = add(out, n, cap, x0 + d, y0 + d, x0 + d + b, y0 + d, GRAY_SOFT); n = add(out, n, cap, x0 + d, y0 + d, x0 + d, y0 + d + b, GRAY_SOFT);
            n = add(out, n, cap, x1, y0, x1 - a, y0, GRAY_EDGE); n = add(out, n, cap, x1, y0, x1, y0 + a, GRAY_EDGE);
            n = add(out, n, cap, x1 - d, y0 + d, x1 - d - b, y0 + d, GRAY_SOFT); n = add(out, n, cap, x1 - d, y0 + d, x1 - d, y0 + d + b, GRAY_SOFT);
            n = add(out, n, cap, x0, y1, x0 + a, y1, GRAY_EDGE); n = add(out, n, cap, x0, y1, x0, y1 - a, GRAY_EDGE);
            n = add(out, n, cap, x0 + d, y1 - d, x0 + d + b, y1 - d, GRAY_SOFT); n = add(out, n, cap, x0 + d, y1 - d, x0 + d, y1 - d - b, GRAY_SOFT);
            n = add(out, n, cap, x1, y1, x1 - a, y1, GRAY_EDGE); n = add(out, n, cap, x1, y1, x1, y1 - a, GRAY_EDGE);
            n = add(out, n, cap, x1 - d, y1 - d, x1 - d - b, y1 - d, GRAY_SOFT); n = add(out, n, cap, x1 - d, y1 - d, x1 - d, y1 - d - b, GRAY_SOFT);
            break;
        }
        default: break;
    }
    return n > cap ? cap : n;
}
