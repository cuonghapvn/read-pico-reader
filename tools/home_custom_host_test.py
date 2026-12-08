#!/usr/bin/env python3
"""vi profile wave 22: home style "Tự chọn" pure core (main/apps/home_custom.c) under ASan/UBSan: the 8 layouts stay inside the
content area without overlap (cell count, gaps), hit testing, size class, the "no duplicate shortcut" rule, state sanitize,
layout change keeping blocks, versioned blob round trip + rejection of corrupt/unknown blobs, moon phase on real new/full moons,
date maths and the countdown text parser."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
A = ROOT / 'main/apps'
N = ROOT / 'main/notes'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "home_custom.h"

static bool overlap(const hs_rect_t *a, const hs_rect_t *b) { return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h; }

static void test_layouts(void) {
    int total_cells = 0;
    for (int l = 0; l < HC_LAYOUTS; ++l) {
        const int n = hc_layout_cells(l);
        assert(n >= 2 && n <= HC_MAX_CELLS && hc_layout_name(l)[0]);
        long area = 0;
        for (int i = 0; i < n; ++i) {
            hs_rect_t a, b;
            assert(hc_cell_rect(l, i, &a));
            assert(a.x >= 30 && a.y >= 162 && a.x + a.w <= 654 && a.y + a.h <= 1026 && a.w >= 190 && a.h >= 200);
            area += (long)a.w * a.h;
            for (int j = i + 1; j < n; ++j) { assert(hc_cell_rect(l, j, &b)); assert(!overlap(&a, &b)); }
            assert(hc_cell_at(l, a.x, a.y) == i && hc_cell_at(l, a.x + a.w - 1, a.y + a.h - 1) == i);
            assert(hc_cell_at(l, a.x + a.w / 2, a.y - 3) != i && hc_cell_at(l, a.x + a.w + 3, a.y + 5) != i);   /* the gap belongs to no cell */
        }
        assert(area > 624L * 864 * 80 / 100);                       /* the layout fills the area (gaps only) */
        hs_rect_t x;
        assert(!hc_cell_rect(l, n, &x) && !hc_cell_rect(l, -1, &x));
        total_cells += n;
    }
    assert(total_cells == 30 && hc_layout_cells(8) == 0 && hc_layout_cells(-1) == 0 && !hc_layout_name(9)[0]);
    assert(hc_cell_at(0, 5, 5) == -1 && hc_cell_at(0, 340, 1060) == -1);
}

static void test_size(void) {
    hs_rect_t r;
    hc_cell_rect(0, 0, &r); assert(hc_size_class(r.w, r.h) == HC_LARGE);       /* 612 x 408 */
    hc_cell_rect(0, 1, &r); assert(hc_size_class(r.w, r.h) == HC_SMALL);       /* narrow half */
    hc_cell_rect(1, 0, &r); assert(hc_size_class(r.w, r.h) == HC_SMALL);
    hc_cell_rect(4, 1, &r); assert(hc_size_class(r.w, r.h) == HC_LARGE);       /* full-width row */
    hc_cell_rect(7, 0, &r); assert(hc_size_class(r.w, r.h) == HC_LARGE);       /* tall column */
    hc_cell_rect(5, 1, &r); assert(hc_size_class(r.w, r.h) == HC_SMALL);
    assert(hc_size_class(279, 900) == HC_SMALL && hc_size_class(280, 500) == HC_LARGE);
    assert(hc_size_class(400, 199) == HC_SMALL && hc_size_class(400, 200) == HC_LARGE);
}

static void test_blocks(void) {
    for (int b = 0; b < HCB_COUNT; ++b) assert(hc_block_name(b)[0]);
    assert(!hc_block_name(HCB_COUNT)[0] && HCB_COUNT - 1 >= 20);
    int shortcuts = 0;
    for (int b = 0; b < HCB_COUNT; ++b) shortcuts += hc_block_is_shortcut(b);
    assert(shortcuts == 4 && hc_block_is_minute(HCB_CLOCK) && hc_block_is_minute(HCB_FLIP) && !hc_block_is_minute(HCB_BOOK));
    hc_state_t st; hc_defaults(&st);
    st.layout = 2; st.block[0] = HCB_SC_NOTES; st.block[3] = HCB_SC_SHELF;
    assert(!hc_block_allowed(&st, 1, HCB_SC_NOTES) && hc_block_allowed(&st, 0, HCB_SC_NOTES));   /* own cell may keep it */
    assert(!hc_block_allowed(&st, 5, HCB_SC_SHELF) && hc_block_allowed(&st, 5, HCB_SC_TOOLS) && hc_block_allowed(&st, 5, HCB_CLOCK));
    st.layout = 7; st.block[0] = HCB_BOOK; st.block[4] = HCB_SC_NOTES;   /* a hidden cell does not count */
    assert(hc_block_allowed(&st, 1, HCB_SC_NOTES));
    st.block[0] = HCB_SC_NOTES;                                          /* a visible one does */
    assert(!hc_block_allowed(&st, 1, HCB_SC_NOTES));
}

static void test_state(void) {
    hc_state_t st; hc_defaults(&st); hc_sanitize(&st);
    assert(st.layout == 0 && st.block[0] == HCB_BOOK);
    st.layout = 99; st.frame = 9; st.block[1] = 200;
    hc_sanitize(&st);
    assert(st.layout == 0 && st.frame == 0 && st.block[1] == HCB_EMPTY);
    st.layout = 2; st.block[0] = st.block[1] = st.block[2] = HCB_SC_SHELF; st.block[3] = st.block[4] = HCB_CLOCK;
    hc_sanitize(&st);
    assert(st.block[0] == HCB_SC_SHELF && st.block[1] == HCB_EMPTY && st.block[2] == HCB_EMPTY && st.block[3] == HCB_CLOCK && st.block[4] == HCB_CLOCK);   /* only shortcuts are unique */
    memset(st.msg, 'a', HC_MSG_MAX); st.msg[HC_MSG_MAX - 1] = 0xE1; st.msg[HC_MSG_MAX - 0] = 0;     /* ends with half a character */
    hc_sanitize(&st);
    assert(strlen(st.msg) == HC_MSG_MAX - 1);
    /* layout change keeps blocks and fills new cells with unused defaults */
    hc_defaults(&st); st.block[0] = HCB_WEEK; st.block[1] = HCB_SC_SHELF;
    hc_set_layout(&st, 1);                                  /* 3 -> 4 cells */
    assert(st.layout == 1 && st.block[0] == HCB_WEEK && st.block[1] == HCB_SC_SHELF);
    for (int i = 0; i < 4; ++i) assert(st.block[i] != HCB_EMPTY);
    hc_set_layout(&st, 7);
    assert(st.layout == 7 && st.block[0] == HCB_WEEK);
    hc_set_layout(&st, 99); assert(st.layout == 7);
    hc_set_layout(&st, 2);                                  /* 2 -> 6 cells, new ones unique among the defaults */
    for (int i = 0; i < 6; ++i) for (int j = i + 1; j < 6; ++j) assert(st.block[i] == HCB_EMPTY || st.block[i] != st.block[j] || !hc_block_is_shortcut(st.block[i]));
}

static void test_blob(void) {
    hc_state_t a, b; hc_defaults(&a);
    a.layout = 3; a.frame = 2; a.block[2] = HCB_NIGHT; a.block[4] = HCB_COUNTDOWN;
    snprintf(a.msg, sizeof a.msg, "Nhớ uống nước ☕"); snprintf(a.cd, sizeof a.cd, "31/12/2027 Giao thừa");
    uint8_t buf[HC_BLOB_MAX];
    size_t n = hc_encode(&a, buf, sizeof buf);
    assert(n > 12 && n <= HC_BLOB_MAX && buf[0] == 'H' && buf[1] == 'C' && buf[2] == HC_BLOB_VERSION);
    assert(hc_decode(&b, buf, n) && b.layout == 3 && b.frame == 2 && !memcmp(b.block, a.block, HC_MAX_CELLS) && !strcmp(b.msg, a.msg) && !strcmp(b.cd, a.cd));
    assert(hc_encode(&a, buf, n - 1) == 0 && hc_encode(&a, buf, 4) == 0);
    n = hc_encode(&a, buf, sizeof buf);
    /* corruption: every single-byte flip is rejected or yields a sanitized state, never a crash */
    for (size_t i = 0; i < n; ++i) {
        uint8_t c[HC_BLOB_MAX]; memcpy(c, buf, n); c[i] ^= 0x5A;
        hc_state_t t = b;
        if (hc_decode(&t, c, n)) { assert(t.layout < HC_LAYOUTS && t.frame < HC_FRAMES); for (int k = 0; k < HC_MAX_CELLS; ++k) assert(t.block[k] < HCB_COUNT); }
        else assert(!memcmp(&t, &b, sizeof t));              /* a refused blob leaves the state untouched */
    }
    for (size_t k = 0; k < n; ++k) assert(!hc_decode(&b, buf, k));          /* truncated */
    uint8_t v2[HC_BLOB_MAX]; memcpy(v2, buf, n); v2[2] = HC_BLOB_VERSION + 1;
    assert(!hc_decode(&b, v2, n));                                          /* newer version than we know */
    assert(!hc_decode(&b, buf, 0) && !hc_decode(&b, buf, HC_BLOB_MAX + 1));
    /* unknown block id (written by a newer firmware with the same version byte) becomes empty; checksum recomputed by hand is not needed: test via encode of a raw state */
    hc_state_t raw; hc_defaults(&raw); raw.block[1] = 250;
    n = hc_encode(&raw, buf, sizeof buf);
    assert(hc_decode(&b, buf, n) && b.block[1] == HCB_EMPTY);
    /* default blob decodes to defaults */
    hc_defaults(&raw); n = hc_encode(&raw, buf, sizeof buf);
    assert(hc_decode(&b, buf, n) && !memcmp(b.block, raw.block, HC_MAX_CELLS) && !b.msg[0] && !b.cd[0]);
}

static void test_dates(void) {
    assert(hc_days_from_civil(1970, 1, 1) == 0 && hc_days_from_civil(2000, 1, 1) == 10957 && hc_days_from_civil(2026, 12, 9) == 20796);
    assert(hc_weekday(0) == 4 && hc_weekday(hc_days_from_civil(2026, 12, 9)) == 3 && hc_weekday(-1) == 3);
    assert(hc_month_days(2024, 2) == 29 && hc_month_days(2100, 2) == 28 && hc_month_days(2000, 2) == 29 && hc_month_days(2026, 12) == 31 && hc_month_days(2026, 13) == 0);
    /* moon: new 2024-12-01 06:21 UTC, full 2024-12-15 09:02 UTC, new 2026-12-09 23:52 UTC */
    int a = hc_moon_age_x10(hc_days_from_civil(2024, 12, 1));
    assert(a <= 20 && hc_moon_lit_pct(a) <= 3);
    int f = hc_moon_age_x10(hc_days_from_civil(2024, 12, 15));
    assert(f >= 135 && f <= 160 && hc_moon_lit_pct(f) >= 95 && !strcmp(hc_moon_name(f), "Trăng tròn"));
    assert(!strcmp(hc_moon_name(a), "Trăng mới"));
    int q = hc_moon_age_x10(hc_days_from_civil(2024, 12, 8));                 /* first quarter 2024-12-08 15:26 UTC */
    assert(hc_moon_lit_pct(q) >= 40 && hc_moon_lit_pct(q) <= 62 && q < 148);
    for (int32_t d = -400; d < 30000; d += 37) { int g = hc_moon_age_x10(d); assert(g >= 0 && g < 296); int l = hc_moon_lit_pct(g); assert(l >= 0 && l <= 100); assert(hc_moon_name(g)[0]); }
    assert(hc_moon_lit_pct(0) == 0 && hc_moon_lit_pct(148) == 100);
}

static void test_countdown(void) {
    int32_t t, today = hc_days_from_civil(2026, 12, 9);
    char lab[32];
    assert(hc_parse_countdown("31/12/2026 Giao thừa", today, &t, lab, sizeof lab) && t - today == 22 && !strcmp(lab, "Giao thừa"));
    assert(hc_parse_countdown("09/12/2026", today, &t, lab, sizeof lab) && t == today && !lab[0]);
    assert(hc_parse_countdown("8/12 Sinh nhật", today, &t, lab, sizeof lab) && t == hc_days_from_civil(2027, 12, 8) && !strcmp(lab, "Sinh nhật"));   /* passed: next year */
    assert(hc_parse_countdown("9/12 Hôm nay", today, &t, lab, sizeof lab) && t == today);
    assert(hc_parse_countdown("29/2 Nhuận", today, &t, lab, sizeof lab) && t == hc_days_from_civil(2028, 2, 29));
    assert(!hc_parse_countdown("31/2/2027 x", today, &t, lab, sizeof lab) && !hc_parse_countdown("1/13 x", today, &t, lab, sizeof lab));
    assert(!hc_parse_countdown("abc", today, &t, lab, sizeof lab) && !hc_parse_countdown("", today, &t, lab, sizeof lab) && !hc_parse_countdown("1/1/1800 x", today, &t, lab, sizeof lab));
    assert(!hc_parse_countdown("0/1 x", today, &t, lab, sizeof lab) && !hc_parse_countdown("1/1xyz", today, &t, lab, sizeof lab));
    char tiny[4];
    assert(hc_parse_countdown("1/1/2030 Rất dài", today, &t, tiny, sizeof tiny) && strlen(tiny) == 3);
}

int main(void) { test_layouts(); test_size(); test_blocks(); test_state(); test_blob(); test_dates(); test_countdown(); puts("ok"); return 0; }
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(A), '-I' + str(N), str(src), str(A / 'home_custom.c'), str(A / 'home_simple.c'),
                        str(N / 'notes_text.c'), '-lm', '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=60, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: home style "Tự chọn" (8 layouts inside the area without overlap, hit test, size class, duplicate-shortcut rule, sanitize, layout change, versioned blob + corruption, moon phase, countdown parser)')

if __name__ == '__main__':
    run()
