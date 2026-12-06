/* SPDX-License-Identifier: Apache-2.0
 * OPDS catalog list in NVS (vi profile). Presets carry no credentials; the owner types them on the device.
 */
#include "opds_store.h"
#include <stdint.h>
#include <string.h>
#include "kiiko_board_config.h"
#include "nvs.h"

#define OPDS_STORE_KEY "opds_cat_v1"
#define OPDS_STORE_MAGIC UINT32_C(0x4F504431)
typedef struct {
    uint32_t magic;
    uint32_t count;
    opds_catalog_t items[OPDS_CATALOG_MAX];
} opds_blob_t;

static const opds_catalog_t s_presets[] = {
    {"Mê Truyện", "https://opds.cuongn.com/opds", "", ""},
    {"Mê Truyện (Mac)", "http://192.168.0.11:8080/opds", "", ""},
    {"Kho Sách tiếng Việt", "https://khosach.mnd.vn/api/opds", "", ""},
    {"Project Gutenberg", "https://www.gutenberg.org/ebooks.opds/", "", ""},
};

void opds_catalog_wipe(opds_catalog_t *c) {
    volatile char *p = (volatile char *)c;
    for (size_t i = 0; i < sizeof(*c); ++i) p[i] = 0;
}
static bool terminated(const char *s, size_t cap) { return memchr(s, 0, cap) != NULL; }
static bool valid(const opds_catalog_t *c) {
    return terminated(c->name, sizeof(c->name)) && terminated(c->url, sizeof(c->url)) && terminated(c->user, sizeof(c->user)) &&
           terminated(c->pass, sizeof(c->pass)) && c->name[0] && c->url[0];
}
unsigned opds_store_load(opds_catalog_t out[OPDS_CATALOG_MAX]) {
    static opds_blob_t blob;  /* UI thread only; wiped after copying */
    unsigned count = 0;
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        size_t size = sizeof(blob);
        if (nvs_get_blob(h, OPDS_STORE_KEY, &blob, &size) == ESP_OK && size == sizeof(blob) && blob.magic == OPDS_STORE_MAGIC &&
            blob.count <= OPDS_CATALOG_MAX) {
            count = blob.count;
            for (unsigned i = 0; i < count; ++i) if (!valid(&blob.items[i])) count = 0;
            if (count) memcpy(out, blob.items, count * sizeof(opds_catalog_t));
            else count = 0;
            if (!blob.count) { nvs_close(h); memset(&blob, 0, sizeof(blob)); return 0; }  /* user deleted every catalog */
        }
        nvs_close(h);
    }
    memset(&blob, 0, sizeof(blob));
    if (!count) {
        count = sizeof(s_presets) / sizeof(s_presets[0]);
        memcpy(out, s_presets, sizeof(s_presets));
    }
    return count;
}
esp_err_t opds_store_save(const opds_catalog_t *list, unsigned count) {
    if (count > OPDS_CATALOG_MAX) return ESP_ERR_INVALID_ARG;
    static opds_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = OPDS_STORE_MAGIC; blob.count = count;
    if (count) memcpy(blob.items, list, count * sizeof(opds_catalog_t));
    nvs_handle_t h;
    esp_err_t err = nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, OPDS_STORE_KEY, &blob, sizeof(blob));
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    memset(&blob, 0, sizeof(blob));
    return err;
}
