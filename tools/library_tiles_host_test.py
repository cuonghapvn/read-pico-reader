#!/usr/bin/env python3
"""vi profile wave 23: tile overview of the Kệ sách tab, pure helpers (main/apps/library_tiles.c) under ASan/UBSan: every tile
and inner box stays inside the 684x1216 page above the tab bar (y < 1096) in the normal and the "Chữ to" layout, tiles do
not overlap, inner boxes stay inside their tile, hit test edges, picking the current / newest books from the index
(ties, zero = unknown, more than three), the week sum and the minute format."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
A = ROOT / 'main/apps'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "library_tiles.h"

static bool inside(const lt_rect_t *r) { return r->w > 0 && r->h > 0 && r->x >= 0 && r->y >= 0 && r->x + r->w <= 684 && r->y + r->h <= 1096; }
static bool overlap(const lt_rect_t *a, const lt_rect_t *b) { return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h; }
static bool within(const lt_rect_t *c, const lt_rect_t *r) { return r->x >= c->x && r->y >= c->y && r->x + r->w <= c->x + c->w && r->y + r->h <= c->y + c->h; }

static void test_layout(void) {
    int bottoms[2];
    for (int big = 0; big < 2; ++big) {
        lt_layout_t l; lt_layout(&l, big);
        for (int i = 0; i < LT_TILES; ++i) { assert(inside(&l.tile[i])); for (int j = i + 1; j < LT_TILES; ++j) assert(!overlap(&l.tile[i], &l.tile[j])); }
        const lt_rect_t *in_c[] = {&l.label, &l.cover, &l.title, &l.percent, &l.bar};
        for (int i = 0; i < 5; ++i) { assert(within(&l.tile[LT_CONTINUE], in_c[i])); for (int j = i + 1; j < 5; ++j) assert(!overlap(in_c[i], in_c[j])); }
        assert(within(&l.tile[LT_NEW], &l.new_label));
        for (int i = 0; i < LT_NEW_COVERS; ++i) {
            assert(within(&l.tile[LT_NEW], &l.new_cover[i]) && !overlap(&l.new_label, &l.new_cover[i]));
            for (int j = i + 1; j < LT_NEW_COVERS; ++j) assert(!overlap(&l.new_cover[i], &l.new_cover[j]));
        }
        assert(l.cover.w * 100 / l.cover.h >= 72 && l.cover.w * 100 / l.cover.h <= 75);   /* shelf thumbnails are 176x240 */
        assert(l.bottom == l.tile[LT_RESCAN].y + l.tile[LT_RESCAN].h && l.bottom <= 1090);
        assert(l.title.h == 2 * l.title_line);
        bottoms[big] = l.bottom;
    }
    assert(bottoms[1] > bottoms[0]);   /* big text makes the rows taller */
}

static void test_hit(void) {
    lt_layout_t l; lt_layout(&l, false);
    assert(lt_hit(&l, 36, 176) == LT_CONTINUE && lt_hit(&l, 333, 300) == LT_CONTINUE && lt_hit(&l, 334, 300) == -1);
    assert(lt_hit(&l, 350, 176) == LT_ALL && lt_hit(&l, 647, 300) == LT_ALL && lt_hit(&l, 648, 300) == -1);
    assert(lt_hit(&l, 400, l.tile[LT_WEEK].y) == LT_WEEK && lt_hit(&l, 400, l.tile[LT_WEEK].y - 1) == -1);
    assert(lt_hit(&l, 100, l.tile[LT_COLLECT].y + 5) == LT_COLLECT && lt_hit(&l, 500, l.tile[LT_FOLDERS].y + 5) == LT_FOLDERS);
    assert(lt_hit(&l, 300, l.tile[LT_NEW].y + 100) == LT_NEW && lt_hit(&l, 300, l.tile[LT_RESCAN].y + 10) == LT_RESCAN);
    assert(lt_hit(&l, 300, l.bottom) == -1 && lt_hit(&l, 10, 300) == -1 && lt_hit(&l, 300, 100) == -1);
}

static void test_pick(void) {
    lt_item_t none[3] = {{0, 0}, {0, 0}, {0, 0}};
    int out[LT_NEW_COVERS];
    assert(lt_pick_current(none, 3) == -1 && lt_pick_new(none, 3, out) == 0 && lt_pick_current(none, 0) == -1);
    lt_item_t it[6] = {{5, 10}, {9, 40}, {0, 30}, {9, 40}, {2, 20}, {7, 50}};
    assert(lt_pick_current(it, 6) == 1);                       /* first of the tie */
    int n = lt_pick_new(it, 6, out);
    assert(n == 3 && out[0] == 5 && out[1] == 1 && out[2] == 3);
    n = lt_pick_new(it, 2, out);
    assert(n == 2 && out[0] == 1 && out[1] == 0);
    lt_item_t one[1] = {{0, 7}};
    assert(lt_pick_new(one, 1, out) == 1 && out[0] == 0);
    lt_item_t many[8]; for (int i = 0; i < 8; ++i) many[i] = (lt_item_t){0, (uint64_t)(i + 1)};
    n = lt_pick_new(many, 8, out);
    assert(n == 3 && out[0] == 7 && out[1] == 6 && out[2] == 5);
}

static void test_format(void) {
    uint16_t w[7] = {0, 10, 20, 0, 5, 0, 65535};
    assert(lt_week_minutes(w) == 65570u);
    char s[32];
    lt_format_minutes(s, sizeof(s), 0); assert(!strcmp(s, "0 phút"));
    lt_format_minutes(s, sizeof(s), 59); assert(!strcmp(s, "59 phút"));
    lt_format_minutes(s, sizeof(s), 60); assert(!strcmp(s, "1 giờ 00 phút"));
    lt_format_minutes(s, sizeof(s), 125); assert(!strcmp(s, "2 giờ 05 phút"));
}

int main(void) { test_layout(); test_hit(); test_pick(); test_format(); puts("ok"); return 0; }
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(A), str(src), str(A / 'library_tiles.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=60, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: library tiles (layout bounds/overlap normal + big text, hit edges, current/newest pick, week sum, minute format)')

if __name__ == '__main__':
    run()
