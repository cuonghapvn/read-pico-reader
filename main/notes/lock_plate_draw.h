/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 11: draws lock-screen style 5 "Bảng tên" or 6 "Thẻ ID" into the framebuffer (own code, see lock_plate.h).
 * Reads the settings from the NVS cache only (no TF scan; the 2.4 KB QR buffers are freed before return), sets the
 * logical rotation for the drawing and restores it. Always returns true: the style always has a picture. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

bool lock_plate_draw(uint8_t *framebuffer, int style);
