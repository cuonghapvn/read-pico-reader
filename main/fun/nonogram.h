/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: Nonogram (own code). Puzzles are generated on the device from a seed: random grids are kept
 * only when the line solver (each row/column alone, all placements of its clue intersected, repeated until nothing
 * changes) determines every cell, which also proves the solution is unique. Each failed try raises the fill density a
 * little, so generation always ends quickly. No puzzle tables in flash. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define NG_MAX 10
#define NG_MAX_CLUES 5          /* (NG_MAX + 1) / 2 runs at most */
#define NG_UNKNOWN 0
#define NG_FILL 1
#define NG_CROSS 2              /* player's "empty" mark; known empty in the solver */

typedef struct {
    uint8_t n, cross_mode, solved, reserved;
    uint8_t sol[NG_MAX * NG_MAX];   /* 1 = filled */
    uint8_t cell[NG_MAX * NG_MAX];  /* NG_UNKNOWN / NG_FILL / NG_CROSS */
    uint16_t moves, tries;          /* tries: grids generated before this one was accepted */
    uint32_t seed;
} ng_t;

/// Run lengths of the cells equal to NG_FILL (or 1) along a line; returns the count (0 for an empty line).
int ng_line_clues(const uint8_t *cells, int n, int stride, uint8_t out[NG_MAX_CLUES]);
/// One line pass: fills cells that every placement agrees on. Returns cells changed, or -1 on a contradiction.
int ng_line_solve(const uint8_t *clue, int k, uint8_t *line, int n);
/// Line-logic solve of the clues of `sol` into `grid`: 1 = every cell determined, 0 = stuck, -1 = contradiction.
int ng_logic_solve(int n, const uint8_t *sol, uint8_t *grid);
/// New puzzle of side 5..10 (the UI offers 5, 8, 10); false for another side.
bool ng_generate(ng_t *g, int n, uint32_t seed);
bool ng_valid(ng_t *g);
/// Tap in the current mode (fill or cross toggles); updates `solved`. False when solved or out of range.
bool ng_tap(ng_t *g, int index);
/// Clue of row (column = false) or column `line` of the solution.
int ng_clues(const ng_t *g, int line, bool column, uint8_t out[NG_MAX_CLUES]);
