/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 11: see lock_plate_store.h. */
#include "lock_plate_store.h"
#include "kiiko_board_config.h"
#include "nvs.h"

#define KEY "lock_plate_v1"
static lock_plate_t s_cur;
static bool s_loaded;

const lock_plate_t *lock_plate_get(void) {
    if (!s_loaded) {
        uint8_t blob[sizeof(lock_plate_t) + 16];
        size_t size = sizeof(blob);
        nvs_handle_t h;
        lp_defaults(&s_cur);
        if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
            lock_plate_t t;
            if (nvs_get_blob(h, KEY, blob, &size) == ESP_OK && lp_decode(&t, blob, size)) s_cur = t;
            nvs_close(h);
        }
        s_loaded = true;
    }
    return &s_cur;
}
bool lock_plate_set(const lock_plate_t *p) {
    uint8_t blob[sizeof(lock_plate_t) + 16];
    lock_plate_t t = *p;
    lp_sanitize(&t);
    size_t n = lp_encode(&t, blob, sizeof(blob));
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
uint64_t lock_plate_key(void) {
    uint8_t blob[sizeof(lock_plate_t) + 16];
    size_t n = lp_encode(lock_plate_get(), blob, sizeof(blob));
    uint64_t k = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < n; ++i) k = (k ^ blob[i]) * UINT64_C(1099511628211);
    return k;
}
