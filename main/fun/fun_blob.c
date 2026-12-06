/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: shared pure helpers of the tools/games (record framing, day numbers, PRNG, text). */
#include "fun_blob.h"
#include <string.h>

uint32_t fun_fnv1a(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

size_t fun_blob_pack(uint32_t magic, uint16_t version, const void *data, size_t len, uint8_t *out, size_t cap) {
    if (len > 65535u || cap < FUN_BLOB_HEADER + len) return 0;
    put32(out, magic);
    out[4] = (uint8_t)version; out[5] = (uint8_t)(version >> 8);
    out[6] = (uint8_t)len; out[7] = (uint8_t)(len >> 8);
    put32(out + 8, fun_fnv1a(data, len));
    memcpy(out + FUN_BLOB_HEADER, data, len);
    return FUN_BLOB_HEADER + len;
}

bool fun_blob_unpack(uint32_t magic, uint16_t version, const uint8_t *in, size_t n, void *data, size_t len) {
    if (!in || n != FUN_BLOB_HEADER + len || get32(in) != magic) return false;
    if ((uint16_t)(in[4] | in[5] << 8) != version || (size_t)(in[6] | in[7] << 8) != len) return false;
    if (get32(in + 8) != fun_fnv1a(in + FUN_BLOB_HEADER, len)) return false;
    memcpy(data, in + FUN_BLOB_HEADER, len);
    return true;
}

int32_t fun_local_day(int64_t utc_sec, int32_t offset_sec) {
    int64_t t = utc_sec + offset_sec;
    return (int32_t)(t >= 0 ? t / 86400 : -((-t + 86399) / 86400));
}
int fun_weekday(int32_t day) { return (int)(((day % 7) + 7 + 4) % 7); }   /* 1970-01-01 was a Thursday */

uint32_t fun_rand(uint32_t *state) {
    uint32_t x = *state ? *state : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *state = x;
}
uint32_t fun_rand_below(uint32_t *state, uint32_t n) { return n ? fun_rand(state) % n : 0; }

void fun_trim(char *s) {
    size_t n = strlen(s), a = 0;
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = 0;
    while (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r') a++;
    if (a) memmove(s, s + a, n - a + 1);
}
void fun_copy_utf8(char *out, size_t cap, const char *in) {
    if (!cap) return;
    size_t n = strlen(in ? in : "");
    if (n >= cap) { n = cap - 1; while (n && ((unsigned char)in[n] & 0xC0) == 0x80) --n; }
    if (n) memcpy(out, in, n);
    out[n] = 0;
}

/* civil date <-> day number (proleptic Gregorian, H. Hinnant's algorithm) */
int32_t fun_days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
void fun_civil_from_days(int32_t z, int *y, int *m, int *d) {
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = yoe + era * 400 + (*m <= 2);
}
