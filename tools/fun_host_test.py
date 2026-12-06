#!/usr/bin/env python3
"""vi profile wave 5a: pure logic of the tools and games in main/fun/ under ASan/UBSan: record framing (checksum,
version, length), Sudoku generator (seeded, valid and exactly one solution for every level, conflicts, notes),
Minesweeper (first tap safe with no mine in its 3x3, flood fill, win/lose, flags), Caro (five-in-a-row in all four
directions, AI takes a win, blocks a four and an open three), Pomodoro (phase chain, long break, pause, catch-up after
a simulated sleep, end of set), habits (streaks across month/year boundaries, 64-day history, clock moved back) and
to-do (limits, UTF-8 cut, round trip through a record)."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FUN = ROOT / 'main/fun'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fun_blob.h"
#include "sudoku_gen.h"
#include "minesweeper.h"
#include "caro_ai.h"
#include "pomodoro.h"
#include "habit.h"
#include "todo.h"

static int64_t epoch(int y, int mo, int d) {          /* civil date to days (Howard Hinnant) * 86400, UTC midnight */
    y -= mo <= 2; int era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (unsigned)(mo + (mo > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return ((int64_t)era * 146097 + doe - 719468) * 86400;
}
static void check_valid_full(const uint8_t *s) {
    for (int i = 0; i < 81; ++i) { assert(s[i] >= 1 && s[i] <= 9); assert(!sudoku_conflict(s, i)); }
}

static void test_blob(void) {
    uint8_t buf[64], out[8]; const char data[8] = "abcdefg";
    size_t n = fun_blob_pack(0x46554E31u, 3, data, 8, buf, sizeof buf);
    assert(n == FUN_BLOB_HEADER + 8);
    assert(fun_blob_unpack(0x46554E31u, 3, buf, n, out, 8) && !memcmp(out, data, 8));
    assert(!fun_blob_unpack(0x46554E31u, 4, buf, n, out, 8));      /* version */
    assert(!fun_blob_unpack(0x46554E32u, 3, buf, n, out, 8));      /* magic */
    assert(!fun_blob_unpack(0x46554E31u, 3, buf, n - 1, out, 8));  /* truncated */
    buf[FUN_BLOB_HEADER + 2] ^= 1; assert(!fun_blob_unpack(0x46554E31u, 3, buf, n, out, 8));
    assert(!fun_blob_pack(1, 1, data, 8, buf, 10));
    assert(fun_weekday(fun_local_day(epoch(2026, 12, 6), 8 * 3600)) == 0);   /* Sunday */
    assert(fun_local_day(epoch(2026, 12, 6) - 1, 8 * 3600) == fun_local_day(epoch(2026, 12, 6), 0));
    char t[16] = "  ab c \n"; fun_trim(t); assert(!strcmp(t, "ab c"));
    char u[5]; fun_copy_utf8(u, sizeof u, "a\xe1\xbb\x87x"); assert(!strcmp(u, "a\xe1\xbb\x87"));
    fun_copy_utf8(u, 4, "a\xe1\xbb\x87x"); assert(!strcmp(u, "a"));
}

static void test_sudoku(void) {
    for (int level = 0; level < 3; ++level) for (uint32_t seed = 1; seed <= 6; ++seed) {
        uint8_t p[81], s[81], p2[81], s2[81];
        int clues = sudoku_generate(seed * 7919u + (uint32_t)level, (sudoku_level_t)level, p, s);
        check_valid_full(s);
        int n = 0;
        for (int i = 0; i < 81; ++i) { if (p[i]) { n++; assert(p[i] == s[i]); } }
        assert(n == clues);
        assert(clues <= (level == 0 ? 38 : level == 1 ? 34 : 30));
        assert(sudoku_count_solutions(p, 2) == 1);
        sudoku_generate(seed * 7919u + (uint32_t)level, (sudoku_level_t)level, p2, s2);   /* deterministic */
        assert(!memcmp(p, p2, 81) && !memcmp(s, s2, 81));
    }
    uint8_t empty[81] = {0}; assert(sudoku_count_solutions(empty, 2) == 2);
    uint8_t bad[81] = {0}; bad[0] = 5; bad[8] = 5; assert(sudoku_count_solutions(bad, 2) == 0);
    assert(sudoku_conflict(bad, 0) && sudoku_conflict(bad, 8) && !sudoku_conflict(bad, 1));
    bad[8] = 0; bad[10] = 5; assert(sudoku_conflict(bad, 10));      /* same box */
    static sudoku_game_t g;
    sudoku_new_game(&g, 42, SUDOKU_MEDIUM);
    assert(sudoku_game_valid(&g) && !g.solved && !g.given[g.selected]);
    int sel = g.selected;
    g.notes_mode = 1; assert(sudoku_input(&g, 3)); assert(g.notes[sel] == (1u << 3)); assert(sudoku_input(&g, 3)); assert(!g.notes[sel]);
    sudoku_input(&g, 4);
    g.notes_mode = 0; assert(sudoku_input(&g, g.solution[sel])); assert(!g.notes[sel]);
    assert(!sudoku_input(&g, g.solution[sel]));                       /* unchanged */
    for (int i = 0; i < 81; ++i) if (!g.given[i] && g.cell[i] != g.solution[i]) { g.selected = (uint8_t)i; sudoku_input(&g, g.solution[i]); }
    assert(g.solved && sudoku_is_solved(&g));
    assert(!sudoku_input(&g, 0));                                     /* locked when solved */
    for (int i = 0; i < 81; ++i) if (g.given[i]) { g.selected = (uint8_t)i; break; }
    g.solved = 0; assert(!sudoku_input(&g, 1));                       /* clue cannot change */
    g.level = 9; assert(!sudoku_game_valid(&g));
}

static int count_mines(const ms_t *m) { int n = 0; for (int i = 0; i < m->w * m->h; ++i) n += !!(m->cell[i] & MS_MINE); return n; }
static void test_mines(void) {
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        static ms_t m;
        int side = seed % 2 ? 9 : 16, mines = side == 9 ? 10 : 40;
        assert(ms_new(&m, side, side, mines, seed));
        int x = (int)(seed % (uint32_t)side), y = (int)((seed / 3) % (uint32_t)side);
        int opened = ms_open(&m, x, y);
        assert(m.state == MS_PLAYING || m.state == MS_WON);
        assert(count_mines(&m) == mines);
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int nx = x + dx, ny = y + dy;
            if (nx >= 0 && ny >= 0 && nx < side && ny < side) assert(!(m.cell[ny * side + nx] & MS_MINE));
        }
        assert(opened >= 4);                                          /* the first tap is a zero: opens an area */
        int open_n = 0;
        for (int i = 0; i < side * side; ++i) if (m.cell[i] & MS_OPEN) {
            open_n++; assert(!(m.cell[i] & MS_MINE));
            if (!(m.cell[i] & MS_COUNT)) {                            /* flood fill: every neighbour of an open zero is open */
                int cx = i % side, cy = i / side;
                for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                    int nx = cx + dx, ny = cy + dy;
                    if (nx >= 0 && ny >= 0 && nx < side && ny < side) assert(m.cell[ny * side + nx] & MS_OPEN);
                }
            }
        }
        assert(open_n == opened && m.opened == opened);
        assert(!ms_open(&m, x, y));
    }
    static ms_t m;
    assert(!ms_new(&m, 9, 9, 73, 1) && !ms_new(&m, 17, 9, 10, 1));
    ms_new(&m, 9, 9, 10, 77);
    assert(ms_flag(&m, 0, 0) && m.flags == 1 && !ms_open(&m, 0, 0) && ms_flag(&m, 0, 0) && m.flags == 0);
    ms_open(&m, 4, 4);
    for (int i = 0; i < 81; ++i) if (!(m.cell[i] & (MS_MINE | MS_OPEN))) ms_open(&m, i % 9, i / 9);
    assert(m.state == MS_WON && m.opened == 71 && !ms_flag(&m, 0, 0));
    ms_new(&m, 9, 9, 10, 78); ms_open(&m, 0, 0);
    int mine = -1; for (int i = 0; i < 81; ++i) if (m.cell[i] & MS_MINE) { mine = i; break; }
    assert(ms_open(&m, mine % 9, mine / 9) == 1 && m.state == MS_LOST && m.boom == mine);
    assert(ms_valid(&m)); m.w = 40; assert(!ms_valid(&m));
}

static void test_caro(void) {
    const int dirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
    for (int d = 0; d < 4; ++d) {
        caro_t g; caro_new(&g);
        int sx = 5, sy = 7;
        for (int k = 0; k < 5; ++k) {
            assert(caro_play(&g, (sy + k * dirs[d][1]) * CARO_N + sx + k * dirs[d][0]));
            if (k < 4) { assert(!g.winner); assert(caro_play(&g, k)); }        /* O plays on the top row */
        }
        assert(g.winner == CARO_X);
        assert(g.win_from == sy * CARO_N + sx && g.win_to == (sy + 4 * dirs[d][1]) * CARO_N + sx + 4 * dirs[d][0]);
        assert(!caro_play(&g, 200));                                  /* game over */
    }
    caro_t g; caro_new(&g);
    assert(caro_ai_move(&g, CARO_O) == 7 * CARO_N + 7);               /* empty board: centre */
    /* AI takes its own five before blocking */
    caro_new(&g);
    for (int k = 0; k < 4; ++k) { g.b[10 * CARO_N + 3 + k] = CARO_O; g.b[2 * CARO_N + 3 + k] = CARO_X; }
    g.moves = 8; g.turn = CARO_O;
    int mv = caro_ai_move(&g, CARO_O);
    assert(mv == 10 * CARO_N + 2 || mv == 10 * CARO_N + 7);
    /* blocks a closed four X X X X _ */
    caro_new(&g);
    g.b[5 * CARO_N + 0] = CARO_X; g.b[5 * CARO_N + 1] = CARO_X; g.b[5 * CARO_N + 2] = CARO_X; g.b[5 * CARO_N + 3] = CARO_X;
    g.b[9 * CARO_N + 9] = CARO_O; g.b[9 * CARO_N + 10] = CARO_O; g.b[12 * CARO_N + 12] = CARO_O; g.moves = 7;
    assert(caro_ai_move(&g, CARO_O) == 5 * CARO_N + 4);
    /* blocks one end of an open four _ X X X X _ */
    caro_new(&g);
    for (int k = 0; k < 4; ++k) g.b[(4 + k) * CARO_N + 6] = CARO_X;
    g.b[0] = CARO_O; g.b[14] = CARO_O; g.b[224] = CARO_O; g.moves = 7;
    mv = caro_ai_move(&g, CARO_O);
    assert(mv == 3 * CARO_N + 6 || mv == 8 * CARO_N + 6);
    /* blocks a broken four X X _ X X */
    caro_new(&g);
    g.b[7 * CARO_N + 3] = g.b[7 * CARO_N + 4] = g.b[7 * CARO_N + 6] = g.b[7 * CARO_N + 7] = CARO_X;
    g.b[0] = g.b[14] = g.b[224] = CARO_O; g.moves = 7;
    assert(caro_ai_move(&g, CARO_O) == 7 * CARO_N + 5);
    /* blocks an open three _ X X X _ on a diagonal */
    caro_new(&g);
    for (int k = 0; k < 3; ++k) g.b[(6 + k) * CARO_N + 6 + k] = CARO_X;
    g.b[6 * CARO_N + 8] = CARO_O; g.b[14 * CARO_N + 0] = CARO_O; g.moves = 5;
    mv = caro_ai_move(&g, CARO_O);
    assert(mv == 5 * CARO_N + 5 || mv == 9 * CARO_N + 9);
    /* full board without five is a draw */
    caro_new(&g);
    for (int i = 0; i < CARO_CELLS - 1; ++i) g.b[i] = (uint8_t)(((i % CARO_N) / 2 + (i / CARO_N)) % 2 ? CARO_X : CARO_O);
    g.moves = CARO_CELLS - 1; g.turn = CARO_X;
    assert(caro_play(&g, CARO_CELLS - 1) && (g.winner == 3 || g.winner == CARO_X));
    g.turn = 7; assert(!caro_valid(&g));
}

static void test_pomodoro(void) {
    pomo_t p; pomo_init(&p);
    int64_t t0 = epoch(2026, 12, 7) + 9 * 3600;
    assert(p.work_min == 25 && p.break_min == 5 && p.long_min == 15 && p.per_long == 4);
    pomo_start(&p, t0);
    assert(p.phase == POMO_WORK && pomo_remaining(&p, t0) == 1500 && pomo_display_minutes(&p, t0) == 25);
    assert(pomo_display_minutes(&p, t0 + 1) == 25 && pomo_display_minutes(&p, t0 + 60) == 24 && pomo_display_minutes(&p, t0 + 1499) == 1);
    assert(!pomo_advance(&p, t0 + 1499) && p.phase == POMO_WORK);
    assert(pomo_advance(&p, t0 + 1500) == 1 && p.phase == POMO_BREAK && p.cycles == 1 && pomo_remaining(&p, t0 + 1500) == 300);
    /* pause 10 minutes in the break, then resume: the break keeps its remaining time */
    pomo_pause(&p, t0 + 1600);
    assert(p.paused && pomo_remaining(&p, t0 + 9999) == 200 && !pomo_advance(&p, t0 + 9999));
    pomo_resume(&p, t0 + 2200);
    assert(!p.paused && pomo_remaining(&p, t0 + 2200) == 200);
    assert(pomo_advance(&p, t0 + 2400) == 1 && p.phase == POMO_WORK);
    /* sleep through work 2, break 2, work 3, break 3 and 100 s of work 4: chained from scheduled ends */
    int64_t w2 = t0 + 2400;
    int64_t wake = w2 + 2 * 1500 + 2 * 300 + 100;
    assert(pomo_advance(&p, wake) == 4);
    assert(p.phase == POMO_WORK && p.cycles == 3 && pomo_remaining(&p, wake) == 1400);
    /* fourth work ends: long break, then the set ends (idle, cycles kept for the end screen) */
    assert(pomo_advance(&p, wake + 1400) == 1 && p.phase == POMO_LONG && p.cycles == 4 && pomo_remaining(&p, wake + 1400) == 900);
    assert(pomo_advance(&p, wake + 1400 + 86400) == 1 && p.phase == POMO_IDLE && p.cycles == 4);
    assert(!pomo_advance(&p, wake + 999999) && pomo_remaining(&p, wake) == 0);
    /* skip: a skipped work phase is not counted */
    pomo_start(&p, t0); pomo_skip(&p, t0 + 10); assert(p.phase == POMO_BREAK && p.cycles == 0 && pomo_remaining(&p, t0 + 10) == 300);
    pomo_stop(&p); assert(p.phase == POMO_IDLE && !p.cycles);
    assert(pomo_adjust(&p, 0, 5) && p.work_min == 30); assert(!pomo_adjust(&p, 1, -10) || p.break_min == 1);
    p.work_min = 90; assert(!pomo_adjust(&p, 0, 5));
    p.work_min = 0; p.phase = 9; p.per_long = 0; pomo_sanitize(&p); assert(p.work_min == 1 && p.phase == POMO_IDLE && p.per_long == 4);
}

static void test_habit(void) {
    static habit_list_t l;
    int32_t jan30 = fun_local_day(epoch(2026, 1, 30) + 3600, 8 * 3600);
    habit_init(&l, jan30);
    assert(habit_add(&l, "  \xc4\x90\xe1\xbb\x8d""c s\xc3\xa1""ch ", jan30) && !strcmp(l.items[0].name, "\xc4\x90\xe1\xbb\x8d""c s\xc3\xa1""ch"));
    assert(!habit_add(&l, "   ", jan30));
    for (int i = 1; i < HABIT_MAX; ++i) { char n[8]; snprintf(n, sizeof n, "h%d", i); assert(habit_add(&l, n, jan30)); }
    assert(!habit_add(&l, "extra", jan30) && l.count == HABIT_MAX);
    /* Jan 30, Jan 31, Feb 1, Feb 2 across the month boundary */
    for (int k = 0; k < 4; ++k) { int32_t d = jan30 + k; habit_sync(&l, d); assert(habit_toggle(&l, 0, d, d)); }
    int32_t feb2 = fun_local_day(epoch(2026, 2, 2) + 3600, 8 * 3600);
    assert(feb2 == jan30 + 3 && habit_streak(&l, 0, feb2) == 4);
    /* Feb 3 not done yet: the streak still counts through yesterday; done on Feb 4 only breaks it */
    assert(habit_streak(&l, 0, feb2 + 1) == 4);
    assert(habit_toggle(&l, 0, feb2 + 2, feb2 + 2) && habit_streak(&l, 0, feb2 + 2) == 1);
    assert(habit_toggle(&l, 0, feb2 + 1, feb2 + 2) && habit_streak(&l, 0, feb2 + 2) == 6);   /* fill the gap back in */
    assert(!habit_toggle(&l, 0, feb2 + 3, feb2 + 2));                  /* future */
    assert(!habit_toggle(&l, 0, feb2 + 2 - HABIT_HISTORY, feb2 + 2));  /* older than the history */
    /* year boundary: Dec 30 .. Jan 2 */
    int32_t dec30 = fun_local_day(epoch(2026, 12, 30), 8 * 3600);
    habit_sync(&l, dec30);
    assert(!habit_done(&l, 0, feb2, dec30) && habit_streak(&l, 0, dec30) == 0);
    for (int k = 0; k < 4; ++k) assert(habit_toggle(&l, 1, dec30 + k, dec30 + k));
    assert(habit_streak(&l, 1, dec30 + 3) == 4 && habit_done(&l, 1, dec30, dec30 + 3));
    /* clock moved back a day: history kept */
    habit_sync(&l, dec30 + 2); assert(habit_streak(&l, 1, dec30 + 3) == 4);
    /* 64-day cap and removal */
    for (int k = 0; k < 70; ++k) habit_toggle(&l, 2, dec30 + 3 + k, dec30 + 3 + k);
    assert(habit_streak(&l, 2, dec30 + 72) == HABIT_HISTORY);
    assert(habit_remove(&l, 0) && l.count == HABIT_MAX - 1 && !strcmp(l.items[0].name, "h1") && !habit_remove(&l, 9));
    l.count = 200; assert(!habit_sanitize(&l) && l.count == HABIT_MAX);
}

static void test_todo(void) {
    static todo_list_t l, back; uint8_t rec[sizeof(todo_list_t) + FUN_BLOB_HEADER];
    todo_init(&l);
    assert(!todo_add(&l, "") && !todo_add(&l, " \t "));
    char longtext[200]; memset(longtext, 'a', sizeof longtext); longtext[199] = 0;
    memcpy(longtext + 61, "\xe1\xbb\x87", 3);                       /* a 3-byte letter across the cut */
    assert(todo_add(&l, longtext) && strlen(l.items[0].text) == 61);
    for (int i = 1; i < TODO_MAX; ++i) { char t[24]; snprintf(t, sizeof t, "Vi\xe1\xbb\x87""c %d", i); assert(todo_add(&l, t)); }
    assert(!todo_add(&l, "full") && l.count == TODO_MAX);
    assert(todo_toggle(&l, 3) && todo_toggle(&l, 5) && todo_open_count(&l) == TODO_MAX - 2 && !todo_toggle(&l, 30));
    size_t n = fun_blob_pack(0x544F4430u, 1, &l, sizeof l, rec, sizeof rec);
    assert(n && fun_blob_unpack(0x544F4430u, 1, rec, n, &back, sizeof back) && todo_sanitize(&back));
    assert(back.count == TODO_MAX && back.items[3].done && !strcmp(back.items[7].text, "Vi\xe1\xbb\x87""c 7"));
    assert(todo_clear_done(&back) == 2 && back.count == TODO_MAX - 2 && !strcmp(back.items[3].text, "Vi\xe1\xbb\x87""c 4"));
    assert(todo_remove(&back, 0) && back.count == TODO_MAX - 3 && !todo_remove(&back, -1));
    back.count = 99; back.items[0].done = 7; assert(!todo_sanitize(&back) && back.count == TODO_MAX && back.items[0].done == 1);
}

int main(void) {
    test_blob(); test_sudoku(); test_mines(); test_caro(); test_pomodoro(); test_habit(); test_todo();
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        src = Path(d) / 't.c'; src.write_text(C)
        srcs = [str(FUN / n) for n in ('fun_blob.c', 'sudoku_gen.c', 'minesweeper.c', 'caro_ai.c', 'pomodoro.c', 'habit.c', 'todo.c')]
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(FUN), str(src), *srcs, '-o', str(Path(d) / 't')], check=True)
        res = subprocess.run([str(Path(d) / 't')], capture_output=True, text=True, timeout=120)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stderr[-3000:]
    print('PASS: tools/games logic: records, Sudoku unique puzzles, Minesweeper first tap + flood fill, Caro wins + AI blocks, Pomodoro across sleep, habit streaks, to-do limits')

if __name__ == '__main__':
    run()
