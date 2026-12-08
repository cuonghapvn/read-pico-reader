#!/usr/bin/env python3
"""vi profile wave 12: home style "Đơn giản" pure helpers (main/apps/home_simple.c) under ASan/UBSan: every layout box
stays inside the 684x1216 page above the tab bar (y < 1096) and the boxes do not overlap, the quote box exists only when
a quote is pinned, hit test edges, empty-state choice, goal percent clamp, line fitting with the ellipsis flag
(Vietnamese UTF-8, a long word, newline) and the first-run default (saved choice kept, retired id 3 -> clock, bad byte or
no key -> "Đơn giản")."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
A = ROOT / 'main/apps'
N = ROOT / 'main/notes'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "home_simple.h"

static int w8(const char *s, size_t len, void *ctx) { (void)ctx; int n = 0; for (size_t i = 0; i < len; ++i) if (((unsigned char)s[i] & 0xC0) != 0x80) ++n; return n * 8; }
static bool inside(const hs_rect_t *r) { return r->w > 0 && r->h > 0 && r->x >= 0 && r->y >= 0 && r->x + r->w <= 684 && r->y + r->h <= 1096; }
static bool overlap(const hs_rect_t *a, const hs_rect_t *b) { return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h; }
static bool within(const hs_rect_t *c, const hs_rect_t *r) { return r->x >= c->x && r->y >= c->y && r->x + r->w <= c->x + c->w && r->y + r->h <= c->y + c->h; }

static void test_layout(void) {
    for (int q = 0; q < 2; ++q) {
        hs_layout_t l; hs_layout(&l, q);
        const hs_rect_t *top[] = {&l.card, &l.stats, &l.tile[0], &l.tile[1], &l.tile[2], &l.tile[3]};
        for (unsigned i = 0; i < 6; ++i) { assert(inside(top[i])); for (unsigned j = i + 1; j < 6; ++j) assert(!overlap(top[i], top[j])); }
        if (q) { assert(inside(&l.quote)); for (unsigned i = 0; i < 6; ++i) assert(!overlap(top[i], &l.quote)); } else assert(l.quote.h == 0 && l.quote.w == 0);
        const hs_rect_t *in_card[] = {&l.cover, &l.title, &l.author, &l.percent, &l.bar, &l.cta, &l.empty_btn};
        for (unsigned i = 0; i < 7; ++i) assert(within(&l.card, in_card[i]));
        const hs_rect_t *col[] = {&l.cover, &l.title, &l.author, &l.percent, &l.bar, &l.cta};
        for (unsigned i = 1; i < 6; ++i) { assert(col[i]->x >= l.cover.x + l.cover.w); if (i > 1) assert(!overlap(col[i - 1], col[i])); }
        const hs_rect_t *in_stats[] = {&l.ring, &l.today, &l.streak};
        for (unsigned i = 0; i < 3; ++i) { assert(within(&l.stats, in_stats[i])); for (unsigned j = i + 1; j < 3; ++j) assert(!overlap(in_stats[i], in_stats[j])); }
        assert(l.tile[3].x + l.tile[3].w <= 648 && l.tile[0].x == 36);
        assert(l.cover.w * 100 / l.cover.h >= 72 && l.cover.w * 100 / l.cover.h <= 74);   /* shelf thumbnails are 176x240 */
    }
    hs_layout_t l; hs_layout(&l, false);
    assert(hs_rect_hit(&l.card, 36, 170) && hs_rect_hit(&l.card, 647, 501) && !hs_rect_hit(&l.card, 648, 300) && !hs_rect_hit(&l.card, 100, 502) && !hs_rect_hit(&l.card, 35, 300));
}

static void test_state_goal(void) {
    assert(hs_state(true) == 0 && hs_state(false) == 1);
    assert(hs_goal_pct(0, 20) == 0 && hs_goal_pct(599, 20) == 49 && hs_goal_pct(600, 20) == 50 && hs_goal_pct(1200, 20) == 100);
    assert(hs_goal_pct(99999, 20) == 100 && hs_goal_pct(100, 0) == 0 && hs_goal_pct(UINT32_MAX, 5) == 100);
}

static void test_fit(void) {
    text_span_t sp[4]; bool cut;
    int n = hs_fit_lines("Truyện Kiều", 200, 3, w8, NULL, sp, &cut);
    assert(n == 1 && !cut && sp[0].start == 0 && sp[0].end == strlen("Truyện Kiều"));
    n = hs_fit_lines("một hai ba bốn năm sáu bảy tám chín mười", 80, 3, w8, NULL, sp, &cut);   /* 10 chars per line */
    assert(n == 3 && cut);
    n = hs_fit_lines("một hai ba bốn năm", 80, 3, w8, NULL, sp, &cut);
    assert(n == 2 && !cut);
    n = hs_fit_lines("a\nb\nc\nd", 80, 3, w8, NULL, sp, &cut);
    assert(n == 3 && cut);
    n = hs_fit_lines("a\nb\nc", 80, 3, w8, NULL, sp, &cut);
    assert(n == 3 && !cut);
    n = hs_fit_lines("abcdefghijklmnopqrstuvwxyz0123456789", 80, 4, w8, NULL, sp, &cut);   /* one long word breaks by character */
    assert(n == 4 && !cut);
    for (int i = 0; i < n; ++i) assert(sp[i].end - sp[i].start <= 10);
    n = hs_fit_lines("", 80, 3, w8, NULL, sp, &cut);
    assert(n == 0 && !cut);
}

static void test_initial(void) {
    assert(HOME_SIMPLE_ID == 9 && HOME_SIMPLE_COUNT == HOME_SIMPLE_ID + 4);   /* waves 16 and 22 added ids 10, 11 and 12 */
    assert(hs_initial_component(false, 0, 1) == HOME_SIMPLE_ID);       /* fresh install: no key */
    assert(hs_initial_component(true, 4, 1) == 4);                       /* Moon chosen by the user stays */
    assert(hs_initial_component(true, 0, 1) == 0);                       /* folder stays */
    assert(hs_initial_component(true, 3, 1) == 1);                       /* retired id */
    assert(hs_initial_component(true, 9, 1) == 9);
    assert(hs_initial_component(true, 10, 1) == 10 && hs_initial_component(true, 11, 1) == 11);
    assert(hs_initial_component(true, 13, 1) == HOME_SIMPLE_ID && hs_initial_component(true, 255, 1) == HOME_SIMPLE_ID);
}

int main(void) { test_layout(); test_state_goal(); test_fit(); test_initial(); puts("ok"); return 0; }
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(A), '-I' + str(N), str(src), str(A / 'home_simple.c'), str(N / 'notes_text.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=60, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: home style "Đơn giản" (layout bounds/overlap, quote box only when pinned, hit edges, empty state, goal percent, line fit + ellipsis flag, first-run default)')

if __name__ == '__main__':
    run()
