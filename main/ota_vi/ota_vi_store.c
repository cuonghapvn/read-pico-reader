/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 10a: own OTA channel storage (NVS blob ota_vi_v1), TF import and the PSA signature check.
 * The token is never logged, never shown, and the blob is wiped from RAM after use.
 */
#include "ota_vi.h"
#include <stdio.h>
#include <string.h>
#include "kiiko_board_config.h"
#include "nvs.h"
#include "ota_pubkey.h"
#include "psa/crypto.h"

#define OTA_VI_KEY "ota_vi_v1"
#define OTA_VI_MAGIC UINT32_C(0x4F544131)
typedef struct { uint32_t magic; ota_vi_channel_t ch; } blob_t;

const uint8_t *ota_vi_pubkey(void) { return OTA_VI_PUBKEY_BYTES; }

bool ota_vi_channel_load(ota_vi_channel_t *out) {
    static blob_t blob;   /* UI/worker threads never overlap on this: the worker only loads once per run */
    bool ok = false;
    memset(out, 0, sizeof(*out));
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        size_t size = sizeof(blob);
        if (nvs_get_blob(h, OTA_VI_KEY, &blob, &size) == ESP_OK && size == sizeof(blob) && blob.magic == OTA_VI_MAGIC &&
            memchr(blob.ch.url, 0, sizeof(blob.ch.url)) && memchr(blob.ch.token, 0, sizeof(blob.ch.token)) &&
            ota_vi_url_ok(blob.ch.url) && ota_vi_token_ok(blob.ch.token)) {
            *out = blob.ch;
            ok = true;
        }
        nvs_close(h);
    }
    memset(&blob, 0, sizeof(blob));
    return ok;
}
bool ota_vi_channel_configured(void) {
    ota_vi_channel_t ch;
    bool ok = ota_vi_channel_load(&ch);
    memset(&ch, 0, sizeof(ch));
    return ok;
}
bool ota_vi_channel_host(char *out, size_t cap) {
    ota_vi_channel_t ch;
    bool ok = ota_vi_channel_load(&ch);
    if (ok) ota_vi_url_host(ch.url, out, cap); else if (cap) out[0] = 0;
    memset(&ch, 0, sizeof(ch));
    return ok;
}
static bool channel_save(const ota_vi_channel_t *ch) {
    static blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = OTA_VI_MAGIC; blob.ch = *ch;
    nvs_handle_t h;
    esp_err_t err = nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, OTA_VI_KEY, &blob, sizeof(blob));
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    memset(&blob, 0, sizeof(blob));
    return err == ESP_OK;
}
bool ota_vi_import_card(char *msg, size_t cap) {
    static char text[1100];
    ota_vi_channel_t ch;
    FILE *f = fopen(OTA_VI_CARD_FILE, "rb");
    if (!f) { snprintf(msg, cap, "Không thấy tệp .readpico/ota.txt trên thẻ nhớ"); return false; }
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    bool too_big = !feof(f) && n == sizeof(text) - 1;
    fclose(f);
    ota_vi_err_t e = too_big ? OTA_VI_E_FORMAT : ota_vi_channel_parse(text, n, &ch);
    memset(text, 0, sizeof(text));
    if (e != OTA_VI_OK) { snprintf(msg, cap, "%s", ota_vi_err_text(e)); memset(&ch, 0, sizeof(ch)); return false; }
    bool saved = channel_save(&ch);
    memset(&ch, 0, sizeof(ch));
    if (!saved) { snprintf(msg, cap, "Không lưu được kênh vào bộ nhớ máy"); return false; }
    if (remove(OTA_VI_CARD_FILE) != 0) snprintf(msg, cap, "Đã nhập kênh. Hãy tự xoá ota.txt khỏi thẻ nhớ");
    else snprintf(msg, cap, "Đã nhập kênh và xoá ota.txt khỏi thẻ nhớ");
    return true;
}
int ota_vi_psa_verify(const uint8_t pub[65], const uint8_t *msg, size_t len, const uint8_t sig[64]) {
    if (psa_crypto_init() != PSA_SUCCESS) return -1;
    psa_key_attributes_t at = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&at, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&at, 256);
    psa_set_key_usage_flags(&at, PSA_KEY_USAGE_VERIFY_MESSAGE);
    psa_set_key_algorithm(&at, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_key_id_t id = 0;
    if (psa_import_key(&at, pub, 65, &id) != PSA_SUCCESS) return -1;
    psa_status_t st = psa_verify_message(id, PSA_ALG_ECDSA(PSA_ALG_SHA_256), msg, len, sig, 64);
    psa_destroy_key(id);
    return st == PSA_SUCCESS ? 0 : -1;
}
