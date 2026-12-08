/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 25b: see keymap25_store.h. */
#include "keymap25_store.h"
#include "kiiko_board_config.h"
#include "nvs.h"

#define KEY_KM "keymap25_v1"
static km_map_t s_map;
static bool s_loaded;
static void load_(void) {
    if (s_loaded) return;
    s_loaded = true;
    km_defaults(&s_map);
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return;
    uint8_t blob[KM_BLOB_MAX + 8];
    size_t len = sizeof blob;
    if (nvs_get_blob(h, KEY_KM, blob, &len) == ESP_OK) (void)km_decode(blob, len, &s_map);
    nvs_close(h);
}
km_action_t km_get(km_slot_t slot) { load_(); return slot < KM_SLOTS ? (km_action_t)s_map.action[slot] : KM_DEFAULT; }
bool km_set(km_slot_t slot, km_action_t action) {
    load_();
    if (slot >= KM_SLOTS || !km_action_valid(action)) return false;
    km_map_t next = s_map;
    next.action[slot] = (uint8_t)action;
    uint8_t blob[KM_BLOB_MAX];
    size_t len = km_encode(&next, blob);
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, KEY_KM, blob, len);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return false;
    s_map = next;
    return true;
}
