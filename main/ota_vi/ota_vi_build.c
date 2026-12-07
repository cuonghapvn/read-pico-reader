/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 10a: build number. KIIKO_VI_BUILD comes from hq/build.sh (UTC yymmddHHMM) via CMake.
 * hq/ota_publish.sh reads the same number back from the image by the marker "KVIBUILD:<n>:".
 */
#include "ota_vi.h"
#ifndef KIIKO_VI_BUILD
#define KIIKO_VI_BUILD 0
#endif
#define OTA_VI_STR2(x) #x
#define OTA_VI_STR(x) OTA_VI_STR2(x)
static const char k_marker[] = "KVIBUILD:" OTA_VI_STR(KIIKO_VI_BUILD) ":";
uint32_t ota_vi_build(void) {
    uint32_t v = 0;                                      /* parsed from the marker so the linker keeps it */
    for (const char *p = k_marker + 9; *p >= '0' && *p <= '9'; ++p) v = v * 10 + (uint32_t)(*p - '0');
    return v;
}
