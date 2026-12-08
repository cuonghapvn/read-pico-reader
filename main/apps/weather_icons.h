/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: weather icons drawn with primitives (no image assets), shared by the Thời tiết app and the clock page. */
#pragma once
#include <stdint.h>
#include "weather.h"

/// Icon centred at (cx, cy) inside a square of `size` px (clouds are about 0.75 * size wide). `gray` = ink (0x00 black .. 0xFF).
void weather_icon_draw(uint8_t *fb, int cx, int cy, int size, wx_icon_t icon, uint8_t gray);
