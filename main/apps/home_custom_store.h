/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 22: NVS storage of the "Tự chọn" home style (one small versioned blob `home_custom_v1`, namespace of the board
 * settings; format in home_custom.h). Reads are cached; a missing or damaged blob gives the defaults. UI thread only. */
#pragma once
#include <stdbool.h>
#include "home_custom.h"

/// Cached copy (loaded on first use). Never NULL.
const hc_state_t *home_custom_get(void);
/// Sanitizes, stores and refreshes the cache; false (cache unchanged) when NVS refuses.
bool home_custom_set(const hc_state_t *st);
