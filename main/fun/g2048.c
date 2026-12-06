/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: 2048, see g2048.h. */
#include "g2048.h"
#include <string.h>
#include "fun_blob.h"

static int at(int dir, int line, int k) {
    switch (dir) {
    case G2048_LEFT: return line * 4 + k;
    case G2048_RIGHT: return line * 4 + 3 - k;
    case G2048_UP: return k * 4 + line;
    default: return (3 - k) * 4 + line;
    }
}
bool g2048_slide(uint8_t c[16], int dir, uint32_t *gain) {
    bool changed = false;
    for (int line = 0; line < 4; ++line) {
        uint8_t v[4], out[4] = {0};
        int m = 0, o = 0;
        for (int k = 0; k < 4; ++k) if (c[at(dir, line, k)]) v[m++] = c[at(dir, line, k)];
        for (int k = 0; k < m; ++k) {
            if (k + 1 < m && v[k] == v[k + 1] && v[k] < 17) { out[o++] = (uint8_t)(v[k] + 1); *gain += 1u << (v[k] + 1); k++; }
            else out[o++] = v[k];
        }
        for (int k = 0; k < 4; ++k) {
            int i = at(dir, line, k);
            if (c[i] != out[k]) { c[i] = out[k]; changed = true; }
        }
    }
    return changed;
}
bool g2048_spawn(uint8_t c[16], uint32_t *rng) {
    int empty[16], n = 0;
    for (int i = 0; i < 16; ++i) if (!c[i]) empty[n++] = i;
    if (!n) return false;
    c[empty[fun_rand_below(rng, (uint32_t)n)]] = fun_rand_below(rng, 10) ? 1 : 2;
    return true;
}
bool g2048_can_move(const uint8_t c[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!c[i]) return true;
        if (i % 4 < 3 && c[i] == c[i + 1]) return true;
        if (i < 12 && c[i] == c[i + 4]) return true;
    }
    return false;
}
void g2048_new(g2048_t *g, uint32_t seed) {
    uint32_t best = g->best;
    memset(g, 0, sizeof(*g));
    g->best = best; g->rng = seed ? seed : 1u;
    g2048_spawn(g->c, &g->rng);
    g2048_spawn(g->c, &g->rng);
}
bool g2048_move(g2048_t *g, int dir) {
    if (g->over || dir < 0 || dir > 3) return false;
    uint8_t before[16];
    uint32_t gain = 0;
    memcpy(before, g->c, 16);
    if (!g2048_slide(g->c, dir, &gain)) return false;
    memcpy(g->prev, before, 16);
    g->prev_score = g->score; g->can_undo = 1;
    g->score += gain;
    if (g->score > g->best) g->best = g->score;
    g->moves++;
    g2048_spawn(g->c, &g->rng);
    for (int i = 0; i < 16; ++i) if (g->c[i] >= 11) g->won = 1;
    g->over = !g2048_can_move(g->c);
    return true;
}
bool g2048_undo(g2048_t *g) {
    if (!g->can_undo) return false;
    memcpy(g->c, g->prev, 16);
    g->score = g->prev_score; g->can_undo = 0; g->over = 0;
    return true;
}
bool g2048_valid(g2048_t *g) {
    for (int i = 0; i < 16; ++i) if (g->c[i] > 17 || g->prev[i] > 17) return false;
    if (g->score > g->best) g->best = g->score;
    g->can_undo = g->can_undo ? 1 : 0; g->won = g->won ? 1 : 0;
    g->over = !g2048_can_move(g->c);
    return true;
}
