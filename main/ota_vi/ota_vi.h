/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 10a: own OTA channel, device-side API (NVS channel, build number, TF import, PSA verify).
 * The simulator provides stubs for the UI-facing calls (tools/simulator/src/services.c).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ota_vi_core.h"

#define OTA_VI_CARD_FILE "/sdcard/.readpico/ota.txt"

uint32_t ota_vi_build(void);                                   /* compile-time build number (hq/build.sh, KIIKO_VI_BUILD) */
const uint8_t *ota_vi_pubkey(void);                            /* 65-byte point, all zero until hq/ota_keygen.sh ran */
bool ota_vi_channel_load(ota_vi_channel_t *out);               /* NVS ota_vi_v1 */
bool ota_vi_channel_configured(void);
bool ota_vi_channel_host(char *out, size_t cap);               /* host for the status line, never the token */
/// Import /sdcard/.readpico/ota.txt, save, delete the file. Returns true on success; msg = Vietnamese result line.
bool ota_vi_import_card(char *msg, size_t cap);
int ota_vi_psa_verify(const uint8_t pub[65], const uint8_t *msg, size_t len, const uint8_t sig[64]);
