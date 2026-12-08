/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 9: see vi_prefs.h.
 */
#include "vi_prefs.h"
#include <stdint.h>
#include "kiiko_board_config.h"
#include "nvs.h"

#define KEY "vi_prefs"
#define VALID 0x80
#define DEFAULTS ((1u << VI_PREF_BATTERY_PCT) | (1u << VI_PREF_AUTOCAP))
#define FRAME_INSET_PX 18

static uint8_t s_mask = DEFAULTS;
static bool s_loaded;

static void load(void) {
    if (s_loaded) return;
    nvs_handle_t h;
    uint8_t raw = 0;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u8(h, KEY, &raw) == ESP_OK && (raw & VALID)) s_mask = raw & 0x1f;
        nvs_close(h);
    }
    s_loaded = true;
}
bool vi_pref_get(vi_pref_t pref) { load(); return (s_mask >> pref) & 1u; }
bool vi_pref_set(vi_pref_t pref, bool on) {
    load();
    uint8_t next = on ? (uint8_t)(s_mask | (1u << pref)) : (uint8_t)(s_mask & ~(1u << pref));
    if (next == s_mask) return true;
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, KEY, (uint8_t)(next | VALID));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return false;
    s_mask = next;
    return true;
}
int vi_page_frame_inset(void) { return vi_pref_get(VI_PREF_PAGE_FRAME) ? FRAME_INSET_PX : 0; }
