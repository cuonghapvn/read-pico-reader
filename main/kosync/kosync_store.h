/* SPDX-License-Identifier: Apache-2.0
 * KOSync account in NVS (vi profile wave 6a): one blob in the S31 settings namespace (cleared by factory reset).
 * Holds the md5 of the password, never the password; nothing here is logged.
 */
#pragma once
#include "esp_err.h"
#include "kosync.h"

/// Fills `out` from NVS; defaults (server, no account) when nothing valid is saved. True when a blob was loaded.
bool kosync_store_load(kosync_cfg_t *out);
/// Makes a random device id when empty, then saves.
esp_err_t kosync_store_save(kosync_cfg_t *cfg);
/// Removes the saved account and settings.
esp_err_t kosync_store_clear(void);
void kosync_cfg_wipe(kosync_cfg_t *c);
/// "Tự đồng bộ khi mở/đóng sách" (wave 6b): its own NVS u8 so the account blob keeps its layout. Default off.
bool kosync_store_auto_get(void);
esp_err_t kosync_store_auto_set(bool on);
