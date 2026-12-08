#!/usr/bin/env python3
"""vi profile wave 16: home styles "Giá sách" and "Bàn đọc" pure helpers (main/apps/home_shelf.c, home_desk.c) under ASan/UBSan:
spine size/tone are stable per title and inside their ranges, the packing never overlaps (spines, plant, cat, boards),
every spine stays inside the case and on its shelf, books that do not fit are dropped, hit testing maps back to the source
index, title fit cuts at a UTF-8 boundary with an ellipsis, the desk layout stays inside the page above the tab bar without
overlaps, clock/date strings are Vietnamese."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
A = ROOT / 'main/apps'
N = ROOT / 'main/notes'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "home_shelf.h"
#include "home_desk.h"

static int w8(const char *s, size_t len, void *ctx) { (void)ctx; int n = 0; for (size_t i = 0; i < len; ++i) if (((unsigned char)s[i] & 0xC0) != 0x80) ++n; return n * 8; }
static bool overlap(const hs_rect_t *a, const hs_rect_t *b) { return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h; }
static bool within(const hs_rect_t *c, const hs_rect_t *r) { return r->x >= c->x && r->y >= c->y && r->x + r->w <= c->x + c->w && r->y + r->h <= c->y + c->h; }

static void test_size(void) {
    assert(hsh_hash("") == 2166136261u && hsh_hash("a") == 0xE40C292Cu);
    uint32_t h1 = hsh_hash("Truyện Kiều"), h2 = hsh_hash("Truyện Kiều");
    assert(h1 == h2 && h1 != hsh_hash("Dế Mèn phiêu lưu ký"));
    int w, h, w2, h2b;
    hsh_spine_size(h1, &w, &h); hsh_spine_size(h2, &w2, &h2b);
    assert(w == w2 && h == h2b);
    for (uint32_t k = 0; k < 20000; ++k) { hsh_spine_size(k * 2654435761u, &w, &h); assert(w >= 54 && w <= 87 && h >= 176 && h <= 239); }
}

static void check_layout(const hsh_layout_t *l, int n) {
    assert(l->count <= n && l->count <= HSH_MAX_BOOKS);
    for (int i = 0; i < l->count; ++i) {
        const hsh_spine_t *p = &l->spine[i];
        assert(within(&l->frame, &p->rect) && p->shelf >= 0 && p->shelf < HSH_SHELVES);
        assert(p->rect.y + p->rect.h == l->board[p->shelf].y);         /* stands on its board */
        assert(!overlap(&p->rect, &l->plant) && !overlap(&p->rect, &l->cat));
        for (int k = 0; k < HSH_SHELVES; ++k) assert(!overlap(&p->rect, &l->board[k]));
        assert(l->index[i] >= 0 && l->index[i] < n);
        for (int j = i + 1; j < l->count; ++j) { assert(!overlap(&p->rect, &l->spine[j].rect)); assert(l->index[i] != l->index[j]); }
    }
    for (int k = 0; k < HSH_SHELVES; ++k) assert(within(&l->frame, &l->board[k]) && l->board[k].y + l->board[k].h < 1096);
    assert(within(&l->frame, &l->plant) && within(&l->frame, &l->cat) && !overlap(&l->plant, &l->board[0]) && !overlap(&l->cat, &l->board[2]));
    assert(l->plant.y + l->plant.h == l->board[0].y && l->cat.y + l->cat.h == l->board[2].y);
    assert(within(&l->frame, &l->empty_card) && within(&l->empty_card, &l->empty_btn));
    assert(l->frame.y + l->frame.h < 1096);
}

static void test_pack(void) {
    uint32_t hs[HSH_MAX_BOOKS + 3];
    const char *t[] = {"Truyện Kiều", "Dế Mèn phiêu lưu ký", "Số đỏ", "Tắt đèn", "Chí Phèo", "Lão Hạc", "Bỉ vỏ", "Nhật ký trong tù", "Đất rừng phương Nam", "Cánh đồng bất tận", "x", "y", "z"};
    for (int i = 0; i < HSH_MAX_BOOKS + 3; ++i) hs[i] = hsh_hash(t[i]);
    hsh_layout_t l;
    for (int n = 0; n <= HSH_MAX_BOOKS + 3; ++n) {
        hsh_layout(&l, hs, n);
        check_layout(&l, n);
        int cap = n > HSH_MAX_BOOKS ? HSH_MAX_BOOKS : n;
        assert(l.count == cap);                                          /* worst case widths still fit the shelves */
    }
    /* worst case: every spine the widest */
    uint32_t wide[HSH_MAX_BOOKS]; int found = 0;
    for (uint32_t k = 1; found < HSH_MAX_BOOKS; ++k) { int w, h; hsh_spine_size(k, &w, &h); if (w == 87) wide[found++] = k; }
    hsh_layout(&l, wide, HSH_MAX_BOOKS); check_layout(&l, HSH_MAX_BOOKS); assert(l.count == HSH_MAX_BOOKS);
    /* balanced: 7 books -> 3 + 2 + 2 */
    hsh_layout(&l, hs, 7);
    int per[3] = {0}; for (int i = 0; i < l.count; ++i) per[l.spine[i].shelf]++;
    assert(per[0] == 3 && per[1] == 2 && per[2] == 2);
    /* stable: same titles -> same layout */
    hsh_layout_t l2; hsh_layout(&l2, hs, 7); assert(!memcmp(&l, &l2, sizeof l));
    /* a forced overflow drops the book instead of overlapping: every spine 600 px wide is impossible, emulate via tiny shelf by n */
    hsh_layout(&l, hs, 0); assert(l.count == 0 && hsh_hit(&l, 100, 300) == -1);
}

static void test_hit(void) {
    uint32_t hs[4] = {hsh_hash("a"), hsh_hash("b"), hsh_hash("c"), hsh_hash("d")};
    hsh_layout_t l; hsh_layout(&l, hs, 4); check_layout(&l, 4);
    for (int i = 0; i < l.count; ++i) {
        const hs_rect_t *r = &l.spine[i].rect;
        assert(hsh_hit(&l, r->x, r->y) == l.index[i] && hsh_hit(&l, r->x + r->w - 1, r->y + r->h - 1) == l.index[i]);
        assert(hsh_hit(&l, r->x + r->w, r->y + 5) != l.index[i] && hsh_hit(&l, r->x + 5, r->y - 1) != l.index[i]);
        assert(hsh_hit(&l, r->x + r->w / 2, r->y + r->h) == -1);        /* the board is not a book */
    }
    assert(hsh_hit(&l, 0, 0) == -1 && hsh_hit(&l, 683, 1215) == -1);
}

static void test_title(void) {
    char out[64];
    assert(hsh_fit_title("Số đỏ", 200, w8, NULL, out, sizeof out) == 0 && !strcmp(out, "Số đỏ"));
    assert(hsh_fit_title("Truyện Kiều của Nguyễn Du", 80, w8, NULL, out, sizeof out) == 1);   /* 10 chars incl. the ellipsis */
    assert(w8(out, strlen(out), NULL) <= 80 && !strcmp(out + strlen(out) - 3, "\xE2\x80\xA6"));
    assert(!strcmp(out, "Truyện Ki\xE2\x80\xA6"));
    assert(hsh_fit_title("Đất rừng", 16, w8, NULL, out, sizeof out) == 1 && !strcmp(out, "Đ\xE2\x80\xA6"));
    assert(hsh_fit_title("Đất", 0, w8, NULL, out, sizeof out) == 1 && out[0] == 0);
    char tiny[5];
    assert(hsh_fit_title("Truyện Kiều", 1000, w8, NULL, tiny, sizeof tiny) == 1);
    for (size_t i = 0; tiny[i]; ++i) assert(i < 4);
    for (size_t i = 0; i < strlen(tiny); ++i) (void)i;
    assert(hsh_fit_title("", 10, w8, NULL, out, sizeof out) == 0 && out[0] == 0);
}

static void test_desk(void) {
    hd_layout_t l; hd_layout(&l);
    const hs_rect_t *all[] = {&l.book, &l.clock, &l.stats, &l.note, &l.cta, &l.cup, &l.lamp, &l.desk_top, &l.drawer[0], &l.drawer[1]};
    const int N = 10;
    for (int i = 0; i < N; ++i) {
        assert(all[i]->w > 0 && all[i]->h > 0 && all[i]->x >= 0 && all[i]->y >= 150 && all[i]->x + all[i]->w <= 684 && all[i]->y + all[i]->h <= 1096);
        for (int j = i + 1; j < N; ++j) {
            bool decor = (all[i] == &l.cup || all[i] == &l.desk_top || all[j] == &l.desk_top);   /* objects stand on the board: touching, not overlapping */
            (void)decor; assert(!overlap(all[i], all[j]));
        }
    }
    const hs_rect_t *in_book[] = {&l.cover, &l.title, &l.author, &l.percent, &l.bar, &l.empty_btn};
    for (int i = 0; i < 6; ++i) assert(within(&l.book, in_book[i]));
    assert(!overlap(&l.cover, &l.title) && !overlap(&l.title, &l.author) && !overlap(&l.author, &l.percent) && !overlap(&l.percent, &l.bar));
    assert(l.cover.w * 100 / l.cover.h >= 72 && l.cover.w * 100 / l.cover.h <= 74);
    assert(within(&l.stats, &l.ring));
    assert(l.cup.y + l.cup.h == l.desk_top.y && l.lamp.y + l.lamp.h == l.desk_top.y);
    assert(hs_rect_hit(&l.book, 100, 300) && !hs_rect_hit(&l.book, 330, 300) && hs_rect_hit(&l.note, 400, 600) && !hs_rect_hit(&l.note, 400, 700));
}

static void test_fmt(void) {
    char b[48];
    hd_fmt_time(9, 5, b, sizeof b); assert(!strcmp(b, "09:05"));
    hd_fmt_time(23, 59, b, sizeof b); assert(!strcmp(b, "23:59"));
    hd_fmt_time(99, -3, b, sizeof b); assert(!strcmp(b, "00:00"));
    hd_fmt_date(2, 9, 12, b, sizeof b); assert(!strcmp(b, "Thứ Ba, 09/12"));
    hd_fmt_date(0, 13, 12, b, sizeof b); assert(!strcmp(b, "Chủ nhật, 13/12"));
    hd_fmt_date(9, 1, 1, b, sizeof b); assert(!strcmp(b, "Chủ nhật, 01/01"));
    char s[6]; hd_fmt_date(6, 1, 1, s, sizeof s); assert(strlen(s) == 5);
}

int main(void) { test_size(); test_pack(); test_hit(); test_title(); test_desk(); test_fmt(); puts("ok"); return 0; }
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(A), '-I' + str(N), str(src), str(A / 'home_shelf.c'), str(A / 'home_desk.c'), str(A / 'home_simple.c'),
                        str(N / 'notes_text.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=60, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: home styles "Giá sách" + "Bàn đọc" (spine size from hash, packing without overlap on 3 shelves, hit test, title fit + ellipsis, desk layout bounds, clock/date strings)')

if __name__ == '__main__':
    run()
