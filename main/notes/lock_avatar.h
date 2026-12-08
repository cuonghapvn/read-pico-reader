/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 24: the ID-card photo. The user copies avatar.png / .jpg / .jpeg / .webp into /sdcard/.readpico/id/ on the
 * TF card; "Chọn ảnh" decodes it ONCE with the firmware's existing image decoders (book_image_file_grayscale), crops it to a
 * square, scales it to 192x192, dithers it to the 4 panel greys and caches the result as avatar.bin (2 bits per pixel,
 * 9 KB, checksummed). Drawing at sleep then reads only that file: no decoder, no big buffers. Pure part: lock_extra.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lock_extra.h"

#define LOCK_AVATAR_DIR "/sdcard/.readpico/id"
typedef enum { LOCK_AV_OK = 0, LOCK_AV_NO_FILE, LOCK_AV_BAD_IMAGE, LOCK_AV_NO_MEM, LOCK_AV_SAVE } lock_av_result_t;

/// Cached bitmap into packed[LE_AV_BYTES]; false when there is no card, no file or the checksum fails.
bool lock_avatar_load(uint8_t *packed);
/// Decodes the source picture and writes the cache (replacing the old one). Heap is freed before return.
lock_av_result_t lock_avatar_import(void);
/// Deletes the cache (the source picture on the card is never touched).
void lock_avatar_remove(void);
