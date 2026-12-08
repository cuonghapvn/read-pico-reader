/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 26: JSON settings endpoint of the phone web page. Pure part (no ESP-IDF): parse + validate one
 * {"key":"<name>","value":<int>} command and format the current values. The glue that calls the on-device setters is
 * web_settings_apply.c. Unknown keys, extra members, duplicates, out-of-range values and trailing text are all rejected.
 */
#pragma once
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    WVS_HOME, WVS_SHELF, WVS_FONT, WVS_LOCK, WVS_NOTEFRAME, WVS_TURN, WVS_FRAME, WVS_BIGTEXT, WVS_LUNAR, WVS_BATT, WVS_KOSYNC,
    WVS_COUNT
} wvs_key_t;

typedef struct { wvs_key_t key; int value; } wvs_cmd_t;

enum { WVS_OK = 0, WVS_ERR_SYNTAX = 1, WVS_ERR_KEY = 2, WVS_ERR_VALUE = 3 };

#define WVS_BODY_MAX 96

const char *wvs_name(wvs_key_t key);
/* true when `value` is allowed for `key` (exact allow-lists: home id 3 retired, lock 3 needs a picked PNG, ...). */
bool wvs_valid(wvs_key_t key, long value);
/* Strict parse of a request body (not necessarily NUL terminated). Returns WVS_OK and fills *out, else an error code. */
int wvs_parse(const char *body, size_t len, wvs_cmd_t *out);
/* Current values as one JSON object: every key above plus "battery" (-1 unknown), "charging" (0/1), "wallpaper" (0/1).
 * Returns the length, or 0 when `cap` is too small. */
size_t wvs_format(char *buf, size_t cap, const int vals[WVS_COUNT], int battery, int charging, int wallpaper);

/* Device glue (web_settings_apply.c, not in the host test): apply through the on-device setters and re-read; false when the
 * stored value does not equal the request. wvs_snapshot fills the current values. */
bool wvs_apply(const wvs_cmd_t *cmd);
void wvs_snapshot(int vals[WVS_COUNT], int *battery, int *charging, int *wallpaper);
