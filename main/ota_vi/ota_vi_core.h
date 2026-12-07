/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 10a: own OTA channel, pure core (no ESP, no network, no NVS).
 * Manifest (flat JSON, signed bytes), detached ECDSA P-256 signature (raw r||s as 128 hex chars),
 * channel config (https base URL + bearer token) and the update decision. The token is never logged here.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OTA_VI_BOARD "metalio47"
#define OTA_VI_PROFILE "vi"
#define OTA_VI_URL_MAX 160
#define OTA_VI_TOKEN_MAX 96
#define OTA_VI_MANIFEST_MAX 4096
#define OTA_VI_IMAGE_MAX 0x500000u

typedef enum {
    OTA_VI_OK = 0, OTA_VI_E_ARG, OTA_VI_E_FORMAT, OTA_VI_E_SIG, OTA_VI_E_NOKEY,
    OTA_VI_E_BOARD, OTA_VI_E_PROFILE, OTA_VI_E_TOO_OLD, OTA_VI_E_URL, OTA_VI_E_TOKEN, OTA_VI_E_SHA
} ota_vi_err_t;

typedef struct { char url[OTA_VI_URL_MAX + 1]; char token[OTA_VI_TOKEN_MAX + 1]; } ota_vi_channel_t;
typedef struct {
    char version[33], board[24], profile[8], sha256[65], path[96], notes[384];
    uint32_t build, size, min_build;
} ota_vi_manifest_t;

/// Signature check over the exact manifest bytes: pub = 65-byte uncompressed P-256 point, sig = 64 bytes r||s. Returns 0 when valid.
typedef int (*ota_vi_verify_fn)(const uint8_t pub[65], const uint8_t *msg, size_t msg_len, const uint8_t sig[64]);

const char *ota_vi_err_text(ota_vi_err_t e);                          /* short Vietnamese text, never contains secrets */
bool ota_vi_url_ok(const char *base);                                  /* https only, no userinfo/query/fragment, <= 160 */
bool ota_vi_token_ok(const char *token);                               /* 16..96 chars of [A-Za-z0-9._~+/=-] */
ota_vi_err_t ota_vi_channel_parse(const char *text, size_t len, ota_vi_channel_t *out);  /* TF file ota.txt: url= / token= */
void ota_vi_url_host(const char *base, char *out, size_t cap);         /* host[:port] for display */
bool ota_vi_join(const char *base, const char *rel, char *out, size_t cap);  /* base + "/" + rel */
bool ota_vi_path_ok(const char *rel);                                  /* fw/<name>.bin only */
ota_vi_err_t ota_vi_manifest_parse(const char *json, size_t len, ota_vi_manifest_t *m);
ota_vi_err_t ota_vi_verify(const uint8_t pub[65], const uint8_t *manifest, size_t len,
                           const char *sig_text, size_t sig_len, ota_vi_verify_fn fn);
/// OK + *newer: board/profile/minBuild checks, then build > current.
ota_vi_err_t ota_vi_decide(const ota_vi_manifest_t *m, uint32_t current_build, bool *newer);
bool ota_vi_sha_equal(const uint8_t digest[32], const char *hex64);
