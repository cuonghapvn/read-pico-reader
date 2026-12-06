/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Caro, see caro_ai.h. */
#include "caro_ai.h"
#include <string.h>

static const int DX[4] = {1, 0, 1, 1}, DY[4] = {0, 1, 1, -1};

void caro_new(caro_t *g) { memset(g, 0, sizeof(*g)); g->turn = CARO_X; g->last = g->win_from = g->win_to = -1; }
bool caro_valid(caro_t *g) {
    int n = 0;
    for (int i = 0; i < CARO_CELLS; ++i) { if (g->b[i] > CARO_O) return false; n += g->b[i] != CARO_EMPTY; }
    if (g->turn != CARO_X && g->turn != CARO_O) return false;
    if (g->winner > 3) return false;
    if (g->last < -1 || g->last >= CARO_CELLS) g->last = -1;
    if (g->mode > CARO_TWO_PLAYERS) g->mode = CARO_VS_AI;
    bool hist_ok = g->hist_n <= CARO_HISTORY;
    for (int k = 0; hist_ok && k < g->hist_n; ++k) hist_ok = g->hist[k] >= 0 && g->hist[k] < CARO_CELLS && g->b[g->hist[k]];
    if (!hist_ok) g->hist_n = 0;              /* keep the board, drop a broken history */
    g->moves = (uint16_t)n;
    return true;
}
static int run(const uint8_t *b, int x, int y, int dx, int dy, uint8_t who, int *end) {
    int n = 0;
    for (x += dx, y += dy; x >= 0 && y >= 0 && x < CARO_N && y < CARO_N && b[y * CARO_N + x] == who; x += dx, y += dy) n++;
    if (end) *end = (x >= 0 && y >= 0 && x < CARO_N && y < CARO_N) ? y * CARO_N + x : -1;
    return n;
}
bool caro_five_at(const uint8_t b[CARO_CELLS], int index, int16_t *from, int16_t *to) {
    uint8_t who = b[index];
    if (who == CARO_EMPTY) return false;
    int x = index % CARO_N, y = index / CARO_N;
    for (int d = 0; d < 4; ++d) {
        int a = run(b, x, y, DX[d], DY[d], who, NULL), c = run(b, x, y, -DX[d], -DY[d], who, NULL);
        if (a + c + 1 >= 5) {
            if (from) *from = (int16_t)((y - c * DY[d]) * CARO_N + x - c * DX[d]);
            if (to) *to = (int16_t)((y + a * DY[d]) * CARO_N + x + a * DX[d]);
            return true;
        }
    }
    return false;
}
bool caro_play(caro_t *g, int index) {
    if (g->winner || index < 0 || index >= CARO_CELLS || g->b[index]) return false;
    g->b[index] = g->turn; g->last = (int16_t)index; g->moves++;
    if (g->hist_n == CARO_HISTORY) memmove(g->hist, g->hist + 1, sizeof(g->hist) - sizeof(g->hist[0]));
    else g->hist_n++;
    g->hist[g->hist_n - 1] = (int16_t)index;
    if (caro_five_at(g->b, index, &g->win_from, &g->win_to)) g->winner = g->turn;
    else if (g->moves >= CARO_CELLS) g->winner = 3;
    g->turn = g->turn == CARO_X ? CARO_O : CARO_X;
    return true;
}

/// Pattern value of placing `who` at an empty cell, summed over the four directions.
static int32_t shape_score(const uint8_t *b, int index, uint8_t who) {
    int x = index % CARO_N, y = index / CARO_N;
    int32_t score = 0;
    int fours = 0, open_threes = 0;
    for (int d = 0; d < 4; ++d) {
        int e1, e2;
        int a = run(b, x, y, DX[d], DY[d], who, &e1), c = run(b, x, y, -DX[d], -DY[d], who, &e2);
        int len = a + c + 1, open = (e1 >= 0 && b[e1] == CARO_EMPTY) + (e2 >= 0 && b[e2] == CARO_EMPTY);
        if (len >= 5) score += 1000000;
        else if (len == 4) { score += open == 2 ? 100000 : open ? 10000 : 0; fours += open > 0; }
        else if (len == 3) { score += open == 2 ? 5000 : open ? 500 : 0; open_threes += open == 2; }
        else if (len == 2) score += open == 2 ? 200 : open ? 30 : 0;
        else score += open;
    }
    if (fours >= 2 || (fours && open_threes)) score += 50000;   /* double threat */
    else if (open_threes >= 2) score += 20000;
    return score;
}
static bool near_stone(const uint8_t *b, int index) {
    int x = index % CARO_N, y = index / CARO_N;
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
        int nx = x + dx, ny = y + dy;
        if (nx >= 0 && ny >= 0 && nx < CARO_N && ny < CARO_N && b[ny * CARO_N + nx]) return true;
    }
    return false;
}
int caro_ai_move(const caro_t *g, uint8_t me) {
    uint8_t opp = me == CARO_X ? CARO_O : CARO_X, b[CARO_CELLS];
    memcpy(b, g->b, sizeof(b));
    if (!g->moves) return (CARO_N / 2) * CARO_N + CARO_N / 2;
    for (int pass = 0; pass < 2; ++pass) {          /* 1. win now, 2. block the opponent's five */
        uint8_t who = pass ? opp : me;
        for (int i = 0; i < CARO_CELLS; ++i) {
            if (b[i]) continue;
            b[i] = who;
            bool five = caro_five_at(b, i, NULL, NULL);
            b[i] = CARO_EMPTY;
            if (five) return i;
        }
    }
    int best = -1; int32_t best_score = -1;
    int center = (CARO_N / 2) * CARO_N + CARO_N / 2;
    for (int i = 0; i < CARO_CELLS; ++i) {
        if (b[i] || !near_stone(b, i)) continue;
        int32_t s = shape_score(b, i, me) * 11 / 10 + shape_score(b, i, opp);
        int dx = i % CARO_N - center % CARO_N, dy = i / CARO_N - center / CARO_N;
        s = s * 16 - (dx * dx + dy * dy);         /* tie-break toward the centre */
        if (s > best_score) { best_score = s; best = i; }
    }
    if (best < 0) for (int i = 0; i < CARO_CELLS; ++i) if (!b[i]) return i;
    return best;
}

bool caro_undo(caro_t *g) {
    if (!g->hist_n) return false;
    int i = g->hist[--g->hist_n];
    g->turn = g->b[i];                    /* the side that played it moves again */
    g->b[i] = CARO_EMPTY;
    g->moves--;
    g->winner = 0; g->win_from = g->win_to = -1;
    g->last = g->hist_n ? g->hist[g->hist_n - 1] : -1;
    return true;
}
int caro_undo_turn(caro_t *g) {
    if (!g->hist_n) return 0;
    if (g->mode == CARO_TWO_PLAYERS) return caro_undo(g);
    int need = g->b[g->hist[g->hist_n - 1]] == CARO_O ? 2 : 1;
    if (g->hist_n < need) return 0;       /* the player's move fell out of the history */
    for (int k = 0; k < need; ++k) caro_undo(g);
    return need;
}
