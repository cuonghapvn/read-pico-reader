/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: Sea Battle (Bắn tàu) against the device (own code). 10x10, fleet 5/4/3/3/2, ships may not
 * touch, not even diagonally. AI: hunt on a checkerboard parity (every ship is at least 2 long), then target the four
 * neighbours of each hit; with the no-touch rule a sunk ship ends target mode. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SB_N 10
#define SB_CELLS (SB_N * SB_N)
#define SB_FLEET 5
#define SB_MISS 1
#define SB_HIT 2

extern const uint8_t sb_lengths[SB_FLEET];

typedef struct { uint8_t x, y, len, vert, hits, reserved; } sb_ship_t;
typedef struct {
    uint8_t ship[SB_CELLS];     /* 0 none, else ship index + 1 */
    uint8_t shot[SB_CELLS];     /* 0, SB_MISS, SB_HIT */
    sb_ship_t ships[SB_FLEET];
    uint8_t placed, sunk;
} sb_board_t;

typedef enum { SB_PLACE = 0, SB_PLAY, SB_WON, SB_LOST } sb_phase_t;

typedef struct {
    sb_board_t me, cpu;
    uint8_t phase, vert, ai_sp, reserved;
    uint8_t ai_stack[SB_CELLS];
    uint16_t shots, cpu_shots;
    int16_t last_me, last_cpu;  /* last cell fired by the player / the device, -1 none */
    uint32_t rng;
} sb_game_t;

bool sb_can_place(const sb_board_t *b, int x, int y, int len, int vert);
/// Place the next ship of the fleet with its first cell at (x, y). False when it does not fit.
bool sb_place(sb_board_t *b, int x, int y, int vert);
void sb_random_fleet(sb_board_t *b, uint32_t *rng);
/// -1 already shot / out of range, 0 miss, 1 hit, 2 hit and sunk.
int sb_fire(sb_board_t *b, int index);
/// True when the ship covering a cell is sunk.
bool sb_cell_sunk(const sb_board_t *b, int index);

void sb_new(sb_game_t *g, uint32_t seed);
bool sb_valid(sb_game_t *g);
bool sb_place_next(sb_game_t *g, int x, int y);
void sb_random_me(sb_game_t *g);
/// Device turn: returns the cell fired at, -1 when nothing is left.
int sb_ai_turn(sb_game_t *g);
/// Player fires at the device's board; the device answers at once. False when the shot is not allowed.
bool sb_player_fire(sb_game_t *g, int index);
