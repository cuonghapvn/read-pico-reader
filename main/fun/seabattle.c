/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: Sea Battle, see seabattle.h. */
#include "seabattle.h"
#include <string.h>
#include "fun_blob.h"

const uint8_t sb_lengths[SB_FLEET] = {5, 4, 3, 3, 2};

bool sb_can_place(const sb_board_t *b, int x, int y, int len, int vert) {
    int ex = x + (vert ? 0 : len - 1), ey = y + (vert ? len - 1 : 0);
    if (x < 0 || y < 0 || ex >= SB_N || ey >= SB_N) return false;
    for (int yy = y - 1; yy <= ey + 1; ++yy) for (int xx = x - 1; xx <= ex + 1; ++xx)
        if (xx >= 0 && yy >= 0 && xx < SB_N && yy < SB_N && b->ship[yy * SB_N + xx]) return false;
    return true;
}
bool sb_place(sb_board_t *b, int x, int y, int vert) {
    if (b->placed >= SB_FLEET) return false;
    int len = sb_lengths[b->placed];
    if (!sb_can_place(b, x, y, len, vert)) return false;
    b->ships[b->placed] = (sb_ship_t){(uint8_t)x, (uint8_t)y, (uint8_t)len, (uint8_t)(vert ? 1 : 0), 0, 0};
    for (int k = 0; k < len; ++k) b->ship[(y + (vert ? k : 0)) * SB_N + x + (vert ? 0 : k)] = (uint8_t)(b->placed + 1);
    b->placed++;
    return true;
}
void sb_random_fleet(sb_board_t *b, uint32_t *rng) {
    for (;;) {
        memset(b, 0, sizeof(*b));
        for (int tries = 0; b->placed < SB_FLEET && tries < 400; ++tries)
            sb_place(b, (int)fun_rand_below(rng, SB_N), (int)fun_rand_below(rng, SB_N), (int)fun_rand_below(rng, 2));
        if (b->placed == SB_FLEET) return;
    }
}
int sb_fire(sb_board_t *b, int index) {
    if (index < 0 || index >= SB_CELLS || b->shot[index]) return -1;
    if (!b->ship[index]) { b->shot[index] = SB_MISS; return 0; }
    b->shot[index] = SB_HIT;
    sb_ship_t *s = &b->ships[b->ship[index] - 1];
    if (++s->hits < s->len) return 1;
    b->sunk++;
    return 2;
}
bool sb_cell_sunk(const sb_board_t *b, int index) {
    int s = b->ship[index];
    return s && b->ships[s - 1].hits >= b->ships[s - 1].len;
}

void sb_new(sb_game_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 1u;
    sb_random_fleet(&g->cpu, &g->rng);
    g->last_me = g->last_cpu = -1;
}
static bool board_valid(const sb_board_t *b) {
    if (b->placed > SB_FLEET || b->sunk > b->placed) return false;
    for (int i = 0; i < SB_CELLS; ++i) if (b->ship[i] > b->placed || b->shot[i] > SB_HIT) return false;
    for (int s = 0; s < b->placed; ++s) if (b->ships[s].len != sb_lengths[s] || b->ships[s].hits > b->ships[s].len) return false;
    return true;
}
bool sb_valid(sb_game_t *g) {
    if (g->phase > SB_LOST || g->ai_sp > SB_CELLS || !board_valid(&g->me) || !board_valid(&g->cpu) || g->cpu.placed != SB_FLEET) return false;
    if (g->phase != SB_PLACE && g->me.placed != SB_FLEET) return false;
    for (int i = 0; i < g->ai_sp; ++i) if (g->ai_stack[i] >= SB_CELLS) return false;
    if (g->last_me < -1 || g->last_me >= SB_CELLS) g->last_me = -1;
    if (g->last_cpu < -1 || g->last_cpu >= SB_CELLS) g->last_cpu = -1;
    g->vert = g->vert ? 1 : 0;
    return true;
}
bool sb_place_next(sb_game_t *g, int x, int y) {
    if (g->phase != SB_PLACE || !sb_place(&g->me, x, y, g->vert)) return false;
    if (g->me.placed == SB_FLEET) g->phase = SB_PLAY;
    return true;
}
void sb_random_me(sb_game_t *g) {
    if (g->phase != SB_PLACE) return;
    sb_random_fleet(&g->me, &g->rng);
    g->phase = SB_PLAY;
}
static int ai_pick(sb_game_t *g) {
    while (g->ai_sp) { int c = g->ai_stack[--g->ai_sp]; if (!g->me.shot[c]) return c; }
    uint8_t cand[SB_CELLS];
    int nc = 0;
    for (int i = 0; i < SB_CELLS; ++i) if (!g->me.shot[i] && (i % SB_N + i / SB_N) % 2 == 0) cand[nc++] = (uint8_t)i;
    if (!nc) for (int i = 0; i < SB_CELLS; ++i) if (!g->me.shot[i]) cand[nc++] = (uint8_t)i;
    return nc ? cand[fun_rand_below(&g->rng, (uint32_t)nc)] : -1;
}
int sb_ai_turn(sb_game_t *g) {
    int c = ai_pick(g);
    if (c < 0) return -1;
    int r = sb_fire(&g->me, c);
    g->cpu_shots++; g->last_cpu = (int16_t)c;
    if (r == 1) {
        static const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4; ++k) {
            int x = c % SB_N + d[k][0], y = c / SB_N + d[k][1], n = y * SB_N + x;
            if (x < 0 || y < 0 || x >= SB_N || y >= SB_N || g->me.shot[n]) continue;
            bool dup = false;
            for (int j = 0; j < g->ai_sp; ++j) dup |= g->ai_stack[j] == n;
            if (!dup && g->ai_sp < SB_CELLS) g->ai_stack[g->ai_sp++] = (uint8_t)n;
        }
    } else if (r == 2) g->ai_sp = 0;              /* no-touch rule: nothing else can be next to a sunk ship */
    if (g->me.sunk == SB_FLEET) g->phase = SB_LOST;
    return c;
}
bool sb_player_fire(sb_game_t *g, int index) {
    if (g->phase != SB_PLAY || sb_fire(&g->cpu, index) < 0) return false;
    g->shots++; g->last_me = (int16_t)index;
    if (g->cpu.sunk == SB_FLEET) g->phase = SB_WON;
    else sb_ai_turn(g);
    return true;
}
