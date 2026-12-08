#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""vi profile wave 21: reader rotation + page-frame styles (main/app/reader_rotate.c). Touch mapping must agree with the
epdiy rotation formulas used by the framebuffer code (portrait touch -> physical panel -> rotated logical frame), swipes map
accordingly, the reader body of every orientation x frame style x margin stays inside its sheet, and no frame line enters the
text area."""
from pathlib import Path
import subprocess, tempfile

R = Path(__file__).resolve().parents[1]
C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "reader_rotate.h"

/* the firmware's own mapping logical -> physical (ui_kit.c ui_read_pixel / simulator physical()), panel is 1216x684 */
static void to_physical(int orient, int inv, int x, int y, int *px, int *py) {
    if (orient == RR_PORTRAIT) { if (inv) { *px = y; *py = 683 - x; } else { *px = 1215 - y; *py = x; } }   /* system portrait */
    else if (orient == RR_LAND_A) { *px = x; *py = y; }                                                   /* EPD_ROT_LANDSCAPE */
    else { *px = 1215 - x; *py = 683 - y; }                                                               /* INVERTED_LANDSCAPE */
}
static int seg_hits_rect(rr_seg_t s, rr_rect_t r) {
    int x0 = s.x0 < s.x1 ? s.x0 : s.x1, x1 = s.x0 < s.x1 ? s.x1 : s.x0;
    int y0 = s.y0 < s.y1 ? s.y0 : s.y1, y1 = s.y0 < s.y1 ? s.y1 : s.y0;
    return x1 >= r.x && x0 < r.x + r.w && y1 >= r.y && y0 < r.y + r.h;
}

int main(void) {
    int w, h;
    rr_dims(0, &w, &h); assert(w == 684 && h == 1216);
    rr_dims(1, &w, &h); assert(w == 1216 && h == 684);
    rr_dims(2, &w, &h); assert(w == 1216 && h == 684);
    assert(rr_next_orient(0) == 1 && rr_next_orient(1) == 2 && rr_next_orient(2) == 0 && rr_next_orient(9) == 1);
    assert(rr_clamp_orient(-1) == 0 && rr_clamp_orient(3) == 0);

    /* touch: a touch at portrait (tx,ty) is a physical point; the rotated logical point must land on the same one */
    for (int inv = 0; inv < 2; ++inv)
    for (int o = 0; o < 3; ++o) for (int ty = 0; ty < 1216; ty += 7) for (int tx = 0; tx < 684; tx += 5) {
        int lx, ly, ppx, ppy, qx, qy;
        assert(rr_touch(inv, o, tx, ty, &lx, &ly));
        rr_dims(o, &w, &h); assert(lx >= 0 && lx < w && ly >= 0 && ly < h);
        to_physical(0, inv, tx, ty, &ppx, &ppy);
        to_physical(o, inv, lx, ly, &qx, &qy);
        assert(ppx == qx && ppy == qy);
    }
    int lx, ly;
    assert(!rr_touch(0, 0, 684, 0, &lx, &ly) && !rr_touch(0, 0, 0, 1216, &lx, &ly) && !rr_touch(1, 0, -1, 0, &lx, &ly));
    assert(rr_touch(0, 0, 5, 9, &lx, &ly) && lx == 5 && ly == 9);                      /* portrait: unchanged */
    assert(rr_touch(1, 1, 0, 0, &lx, &ly) && lx == 0 && ly == 683);                    /* real board, landscape left: touch (0,0) is the native bottom-left */

    /* swipe: the mapped direction must match the move seen in the rotated frame */
    {
        int dirs[4] = {RR_SWIPE_L, RR_SWIPE_R, RR_SWIPE_U, RR_SWIPE_D};
        for (int inv = 0; inv < 2; ++inv) for (int o = 0; o < 3; ++o) for (int i = 0; i < 4; ++i) {
            int dx = i == 1 ? 1 : i == 0 ? -1 : 0, dy = i == 3 ? 1 : i == 2 ? -1 : 0;
            int p0x, p0y, p1x, p1y, q0x, q0y, q1x, q1y;
            to_physical(0, inv, 300, 600, &p0x, &p0y);                 /* finger move on the touch frame, as physical motion */
            to_physical(0, inv, 300 + 40 * dx, 600 + 40 * dy, &p1x, &p1y);
            int d = rr_swipe(inv, o, dirs[i]);
            int ex = d == RR_SWIPE_L ? -40 : d == RR_SWIPE_R ? 40 : 0, ey = d == RR_SWIPE_U ? -40 : d == RR_SWIPE_D ? 40 : 0;
            to_physical(o, inv, 500, 300, &q0x, &q0y);                 /* the same motion expressed in the rotated frame */
            to_physical(o, inv, 500 + ex, 300 + ey, &q1x, &q1y);
            assert(q1x - q0x == p1x - p0x && q1y - q0y == p1y - p0y);
        }
    }

    /* geometry: every orientation x style x margins */
    for (int o = 0; o < 3; ++o) for (int st = 0; st < RR_FRAME_COUNT; ++st)
    for (int m = 0; m <= 48; m += 6) for (int my = 0; my <= 48; my += 8) {
        rr_dims(o, &w, &h);
        rr_rect_t b = rr_body(o, st, m, my);
        int f = rr_frame_inset(st);
        assert(b.w > 200 && b.h > 200);
        assert(b.x >= m && b.x + b.w <= w - m);              /* side margin kept */
        assert(b.y >= 0 && b.y + b.h <= h);
        if (o != 0) assert(b.y + b.h <= h - 12);             /* above the progress strip */
        if (st == RR_FRAME_OFF) { assert(f == 0); continue; }
        int x0, y0, x1, y1; rr_sheet(o, &x0, &y0, &x1, &y1);
        assert(b.x >= f && b.y >= y0 + f && b.x + b.w <= x1 + 1 && b.y + b.h <= y1 - f + 1);
        rr_seg_t s[RR_SEG_MAX];
        int n = rr_frame_lines(o, st, s, RR_SEG_MAX);
        assert(n >= 4 && n <= RR_SEG_MAX);
        for (int i = 0; i < n; ++i) {
            assert(s[i].x0 >= x0 && s[i].x1 <= x1 && s[i].y0 >= y0 && s[i].y1 <= y1);   /* inside the sheet */
            assert(s[i].x1 >= x0 && s[i].x0 <= x1 && s[i].y1 >= y0 && s[i].y0 <= y1);
            assert(!seg_hits_rect(s[i], b));                                              /* no line under text */
        }
    }
    /* portrait paper = wave 9b sheet: border at x 6..677, y 164..1042, text inset 18 + margins */
    { int x0, y0, x1, y1; rr_sheet(0, &x0, &y0, &x1, &y1); assert(x0 == 6 && x1 == 677 && y0 == 164 && y1 == 1042); }
    { rr_rect_t b = rr_body(0, RR_FRAME_PAPER, 18, 10); assert(b.x == 36 && b.y == 164 + 18 + 10 && b.w == 684 - 72 && b.h == 878 - 56); }
    /* styles differ, off has no lines */
    { rr_seg_t s[RR_SEG_MAX]; assert(rr_frame_lines(0, RR_FRAME_OFF, s, RR_SEG_MAX) == 0);
      assert(rr_frame_lines(0, RR_FRAME_THIN, s, RR_SEG_MAX) == 4);
      assert(rr_frame_lines(0, RR_FRAME_DOUBLE, s, RR_SEG_MAX) == 8);
      assert(rr_frame_lines(0, RR_FRAME_CORNER, s, RR_SEG_MAX) == 16);
      assert(rr_frame_lines(0, RR_FRAME_CORNER, s, 5) == 5); }
    assert(strcmp(rr_frame_name(1), "Mép giấy") == 0 && strcmp(rr_frame_name(0), "Tắt") == 0);
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(R / 'main/app'), str(src),
                        str(R / 'main/app/reader_rotate.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=60, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: reader rotation (touch/swipe mapping vs panel formulas, body inside sheet for 3 orientations x 5 frame styles, no frame line under text)')

if __name__ == '__main__':
    run()
