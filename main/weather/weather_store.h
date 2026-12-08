/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: weather persistence. Location = one small versioned blob in NVS (`weather_loc_v1`); last forecast =
 * TF `/.readpico/weather/cache.bin` (+ `.bak`, FNV frame via fun_store). UI thread only. Without a card the cache lives in
 * RAM until the next boot.
 */
#pragma once
#include <stdbool.h>
#include "weather.h"

const wx_loc_t *weather_loc(void);                 /* never NULL: Tokyo when nothing valid is stored */
bool weather_loc_set(const wx_loc_t *loc);
/// Last good forecast or NULL (file loaded once; not for another place unless the caller checks wx_data_matches).
const wx_data_t *weather_cache(void);
/// Replace the in-RAM cache and write the file. False when the card write failed (RAM copy is still updated).
bool weather_cache_put(const wx_data_t *d);
