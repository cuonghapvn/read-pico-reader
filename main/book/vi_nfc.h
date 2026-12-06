/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile: compose Latin/Vietnamese NFD pairs (base + U+0300..U+036F) into precomposed code points while book
 * text is written, because the renderer does not position combining marks. Table: tools/gen_vi_nfc.py.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "vi_nfc_table.inc"

static inline size_t vi_nfc_encode(uint32_t cp, unsigned char *out) {
    if (cp < 0x80) { out[0] = (unsigned char)cp; return 1; }
    if (cp < 0x800) { out[0] = (unsigned char)(0xc0 | (cp >> 6)); out[1] = (unsigned char)(0x80 | (cp & 63)); return 2; }
    out[0] = (unsigned char)(0xe0 | (cp >> 12)); out[1] = (unsigned char)(0x80 | ((cp >> 6) & 63));
    out[2] = (unsigned char)(0x80 | (cp & 63)); return 3;
}

/* Last code point of buf[0..len) (BMP only); returns its byte length or 0 when malformed/not BMP. */
static inline size_t vi_nfc_last(const unsigned char *buf, size_t len, uint32_t *cp) {
    for (size_t n = 1; n <= 3 && n <= len; ++n) {
        unsigned char c = buf[len - n];
        if ((c & 0xc0) == 0x80) continue;
        if (n == 1 && c < 0x80) { *cp = c; return 1; }
        if (n == 2 && (c & 0xe0) == 0xc0) { *cp = ((uint32_t)(c & 0x1f) << 6) | (buf[len - 1] & 63); return *cp >= 0x80 ? 2 : 0; }
        if (n == 3 && (c & 0xf0) == 0xe0) {
            *cp = ((uint32_t)(c & 0x0f) << 12) | ((uint32_t)(buf[len - 2] & 63) << 6) | (buf[len - 1] & 63);
            return *cp >= 0x800 ? 3 : 0;
        }
        return 0;
    }
    return 0;
}

/* If `mark` (U+0300..U+036F) composes with the last code point of buf, rewrite that code point in place and return
 * the new length; otherwise return 0 and leave buf unchanged. The composed form is never longer than
 * old-last + mark (2 bytes), so a caller that already reserved room for the mark needs no more. */
static inline size_t vi_nfc_merge(unsigned char *buf, size_t len, uint32_t mark) {
    if (mark < 0x300 || mark > 0x36f) return 0;
    uint32_t base, key;
    size_t last = vi_nfc_last(buf, len, &base);
    if (!last || base < 0x41 || base > 0x1ef9) return 0;
    key = (base << 16) | mark;
    size_t lo = 0, hi = sizeof(vi_nfc_keys) / sizeof(vi_nfc_keys[0]);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (vi_nfc_keys[mid] == key) {
            size_t n = vi_nfc_encode(vi_nfc_comp[mid], buf + len - last);
            return len - last + n;
        }
        if (vi_nfc_keys[mid] < key) lo = mid + 1; else hi = mid;
    }
    return 0;
}
