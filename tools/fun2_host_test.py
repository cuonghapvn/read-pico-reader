#!/usr/bin/env python3
"""vi profile wave 5b-1: pure logic of the second games batch in main/fun/ under ASan/UBSan: Nonogram (line solver,
generated puzzles for 5/8/10 fully solved by line logic and unique by brute force on 5x5, ambiguous grids rejected,
tap/cross/solved), Sea Battle (random fleets valid with no touching, placement rules, AI never fires twice at a cell
and sinks a fleet within a bound, player shots), Tic Tac Toe (exhaustive: "Khó" never loses whoever starts, starter
alternates, "Dễ" plays legal moves), 2048 (slide/merge rules, no double merge, spawn only after a changed move, undo,
game over, best kept) and dice (range, total, distribution, seed determinism)."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FUN = ROOT / 'main/fun'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fun_blob.h"
#include "nonogram.h"
#include "seabattle.h"
#include "tictactoe.h"
#include "g2048.h"
#include "dice.h"

/* ---------- Nonogram ---------- */
static int brute_rows(int n, uint8_t rc[][NG_MAX_CLUES], const uint8_t *rk, uint8_t cc[][NG_MAX_CLUES], const uint8_t *ck,
                      uint8_t *grid, int row, int limit) {
    if (row == n) {
        for (int c = 0; c < n; ++c) {
            uint8_t cl[NG_MAX_CLUES]; int k = ng_line_clues(grid + c, n, n, cl);
            if (k != ck[c] || memcmp(cl, cc[c], (size_t)k)) return 0;
        }
        return 1;
    }
    int found = 0;
    for (int p = 0; p < (1 << n) && found < limit; ++p) {
        for (int j = 0; j < n; ++j) grid[row * n + j] = (uint8_t)(p >> j & 1);
        uint8_t cl[NG_MAX_CLUES]; int k = ng_line_clues(grid + row * n, n, 1, cl);
        if (k != rk[row] || memcmp(cl, rc[row], (size_t)k)) continue;
        found += brute_rows(n, rc, rk, cc, ck, grid, row + 1, limit - found);
    }
    return found;
}
static int count_solutions(int n, const uint8_t *sol) {
    uint8_t rc[NG_MAX][NG_MAX_CLUES], cc[NG_MAX][NG_MAX_CLUES], rk[NG_MAX], ck[NG_MAX], grid[NG_MAX * NG_MAX];
    for (int i = 0; i < n; ++i) { rk[i] = (uint8_t)ng_line_clues(sol + i * n, n, 1, rc[i]); ck[i] = (uint8_t)ng_line_clues(sol + i, n, n, cc[i]); }
    return brute_rows(n, rc, rk, cc, ck, grid, 0, 2);
}
static void test_nonogram(void) {
    uint8_t line[10], cl[NG_MAX_CLUES];
    uint8_t c3[1] = {3}, c5[1] = {5}, c11[2] = {1, 1};
    memset(line, 0, 5); assert(ng_line_solve(c3, 1, line, 5) == 1 && line[2] == NG_FILL);
    memset(line, 0, 5); assert(ng_line_solve(c5, 1, line, 5) == 5);
    memset(line, 0, 5); assert(ng_line_solve(NULL, 0, line, 5) == 5 && line[0] == NG_CROSS && line[4] == NG_CROSS);
    memset(line, 0, 5); line[2] = NG_CROSS; assert(ng_line_solve(c3, 1, line, 5) == -1);
    memset(line, 0, 3); assert(ng_line_solve(c11, 2, line, 3) == 3 && line[0] == NG_FILL && line[1] == NG_CROSS && line[2] == NG_FILL);
    memset(line, 0, 5); line[0] = NG_FILL; assert(ng_line_solve(c3, 1, line, 5) == 4 && line[2] == NG_FILL && line[3] == NG_CROSS);
    uint8_t row[10] = {1, 1, 0, 1, 0, 1, 1, 1, 0, 1};
    assert(ng_line_clues(row, 10, 1, cl) == 4 && cl[0] == 2 && cl[1] == 1 && cl[2] == 3 && cl[3] == 1);
    /* an ambiguous grid (two filled cells on a diagonal) is not line-solvable */
    uint8_t amb[25] = {0}, grid[100]; amb[0] = 1; amb[6] = 1;
    assert(count_solutions(5, amb) == 2 && ng_logic_solve(5, amb, grid) == 0);
    /* line-solvable implies unique, on random 5x5 grids */
    uint32_t rng = 99; int solvable = 0;
    for (int t = 0; t < 400; ++t) {
        uint8_t s[25]; for (int i = 0; i < 25; ++i) s[i] = fun_rand_below(&rng, 100) < 55;
        if (ng_logic_solve(5, s, grid) == 1) { solvable++; assert(count_solutions(5, s) == 1); }
    }
    assert(solvable > 50);
    static const int sides[3] = {5, 8, 10};
    int max_tries = 0;
    for (int si = 0; si < 3; ++si) for (uint32_t seed = 1; seed <= 40; ++seed) {
        static ng_t g, g2;
        int n = sides[si];
        assert(ng_generate(&g, n, seed * 2654435761u));
        assert(g.n == n && ng_valid(&g));
        assert(ng_logic_solve(n, g.sol, grid) == 1);
        for (int i = 0; i < n * n; ++i) assert((grid[i] == NG_FILL) == (g.sol[i] == 1));
        if (n == 5) assert(count_solutions(5, g.sol) == 1);
        int filled = 0; for (int i = 0; i < n * n; ++i) filled += g.sol[i];
        assert(filled >= n * n / 4 && filled < n * n);                  /* not trivial */
        if (g.tries > max_tries) max_tries = g.tries;
        ng_generate(&g2, n, seed * 2654435761u); assert(!memcmp(g.sol, g2.sol, sizeof g.sol));   /* deterministic */
        assert(ng_clues(&g, 0, true, cl) == ng_line_clues(g.sol, n, n, cl));
    }
    assert(max_tries < 400);
    static ng_t g;
    assert(!ng_generate(&g, 4, 1) && !ng_generate(&g, 11, 1));
    ng_generate(&g, 5, 7);
    int first_empty = -1; for (int i = 0; i < 25; ++i) if (!g.sol[i]) { first_empty = i; break; }
    g.cross_mode = 1; assert(ng_tap(&g, first_empty) && g.cell[first_empty] == NG_CROSS);
    assert(ng_tap(&g, first_empty) && g.cell[first_empty] == NG_UNKNOWN);
    g.cross_mode = 0; assert(ng_tap(&g, first_empty) && g.cell[first_empty] == NG_FILL && !g.solved);
    ng_tap(&g, first_empty);
    for (int i = 0; i < 25; ++i) if (g.sol[i]) ng_tap(&g, i);
    assert(g.solved && !ng_tap(&g, 0) && !ng_tap(&g, 99));
    g.cell[0] = 7; assert(!ng_valid(&g));
}

/* ---------- Sea Battle ---------- */
static void check_fleet(const sb_board_t *b) {
    int cells = 0;
    assert(b->placed == SB_FLEET);
    for (int i = 0; i < SB_CELLS; ++i) if (b->ship[i]) {
        cells++;
        int x = i % SB_N, y = i / SB_N;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int nx = x + dx, ny = y + dy;
            if (nx >= 0 && ny >= 0 && nx < SB_N && ny < SB_N) { uint8_t o = b->ship[ny * SB_N + nx]; assert(!o || o == b->ship[i]); }
        }
    }
    assert(cells == 17);
    for (int s = 0; s < SB_FLEET; ++s) {
        int n = 0; for (int i = 0; i < SB_CELLS; ++i) n += b->ship[i] == s + 1;
        assert(n == sb_lengths[s]);
    }
}
static void test_seabattle(void) {
    static sb_board_t b;
    memset(&b, 0, sizeof b);
    assert(!sb_can_place(&b, 6, 0, 5, 0) && sb_can_place(&b, 5, 0, 5, 0) && !sb_can_place(&b, 0, 6, 5, 1) && !sb_can_place(&b, -1, 0, 2, 0));
    assert(sb_place(&b, 0, 0, 0));                                      /* 5 long, row 0 */
    assert(!sb_place(&b, 0, 1, 0) && !sb_place(&b, 5, 1, 1));           /* touching side / corner */
    assert(sb_place(&b, 0, 2, 0) && b.placed == 2 && b.ship[2 * SB_N + 3] == 2);
    assert(sb_fire(&b, 0) == 1 && sb_fire(&b, 0) == -1 && sb_fire(&b, 99) == 0 && sb_fire(&b, 100) == -1);
    for (int k = 1; k < 4; ++k) assert(sb_fire(&b, k) == 1);
    assert(!sb_cell_sunk(&b, 0) && sb_fire(&b, 4) == 2 && b.sunk == 1 && sb_cell_sunk(&b, 2));
    int max_shots = 0; long sum = 0;
    for (uint32_t seed = 1; seed <= 500; ++seed) {
        static sb_game_t g;
        sb_new(&g, seed * 40503u);
        check_fleet(&g.cpu);
        assert(g.phase == SB_PLACE && sb_valid(&g));
        if (seed % 2) sb_random_me(&g);
        else {
            g.vert = 1;                                                  /* place by hand in columns 0, 2, 4, 6, 8 */
            for (int s = 0; s < SB_FLEET; ++s) { assert(g.phase == SB_PLACE); assert(sb_place_next(&g, s * 2, (int)(seed % 4))); }
        }
        assert(g.phase == SB_PLAY && !sb_place_next(&g, 9, 9));
        check_fleet(&g.me);
        uint8_t seen[SB_CELLS] = {0};
        while (g.phase == SB_PLAY) {
            int c = sb_ai_turn(&g);
            assert(c >= 0 && c < SB_CELLS && !seen[c]); seen[c] = 1;
            assert(sb_valid(&g));
        }
        assert(g.phase == SB_LOST && g.me.sunk == SB_FLEET);
        if (g.cpu_shots > max_shots) max_shots = g.cpu_shots;
        sum += g.cpu_shots;
        /* player shots */
        sb_new(&g, seed); sb_random_me(&g);
        int c0 = 0; assert(sb_player_fire(&g, c0) && !sb_player_fire(&g, c0) && g.cpu_shots == 1);
        for (int i = 0; i < SB_CELLS && g.phase == SB_PLAY; ++i) if (g.cpu.ship[i] && !g.cpu.shot[i]) sb_player_fire(&g, i);
        assert(g.phase == SB_WON || g.phase == SB_LOST);
    }
    printf("seabattle AI: max %d shots, mean %.1f\n", max_shots, sum / 500.0);
    assert(max_shots <= 85 && sum / 500.0 < 60.0);                 /* measured: max 72, mean 52.8 */
    static sb_game_t g; sb_new(&g, 3); g.ai_sp = 200; assert(!sb_valid(&g));
}

/* ---------- Tic Tac Toe ---------- */
static long explore(const ttt_t *g) {
    long leaves = 0;
    for (int i = 0; i < 9; ++i) {
        ttt_t t = *g;
        if (!ttt_play(&t, i)) continue;
        assert(ttt_valid(&t));
        if (t.winner) { assert(t.winner != TTT_HUMAN); leaves++; }
        else leaves += explore(&t);
    }
    return leaves;
}
static void test_tictactoe(void) {
    uint8_t b[9] = {1, 1, 0, 2, 2, 0, 0, 0, 0};
    assert(ttt_best_move(b, TTT_CPU) == 5);                            /* win first */
    uint8_t b2[9] = {1, 1, 0, 0, 2, 0, 0, 0, 0};
    assert(ttt_best_move(b2, TTT_CPU) == 2);                           /* block */
    uint8_t b3[9] = {1, 1, 1, 2, 2, 0, 0, 0, 0};
    assert(ttt_winner(b3) == TTT_HUMAN && ttt_best_move(b3, TTT_CPU) == -1);
    uint8_t d[9] = {1, 2, 1, 1, 2, 2, 2, 1, 1}; assert(ttt_winner(d) == TTT_DRAW);
    ttt_t g; ttt_init(&g, 5);
    assert(g.starter == TTT_HUMAN && g.moves == 0 && g.turn == TTT_HUMAN);
    assert(explore(&g) > 0);                                           /* human starts: never loses */
    ttt_new(&g);
    assert(g.starter == TTT_CPU && g.moves == 1 && g.turn == TTT_HUMAN);
    assert(explore(&g) > 0);                                           /* device starts: never loses */
    ttt_new(&g); assert(g.starter == TTT_HUMAN);
    /* easy mode: legal, finishes, tallies count once per game */
    g.hard = 0;
    uint32_t rng = 11;
    for (int game = 0; game < 300; ++game) {
        ttt_new(&g);
        while (!g.winner) { int i = (int)fun_rand_below(&rng, 9); if (!g.b[i]) assert(ttt_play(&g, i)); else assert(!ttt_play(&g, i)); }
        assert(!ttt_play(&g, 0) && ttt_valid(&g));
    }
    assert(g.wins + g.losses + g.draws == 300 && g.wins > 0);
    g.turn = 9; assert(!ttt_valid(&g));
}

/* ---------- 2048 ---------- */
static void set_row(uint8_t c[16], int r, int a, int b, int x, int y) { c[r * 4] = (uint8_t)a; c[r * 4 + 1] = (uint8_t)b; c[r * 4 + 2] = (uint8_t)x; c[r * 4 + 3] = (uint8_t)y; }
static int tiles(const uint8_t c[16]) { int n = 0; for (int i = 0; i < 16; ++i) n += !!c[i]; return n; }
static void test_2048(void) {
    uint8_t c[16] = {0}; uint32_t gain = 0;
    set_row(c, 0, 1, 1, 2, 0);
    assert(g2048_slide(c, G2048_LEFT, &gain) && c[0] == 2 && c[1] == 2 && !c[2] && gain == 4);     /* 2 2 4 -> 4 4, no 8 */
    memset(c, 0, 16); gain = 0; set_row(c, 1, 1, 1, 1, 1);
    assert(g2048_slide(c, G2048_LEFT, &gain) && c[4] == 2 && c[5] == 2 && !c[6] && gain == 8);
    memset(c, 0, 16); gain = 0; set_row(c, 2, 0, 1, 0, 1);
    assert(g2048_slide(c, G2048_RIGHT, &gain) && c[11] == 2 && !c[10] && !c[9] && gain == 4);
    memset(c, 0, 16); gain = 0; set_row(c, 0, 3, 3, 3, 0);
    assert(g2048_slide(c, G2048_RIGHT, &gain) && c[3] == 4 && c[2] == 3 && !c[1] && gain == 16);   /* merges at the far end first */
    memset(c, 0, 16); gain = 0; c[0] = 1; c[4] = 1; c[8] = 2; c[12] = 2;
    assert(g2048_slide(c, G2048_DOWN, &gain) && c[12] == 3 && c[8] == 2 && !c[4] && gain == 12);
    memset(c, 0, 16); gain = 0; c[12] = 5; c[8] = 5;
    assert(g2048_slide(c, G2048_UP, &gain) && c[0] == 6 && !c[4] && gain == 64);
    memset(c, 0, 16); set_row(c, 0, 1, 2, 3, 4); gain = 0;
    assert(!g2048_slide(c, G2048_LEFT, &gain) && gain == 0);
    uint8_t full[16];
    for (int i = 0; i < 16; ++i) full[i] = (uint8_t)((i + i / 4) % 2 ? 1 : 2);
    assert(!g2048_can_move(full)); full[0] = 0; assert(g2048_can_move(full));
    static g2048_t g;
    memset(&g, 0, sizeof g);
    g2048_new(&g, 21); assert(tiles(g.c) == 2 && g2048_valid(&g) && !g.can_undo);
    /* a move that changes nothing spawns nothing */
    memset(g.c, 0, 16); g.c[0] = 1; g.c[1] = 2;
    assert(!g2048_move(&g, G2048_LEFT) && tiles(g.c) == 2 && g.moves == 0 && !g.can_undo);
    assert(g2048_move(&g, G2048_RIGHT) && tiles(g.c) == 3 && g.moves == 1 && g.can_undo);
    assert(g2048_undo(&g) && g.c[0] == 1 && g.c[1] == 2 && tiles(g.c) == 2 && !g2048_undo(&g));
    uint32_t rng = 5;
    for (int t = 0; t < 2000 && !g.over; ++t) {
        uint8_t before[16]; memcpy(before, g.c, 16);
        int merges_before = tiles(before);
        uint32_t s0 = g.score;
        bool moved = g2048_move(&g, (int)fun_rand_below(&rng, 4));
        if (moved) { assert(tiles(g.c) <= merges_before + 1 && g.score >= s0 && g.best >= g.score); }
        else assert(!memcmp(before, g.c, 16));
        for (int i = 0; i < 16; ++i) assert(g.c[i] <= 17);
    }
    assert(g.over && !g2048_move(&g, G2048_LEFT));
    uint32_t best = g.best; assert(best > 0);
    g2048_new(&g, 22); assert(g.best == best && g.score == 0 && !g.over);
    g.c[3] = 30; assert(!g2048_valid(&g));
}

/* ---------- dice ---------- */
static void test_dice(void) {
    dice_t d, d2; dice_init(&d, 1234); dice_init(&d2, 1234);
    assert(d.count == 2 && !d.rolled && dice_valid(&d));
    assert(!dice_set_count(&d, 0) && !dice_set_count(&d, 7) && dice_set_count(&d, 6) && dice_set_count(&d2, 6));
    long faces[7] = {0};
    for (int r = 0; r < 60000; ++r) {
        dice_roll(&d); dice_roll(&d2);
        int t = 0; for (int i = 0; i < 6; ++i) { assert(d.val[i] >= 1 && d.val[i] <= 6); faces[d.val[i]]++; t += d.val[i]; }
        assert(t == d.total && t >= 6 && t <= 36 && !memcmp(d.val, d2.val, 6));
    }
    for (int f = 1; f <= 6; ++f) assert(faces[f] > 57000 && faces[f] < 63000);
    assert(d.rolls == 60000 && dice_valid(&d));
    dice_set_count(&d, 1); assert(!d.rolled && d.total == 0);
    dice_roll(&d); assert(d.total == d.val[0]);
    d.total = 99; assert(!dice_valid(&d));
}

int main(void) {
    test_nonogram(); test_seabattle(); test_tictactoe(); test_2048(); test_dice();
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        src = Path(d) / 't.c'; src.write_text(C)
        srcs = [str(FUN / n) for n in ('fun_blob.c', 'nonogram.c', 'seabattle.c', 'tictactoe.c', 'g2048.c', 'dice.c')]
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(FUN), str(src), *srcs, '-o', str(Path(d) / 't')], check=True)
        res = subprocess.run([str(Path(d) / 't')], capture_output=True, text=True, timeout=300)
        assert res.returncode == 0 and res.stdout.strip().endswith('ok'), res.stdout[-500:] + res.stderr[-3000:]
        print(res.stdout.strip().splitlines()[0])
    print('PASS: games batch 2 logic: Nonogram line-logic unique puzzles, Sea Battle fleets + AI, Tic Tac Toe never loses, 2048 merge rules, dice')

if __name__ == '__main__':
    run()
