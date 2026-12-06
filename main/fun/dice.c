/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: dice, see dice.h. */
#include "dice.h"
#include <string.h>
#include "fun_blob.h"

void dice_init(dice_t *d, uint32_t seed) {
    memset(d, 0, sizeof(*d));
    d->count = 2; d->rng = seed ? seed : 1u;
}
bool dice_set_count(dice_t *d, int n) {
    if (n < 1 || n > DICE_MAX) return false;
    d->count = (uint8_t)n; d->rolled = 0; d->total = 0;
    return true;
}
void dice_roll(dice_t *d) {
    d->total = 0;
    for (int i = 0; i < d->count; ++i) { d->val[i] = (uint8_t)(1 + fun_rand_below(&d->rng, 6)); d->total += d->val[i]; }
    d->rolled = 1; d->rolls++;
}
bool dice_valid(dice_t *d) {
    if (d->count < 1 || d->count > DICE_MAX) return false;
    uint16_t t = 0;
    for (int i = 0; i < d->count; ++i) { if (d->rolled && (d->val[i] < 1 || d->val[i] > 6)) return false; t += d->val[i]; }
    if (d->rolled && t != d->total) return false;
    d->rolled = d->rolled ? 1 : 0;
    return true;
}
