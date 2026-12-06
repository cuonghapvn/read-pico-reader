/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Minesweeper (own code). Mines are placed on the first open, never on that cell or its eight
 * neighbours, so the first tap always opens an area. Flood fill is iterative (bounded stack). Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MS_MAX_SIDE 16
#define MS_MINE 0x80
#define MS_OPEN 0x40
#define MS_FLAG 0x20
#define MS_COUNT 0x0F

typedef enum { MS_READY = 0, MS_PLAYING, MS_WON, MS_LOST } ms_state_t;

typedef struct {
    uint8_t w, h, mines, state;
    uint8_t cell[MS_MAX_SIDE * MS_MAX_SIDE];
    uint16_t opened, flags;
    uint32_t seed;
    int16_t boom;            /* cell that exploded, -1 none */
    uint8_t flag_mode, reserved;
} ms_t;

/// 9x9 with 10 mines, or 16x16 with 40 mines (any w,h <= 16 and mines < w*h-9 is accepted).
bool ms_new(ms_t *m, int w, int h, int mines, uint32_t seed);
bool ms_valid(ms_t *m);
/// Open a cell: places mines on the first call, flood-fills zeros, ends the game on a mine. Returns cells opened.
int ms_open(ms_t *m, int x, int y);
/// Toggle a flag on a closed cell while playing (or before the first open). False when not allowed.
bool ms_flag(ms_t *m, int x, int y);
/// 5b-2: one touch on a cell. A long press (or a tap in flag mode) only toggles the flag and never opens; a plain tap
/// opens. The gesture layer never sends a tap after a long press. Returns true when the board changed.
bool ms_press(ms_t *m, int x, int y, bool long_press);
