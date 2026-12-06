/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: 2048 (own code). Tiles are stored as exponents (1 = 2, 11 = 2048). A move slides and merges
 * each line once (2 2 4 -> 4 4, never 8), then one tile (2 at 90 %, 4 at 10 %) appears only if the board changed.
 * One step of undo; the best score survives new games. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { G2048_LEFT = 0, G2048_RIGHT, G2048_UP, G2048_DOWN };

typedef struct {
    uint8_t c[16], prev[16];
    uint32_t score, prev_score, best;
    uint8_t can_undo, over, won, reserved;
    uint16_t moves, reserved2;
    uint32_t rng;
} g2048_t;

/// Slide + merge in place; adds merged tile values to *gain. True when anything moved.
bool g2048_slide(uint8_t c[16], int dir, uint32_t *gain);
/// Put a 2 (or 4) on a random empty cell; false when full.
bool g2048_spawn(uint8_t c[16], uint32_t *rng);
bool g2048_can_move(const uint8_t c[16]);
/// New game with two tiles; keeps `best`.
void g2048_new(g2048_t *g, uint32_t seed);
bool g2048_move(g2048_t *g, int dir);
bool g2048_undo(g2048_t *g);
bool g2048_valid(g2048_t *g);
