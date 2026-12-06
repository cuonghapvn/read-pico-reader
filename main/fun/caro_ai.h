/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Caro (Gomoku, free style: five or more in a row wins) with a heuristic AI (own code).
 * The AI takes a winning move, else blocks the opponent's winning move, else picks the empty cell near the stones with
 * the best attack + defence score (open/closed fours, threes and twos per direction). Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define CARO_N 15
#define CARO_CELLS (CARO_N * CARO_N)
#define CARO_EMPTY 0
#define CARO_X 1        /* the player, moves first */
#define CARO_O 2        /* the device */
#define CARO_VS_AI 0
#define CARO_TWO_PLAYERS 1     /* pass-and-play: X and O both human */
#define CARO_HISTORY 16        /* moves that can be taken back */

typedef struct {
    uint8_t b[CARO_CELLS];
    uint8_t turn, winner;      /* winner: 0 none, CARO_X, CARO_O, 3 = board full */
    int16_t last;              /* last move, -1 none */
    uint16_t moves;
    int16_t win_from, win_to;  /* ends of the winning line, -1 none */
    /* wave 5b-2 (appended so a 5a save is a prefix, see CARO_V1_SIZE) */
    uint8_t mode;              /* CARO_VS_AI or CARO_TWO_PLAYERS */
    uint8_t hist_n;            /* moves in hist, oldest first */
    int16_t hist[CARO_HISTORY];
} caro_t;

#define CARO_V1_SIZE 236       /* sizeof(caro_t) in wave 5a */

void caro_new(caro_t *g);
bool caro_valid(caro_t *g);
/// Place a stone for `g->turn` at `index`; updates the winner and passes the turn. False when not allowed.
bool caro_play(caro_t *g, int index);
/// True when the stone at `index` is part of five or more in a row; fills the line ends when not NULL.
bool caro_five_at(const uint8_t b[CARO_CELLS], int index, int16_t *from, int16_t *to);
/// Best move for `me`, or -1 when the board is full.
int caro_ai_move(const caro_t *g, uint8_t me);
/// Take back one move (any mode). False when the history is empty.
bool caro_undo(caro_t *g);
/// The "Đi lại" button: two players -> the last move; vs computer -> back to the player's turn (the computer's reply
/// and the player's move, or only the player's move when it ended the game). Returns moves taken back (0 = none).
int caro_undo_turn(caro_t *g);
