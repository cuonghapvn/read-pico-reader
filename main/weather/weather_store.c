/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: see weather_store.h. */
#include "weather_store.h"
#include <string.h>
#include "fun_store.h"
#include "kiiko_board_config.h"
#include "nvs.h"

#define KEY "weather_loc_v1"
#define DIR "/sdcard/.readpico/weather"
static wx_loc_t s_loc;
static bool s_loc_loaded, s_cache_loaded, s_cache_ok;
static wx_data_t s_cache;

const wx_loc_t *weather_loc(void) {
    if (!s_loc_loaded) {
        uint8_t blob[sizeof(wx_loc_t) + 16];
        size_t size = sizeof(blob);
        nvs_handle_t h;
        wx_loc_default(&s_loc);
        if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
            wx_loc_t t;
            if (nvs_get_blob(h, KEY, blob, &size) == ESP_OK && wx_loc_decode(&t, blob, size)) s_loc = t;
            nvs_close(h);
        }
        s_loc_loaded = true;
    }
    return &s_loc;
}
bool weather_loc_set(const wx_loc_t *loc) {
    uint8_t blob[sizeof(wx_loc_t) + 16];
    size_t n = wx_loc_encode(loc, blob, sizeof(blob));
    wx_loc_t check;
    nvs_handle_t h;
    if (!n || !wx_loc_decode(&check, blob, n) || nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, KEY, blob, n);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return false;
    s_loc = check; s_loc_loaded = true;
    return true;
}
const wx_data_t *weather_cache(void) {
    if (!s_cache_loaded) {
        s_cache_loaded = true;
        wx_data_t t;
        if (fun_store_load_in(DIR, "cache", WX_MAGIC, WX_CACHE_VERSION, &t, sizeof(t))) {
            t.name[WX_NAME_MAX - 1] = 0;
            if (wx_valid(&t)) { s_cache = t; s_cache_ok = true; }
        }
    }
    return s_cache_ok ? &s_cache : NULL;
}
bool weather_cache_put(const wx_data_t *d) {
    s_cache = *d; s_cache_ok = true; s_cache_loaded = true;
    return fun_store_save_in(DIR, "cache", WX_MAGIC, WX_CACHE_VERSION, d, sizeof(*d));
}
