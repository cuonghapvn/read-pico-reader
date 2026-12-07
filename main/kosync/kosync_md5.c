/* SPDX-License-Identifier: Apache-2.0
 * MD5 (RFC 1321), small portable implementation. Used for the KOReader document id and the account key
 * (md5 of the password); MD5 here is a protocol requirement, not a security choice.
 */
#include <string.h>
#include "kosync.h"

static const uint32_t K[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
static const uint8_t R[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20,
                              5, 9, 14, 20, 5, 9, 14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                              6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void block(uint32_t s[4], const uint8_t p[64]) {
    uint32_t m[16], a = s[0], b = s[1], c = s[2], d = s[3];
    for (int i = 0; i < 16; ++i) m[i] = (uint32_t)p[i * 4] | (uint32_t)p[i * 4 + 1] << 8 | (uint32_t)p[i * 4 + 2] << 16 | (uint32_t)p[i * 4 + 3] << 24;
    for (int i = 0; i < 64; ++i) {
        uint32_t f; int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        uint32_t t = d; d = c; c = b;
        b = b + ROL(a + f + K[i] + m[g], R[i]);
        a = t;
    }
    s[0] += a; s[1] += b; s[2] += c; s[3] += d;
}
void kosync_md5_init(kosync_md5_t *c) {
    c->s[0] = 0x67452301; c->s[1] = 0xefcdab89; c->s[2] = 0x98badcfe; c->s[3] = 0x10325476;
    c->bytes = 0;
}
void kosync_md5_update(kosync_md5_t *c, const void *data, size_t len) {
    const uint8_t *p = data;
    size_t fill = (size_t)(c->bytes & 63);
    c->bytes += len;
    if (fill) {
        size_t n = 64 - fill < len ? 64 - fill : len;
        memcpy(c->buf + fill, p, n); p += n; len -= n;
        if (fill + n < 64) return;
        block(c->s, c->buf);
    }
    for (; len >= 64; p += 64, len -= 64) block(c->s, p);
    if (len) memcpy(c->buf, p, len);
}
void kosync_md5_hex(kosync_md5_t *c, char out[33]) {
    uint64_t bits = c->bytes * 8;
    static const uint8_t pad[64] = {0x80};
    size_t fill = (size_t)(c->bytes & 63);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (8 * i));
    kosync_md5_update(c, pad, fill < 56 ? 56 - fill : 120 - fill);
    kosync_md5_update(c, len, 8);
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; ++i) {
        uint8_t v = (uint8_t)(c->s[i / 4] >> (8 * (i % 4)));
        out[i * 2] = hex[v >> 4]; out[i * 2 + 1] = hex[v & 15];
    }
    out[32] = 0;
}
void kosync_md5_string(const char *s, char out[33]) {
    kosync_md5_t c;
    kosync_md5_init(&c);
    kosync_md5_update(&c, s, strlen(s));
    kosync_md5_hex(&c, out);
}
