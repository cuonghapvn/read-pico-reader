/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 11: NVS storage of the plate/card settings (one versioned blob `lock_plate_v1`, namespace of the board
 * settings). Reading is cached; a missing or damaged blob gives the defaults. Personal data never leaves the device. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lock_plate.h"

/// Cached copy (loaded on first use). Never NULL.
const lock_plate_t *lock_plate_get(void);
/// Cleans, stores in NVS and refreshes the cache; false (cache unchanged) when NVS refuses.
bool lock_plate_set(const lock_plate_t *p);
/// 64-bit hash of the stored settings: a cached lock frame of style 5/6 is stale when it differs (lock_screen.c).
uint64_t lock_plate_key(void);
