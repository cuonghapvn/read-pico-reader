/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 9: see vi_prefs.h.
 */
#include "vi_prefs.h"
#include <stdint.h>
#include "kiiko_board_config.h"
#include "nvs.h"
#include "reader_rotate.h"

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
        if (nvs_get_u8(h, KEY, &raw) == ESP_OK && (raw & VALID)) s_mask = raw & 0x7f;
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

int vi_page_frame_style(void) {
    load();
    if (!(s_mask & (1u << VI_PREF_PAGE_FRAME))) return RR_FRAME_OFF;
    return RR_FRAME_PAPER + ((s_mask >> 5) & 3);
}
bool vi_page_frame_set_style(int style) {
    load();
    if (style < 0 || style >= RR_FRAME_COUNT) return false;
    uint8_t next = (uint8_t)(s_mask & ~((1u << VI_PREF_PAGE_FRAME) | (3u << 5)));
    if (style) next = (uint8_t)(next | (1u << VI_PREF_PAGE_FRAME) | ((style - RR_FRAME_PAPER) << 5));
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
int vi_page_frame_inset(void) { return rr_frame_inset(vi_page_frame_style()); }

/* shortcut: 32-bit FNV-1a of the path as the key, a hash collision would share one orientation between two books, which
 * only costs a tap on "Xoay"; upgrade to the book progress record if that ever matters. */
static bool rot_key(const char *path, char key[16]) {
    if (!path || !path[0]) return false;
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p) hash = (hash ^ *p) * 16777619u;
    static const char hex[] = "0123456789abcdef";
    key[0] = 'r'; key[1] = 'o'; key[2] = 't'; key[3] = '_';
    for (int i = 0; i < 8; ++i) key[4 + i] = hex[(hash >> (28 - 4 * i)) & 15];
    key[12] = 0;
    return true;
}
int vi_book_rot_get(const char *path) {
    char key[16];
    nvs_handle_t h;
    uint8_t v = 0;
    if (!rot_key(path, key) || nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return 0;
    if (nvs_get_u8(h, key, &v) != ESP_OK) v = 0;
    nvs_close(h);
    return rr_clamp_orient(v);
}
bool vi_book_rot_set(const char *path, int rot) {
    char key[16];
    nvs_handle_t h;
    rot = rr_clamp_orient(rot);
    if (!rot_key(path, key) || nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = rot ? nvs_set_u8(h, key, (uint8_t)rot) : nvs_erase_key(h, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}
