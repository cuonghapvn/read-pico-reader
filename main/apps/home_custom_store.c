/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 22: see home_custom_store.h. */
#include "home_custom_store.h"
#include "kiiko_board_config.h"
#include "nvs.h"

#define KEY "home_custom_v1"
static hc_state_t s_cur;
static bool s_loaded;

const hc_state_t *home_custom_get(void) {
    if (!s_loaded) {
        hc_defaults(&s_cur);
        nvs_handle_t h;
        if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
            uint8_t blob[HC_BLOB_MAX];
            size_t size = sizeof(blob);
            hc_state_t t;
            if (nvs_get_blob(h, KEY, blob, &size) == ESP_OK && hc_decode(&t, blob, size)) s_cur = t;
            nvs_close(h);
        }
        s_loaded = true;
    }
    return &s_cur;
}

bool home_custom_set(const hc_state_t *st) {
    uint8_t blob[HC_BLOB_MAX];
    hc_state_t t = *st;
    hc_sanitize(&t);
    const size_t n = hc_encode(&t, blob, sizeof(blob));
    nvs_handle_t h;
    if (!n || nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, KEY, blob, n);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return false;
    s_cur = t;
    s_loaded = true;
    return true;
}
