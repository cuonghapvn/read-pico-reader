/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Sudoku generator, solver and game state (own code). The generator fills a random solved grid
 * (seeded backtracking), then removes cells in random order while the puzzle keeps exactly one solution, down to the
 * level's clue target. Cells hold 0 (empty) or 1..9. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { SUDOKU_EASY = 0, SUDOKU_MEDIUM, SUDOKU_HARD } sudoku_level_t;

/// Number of solutions, stopping at `limit` (2 is enough to test uniqueness). Invalid grids give 0.
int sudoku_count_solutions(const uint8_t grid[81], int limit);
/// Fill `solution` and the puzzle (clues only) for the seed and level; returns the clue count.
int sudoku_generate(uint32_t seed, sudoku_level_t level, uint8_t puzzle[81], uint8_t solution[81]);
/// True when cell `index` holds a digit repeated in its row, column or box.
bool sudoku_conflict(const uint8_t grid[81], int index);

typedef struct {
    uint8_t given[81];     /* 1 = clue, cannot be edited */
    uint8_t cell[81];
    uint8_t solution[81];
    uint16_t notes[81];    /* bit d = pencil mark d (1..9) */
    uint8_t level, selected, notes_mode, solved;
    uint32_t seed;
    uint16_t moves, reserved;
} sudoku_game_t;

void sudoku_new_game(sudoku_game_t *g, uint32_t seed, sudoku_level_t level);
/// Repair a loaded game; false when it is unusable (start a new one then).
bool sudoku_game_valid(sudoku_game_t *g);
/// Put digit d (1..9) into the selected cell, or toggle its pencil mark in notes mode; 0 clears. False when unchanged.
bool sudoku_input(sudoku_game_t *g, int digit);
/// Every cell filled and equal to the solution.
bool sudoku_is_solved(const sudoku_game_t *g);
