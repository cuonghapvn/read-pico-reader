/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: Tic Tac Toe against the device (own code). "Khó" plays full minimax (never loses), "Dễ"
 * plays a random empty cell two times in three. Who starts alternates every game. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TTT_HUMAN 1     /* X */
#define TTT_CPU 2       /* O */
#define TTT_DRAW 3

typedef struct {
    uint8_t b[9];
    uint8_t hard, starter, turn, winner, moves, last;   /* last: last cell, 9 = none */
    uint16_t wins, losses, draws;
    uint32_t rng;
} ttt_t;

/// 0 none, TTT_HUMAN, TTT_CPU, TTT_DRAW (full board).
int ttt_winner(const uint8_t b[9]);
/// Minimax move for `me` (first best cell), -1 when the board is full or decided.
int ttt_best_move(const uint8_t b[9], uint8_t me);
void ttt_init(ttt_t *g, uint32_t seed);
/// New game: the other side starts; the device moves at once when it starts.
void ttt_new(ttt_t *g);
bool ttt_valid(ttt_t *g);
/// Player move, then the device answers. False when not allowed.
bool ttt_play(ttt_t *g, int index);
