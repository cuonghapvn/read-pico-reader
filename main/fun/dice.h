/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: dice (Xúc xắc), 1 to 6 dice with a seedable xorshift RNG (own code). Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DICE_MAX 6

typedef struct {
    uint8_t count, rolled, val[DICE_MAX];
    uint16_t total, rolls;
    uint32_t rng;
} dice_t;

void dice_init(dice_t *d, uint32_t seed);
/// 1..DICE_MAX; clears the shown roll. False for another count.
bool dice_set_count(dice_t *d, int n);
void dice_roll(dice_t *d);
bool dice_valid(dice_t *d);
