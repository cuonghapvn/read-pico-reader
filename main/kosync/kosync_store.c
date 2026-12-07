/* SPDX-License-Identifier: Apache-2.0
 * KOSync account in NVS (vi profile wave 6a), same style as opds_store.c.
 */
#include "kosync_store.h"
#include <string.h>
#include "esp_random.h"
#include "kiiko_board_config.h"
#include "nvs.h"

#define KOSYNC_STORE_KEY "kosync_v1"
#define KOSYNC_STORE_MAGIC UINT32_C(0x4B4F5331)
typedef struct { uint32_t magic; kosync_cfg_t cfg; } kosync_blob_t;

void kosync_cfg_wipe(kosync_cfg_t *c) {
    volatile char *p = (volatile char *)c;
    for (size_t i = 0; i < sizeof(*c); ++i) p[i] = 0;
}
static bool terminated(const char *s, size_t cap) { return memchr(s, 0, cap) != NULL; }

bool kosync_store_load(kosync_cfg_t *out) {
    static kosync_blob_t blob;  /* UI thread only; wiped after copying */
    bool loaded = false;
    kosync_cfg_defaults(out);
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        size_t size = sizeof(blob);
        if (nvs_get_blob(h, KOSYNC_STORE_KEY, &blob, &size) == ESP_OK && size == sizeof(blob) && blob.magic == KOSYNC_STORE_MAGIC &&
            terminated(blob.cfg.server, sizeof(blob.cfg.server)) && terminated(blob.cfg.user, sizeof(blob.cfg.user)) &&
            terminated(blob.cfg.key, sizeof(blob.cfg.key)) && terminated(blob.cfg.device_id, sizeof(blob.cfg.device_id)) &&
            blob.cfg.match <= KOSYNC_MATCH_FILENAME && kosync_url_valid(blob.cfg.server, sizeof(blob.cfg.server))) {
            *out = blob.cfg;
            loaded = true;
        }
        nvs_close(h);
    }
    memset(&blob, 0, sizeof(blob));
    return loaded;
}
esp_err_t kosync_store_save(kosync_cfg_t *cfg) {
    static kosync_blob_t blob;
    if (!cfg->device_id[0]) {
        uint8_t r[16]; esp_fill_random(r, sizeof(r));
        static const char hex[] = "0123456789abcdef";
        for (int i = 0; i < 16; ++i) { cfg->device_id[i * 2] = hex[r[i] >> 4]; cfg->device_id[i * 2 + 1] = hex[r[i] & 15]; }
        cfg->device_id[32] = 0;
    }
    memset(&blob, 0, sizeof(blob));
    blob.magic = KOSYNC_STORE_MAGIC; blob.cfg = *cfg;
    nvs_handle_t h;
    esp_err_t err = nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, KOSYNC_STORE_KEY, &blob, sizeof(blob));
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    memset(&blob, 0, sizeof(blob));
    return err;
}
esp_err_t kosync_store_clear(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_erase_key(h, KOSYNC_STORE_KEY);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
#define KOSYNC_AUTO_KEY "kosync_auto"
bool kosync_store_auto_get(void) {
    nvs_handle_t h;
    uint8_t v = 0;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return false;
    if (nvs_get_u8(h, KOSYNC_AUTO_KEY, &v) != ESP_OK) v = 0;
    nvs_close(h);
    return v == 1;
}
esp_err_t kosync_store_auto_set(bool on) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, KOSYNC_AUTO_KEY, on ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
