/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Sudoku, see sudoku_gen.h. Bitmask backtracking with the most-constrained cell first. */
#include "sudoku_gen.h"
#include <string.h>
#include "fun_blob.h"

#define BOX(i) ((((i) / 9) / 3) * 3 + ((i) % 9) / 3)

typedef struct { uint16_t row[9], col[9], box[9]; } masks_t;

static bool load_masks(const uint8_t *g, masks_t *m) {
    memset(m, 0, sizeof(*m));
    for (int i = 0; i < 81; ++i) {
        if (!g[i]) continue;
        if (g[i] > 9) return false;
        uint16_t bit = (uint16_t)(1u << g[i]);
        if ((m->row[i / 9] | m->col[i % 9] | m->box[BOX(i)]) & bit) return false;
        m->row[i / 9] |= bit; m->col[i % 9] |= bit; m->box[BOX(i)] |= bit;
    }
    return true;
}
static int popcount16(uint16_t v) { int n = 0; while (v) { v &= (uint16_t)(v - 1); n++; } return n; }

/// Count solutions of g (modified in place, restored on return) up to limit; rng != NULL fills in random order and
/// stops at the first solution, leaving it in g.
static int solve(uint8_t *g, masks_t *m, int limit, uint32_t *rng) {
    int best = -1, best_n = 10; uint16_t best_free = 0;
    for (int i = 0; i < 81; ++i) {
        if (g[i]) continue;
        uint16_t free = (uint16_t)(~(m->row[i / 9] | m->col[i % 9] | m->box[BOX(i)]) & 0x3FE);
        int n = popcount16(free);
        if (n < best_n) { best = i; best_n = n; best_free = free; if (!n) return 0; if (n == 1) break; }
    }
    if (best < 0) return 1;
    uint8_t order[9]; int k = 0;
    for (int d = 1; d <= 9; ++d) if (best_free >> d & 1) order[k++] = (uint8_t)d;
    if (rng) for (int i = k - 1; i > 0; --i) { int j = (int)fun_rand_below(rng, (uint32_t)i + 1); uint8_t t = order[i]; order[i] = order[j]; order[j] = t; }
    int count = 0;
    for (int t = 0; t < k && count < limit; ++t) {
        uint16_t bit = (uint16_t)(1u << order[t]);
        g[best] = order[t]; m->row[best / 9] |= bit; m->col[best % 9] |= bit; m->box[BOX(best)] |= bit;
        count += solve(g, m, limit - count, rng);
        if (rng && count) return count;                 /* keep the filled grid */
        g[best] = 0; m->row[best / 9] &= (uint16_t)~bit; m->col[best % 9] &= (uint16_t)~bit; m->box[BOX(best)] &= (uint16_t)~bit;
    }
    return count;
}

int sudoku_count_solutions(const uint8_t grid[81], int limit) {
    uint8_t g[81]; masks_t m;
    memcpy(g, grid, 81);
    if (limit < 1 || !load_masks(g, &m)) return 0;
    return solve(g, &m, limit, NULL);
}

int sudoku_generate(uint32_t seed, sudoku_level_t level, uint8_t puzzle[81], uint8_t solution[81]) {
    static const int target[] = {38, 30, 25};
    uint32_t rng = seed ? seed : 1u;
    masks_t m;
    memset(solution, 0, 81);
    load_masks(solution, &m);
    solve(solution, &m, 1, &rng);
    memcpy(puzzle, solution, 81);
    uint8_t order[81];
    for (int i = 0; i < 81; ++i) order[i] = (uint8_t)i;
    for (int i = 80; i > 0; --i) { int j = (int)fun_rand_below(&rng, (uint32_t)i + 1); uint8_t t = order[i]; order[i] = order[j]; order[j] = t; }
    int clues = 81, goal = target[level > SUDOKU_HARD ? SUDOKU_HARD : level];
    for (int t = 0; t < 81 && clues > goal; ++t) {
        int i = order[t];
        uint8_t keep = puzzle[i];
        puzzle[i] = 0;
        if (sudoku_count_solutions(puzzle, 2) == 1) clues--;
        else puzzle[i] = keep;
    }
    return clues;
}

bool sudoku_conflict(const uint8_t grid[81], int index) {
    uint8_t d = grid[index];
    if (!d) return false;
    int r = index / 9, c = index % 9, b = BOX(index);
    for (int i = 0; i < 81; ++i)
        if (i != index && grid[i] == d && (i / 9 == r || i % 9 == c || BOX(i) == b)) return true;
    return false;
}

void sudoku_new_game(sudoku_game_t *g, uint32_t seed, sudoku_level_t level) {
    memset(g, 0, sizeof(*g));
    sudoku_generate(seed, level, g->cell, g->solution);
    for (int i = 0; i < 81; ++i) g->given[i] = g->cell[i] ? 1 : 0;
    g->level = (uint8_t)level; g->seed = seed;
    g->selected = 0;
    while (g->selected < 80 && g->given[g->selected]) g->selected++;
}
bool sudoku_game_valid(sudoku_game_t *g) {
    if (g->level > SUDOKU_HARD) return false;
    for (int i = 0; i < 81; ++i) {
        if (g->cell[i] > 9 || g->solution[i] < 1 || g->solution[i] > 9) return false;
        if (g->given[i] && g->cell[i] != g->solution[i]) return false;
        g->notes[i] &= 0x3FE;
    }
    if (g->selected > 80) g->selected = 0;
    g->notes_mode = g->notes_mode ? 1 : 0;
    g->solved = sudoku_is_solved(g);
    return true;
}
bool sudoku_input(sudoku_game_t *g, int digit) {
    int i = g->selected;
    if (g->solved || i > 80 || g->given[i] || digit < 0 || digit > 9) return false;
    if (g->notes_mode && digit) {
        if (g->cell[i]) return false;
        g->notes[i] ^= (uint16_t)(1u << digit);
    } else {
        if (g->cell[i] == digit && (digit || !g->notes[i])) return false;
        g->cell[i] = (uint8_t)digit;
        g->notes[i] = 0;
        if (digit) {                               /* a placed digit clears that mark from its peers */
            for (int k = 0; k < 81; ++k)
                if (k / 9 == i / 9 || k % 9 == i % 9 || BOX(k) == BOX(i)) g->notes[k] &= (uint16_t)~(1u << digit);
        }
    }
    g->moves++;
    g->solved = sudoku_is_solved(g);
    return true;
}
bool sudoku_is_solved(const sudoku_game_t *g) { return !memcmp(g->cell, g->solution, 81); }
