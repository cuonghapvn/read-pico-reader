/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: Tic Tac Toe, see tictactoe.h. */
#include "tictactoe.h"
#include <string.h>
#include "fun_blob.h"

int ttt_winner(const uint8_t b[9]) {
    static const uint8_t L[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};
    for (int i = 0; i < 8; ++i) if (b[L[i][0]] && b[L[i][0]] == b[L[i][1]] && b[L[i][1]] == b[L[i][2]]) return b[L[i][0]];
    for (int i = 0; i < 9; ++i) if (!b[i]) return 0;
    return TTT_DRAW;
}
static int minimax(uint8_t b[9], uint8_t me, uint8_t turn, int depth) {
    int w = ttt_winner(b);
    if (w == TTT_DRAW) return 0;
    if (w) return w == me ? 10 - depth : depth - 10;
    int best = turn == me ? -100 : 100;
    for (int i = 0; i < 9; ++i) if (!b[i]) {
        b[i] = turn;
        int s = minimax(b, me, (uint8_t)(3 - turn), depth + 1);
        b[i] = 0;
        if (turn == me ? s > best : s < best) best = s;
    }
    return best;
}
int ttt_best_move(const uint8_t b[9], uint8_t me) {
    if (ttt_winner(b)) return -1;
    uint8_t t[9];
    memcpy(t, b, 9);
    int best = -100, move = -1;
    for (int i = 0; i < 9; ++i) if (!t[i]) {
        t[i] = me;
        int s = minimax(t, me, (uint8_t)(3 - me), 1);
        t[i] = 0;
        if (s > best) { best = s; move = i; }
    }
    return move;
}
static void finish(ttt_t *g) {
    g->winner = (uint8_t)ttt_winner(g->b);
    if (g->winner == TTT_HUMAN) g->wins++;
    else if (g->winner == TTT_CPU) g->losses++;
    else if (g->winner == TTT_DRAW) g->draws++;
}
static void cpu_move(ttt_t *g) {
    int i = -1;
    if (!g->hard && fun_rand_below(&g->rng, 3)) {
        int empty[9], n = 0;
        for (int k = 0; k < 9; ++k) if (!g->b[k]) empty[n++] = k;
        if (n) i = empty[fun_rand_below(&g->rng, (uint32_t)n)];
    } else i = ttt_best_move(g->b, TTT_CPU);
    if (i < 0) return;
    g->b[i] = TTT_CPU; g->moves++; g->last = (uint8_t)i; g->turn = TTT_HUMAN;
    finish(g);
}
void ttt_init(ttt_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 1u; g->hard = 1; g->starter = TTT_CPU;
    ttt_new(g);
}
void ttt_new(ttt_t *g) {
    memset(g->b, 0, sizeof(g->b));
    g->starter = g->starter == TTT_HUMAN ? TTT_CPU : TTT_HUMAN;
    g->turn = g->starter; g->winner = 0; g->moves = 0; g->last = 9;
    if (g->starter == TTT_CPU) cpu_move(g);
}
bool ttt_valid(ttt_t *g) {
    for (int i = 0; i < 9; ++i) if (g->b[i] > TTT_CPU) return false;
    if (g->winner > TTT_DRAW || (g->turn != TTT_HUMAN && g->turn != TTT_CPU) || (g->starter != TTT_HUMAN && g->starter != TTT_CPU)) return false;
    if (g->winner != ttt_winner(g->b)) return false;
    if (!g->winner && g->turn != TTT_HUMAN) return false;
    if (g->last > 9) g->last = 9;
    g->hard = g->hard ? 1 : 0;
    return true;
}
bool ttt_play(ttt_t *g, int index) {
    if (g->winner || g->turn != TTT_HUMAN || index < 0 || index > 8 || g->b[index]) return false;
    g->b[index] = TTT_HUMAN; g->moves++; g->last = (uint8_t)index; g->turn = TTT_CPU;
    finish(g);
    if (!g->winner) cpu_move(g);
    return true;
}
