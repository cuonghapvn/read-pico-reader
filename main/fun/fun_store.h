/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: saves of the tools/games on the TF card, `/sdcard/.readpico/fun/<name>.bin` (one framed record
 * per file, see fun_blob.h). TF rather than NVS: the 16 KB NVS partition also holds Wi-Fi and settings, and game saves
 * are rewritten often. Write = temp file, then the old file becomes `.bak`, then rename; load falls back to `.bak`.
 * Without a card the tools still work in memory (save returns false).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool fun_store_load(const char *name, uint32_t magic, uint16_t version, void *data, size_t len);
bool fun_store_save(const char *name, uint32_t magic, uint16_t version, const void *data, size_t len);
/// Same with an explicit directory without a trailing slash (wave 8: `/sdcard/.readpico/stats`).
bool fun_store_load_in(const char *dir, const char *name, uint32_t magic, uint16_t version, void *data, size_t len);
bool fun_store_save_in(const char *dir, const char *name, uint32_t magic, uint16_t version, const void *data, size_t len);
