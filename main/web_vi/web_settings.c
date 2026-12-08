/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 26: see web_settings.h. */
#include "web_settings.h"
#include <stdio.h>
#include <string.h>

static const char *const NAMES[WVS_COUNT] = {
    "home", "shelf", "font", "lock", "noteframe", "turn", "frame", "bigtext", "lunar", "batt", "kosync",
};

const char *wvs_name(wvs_key_t key) { return (unsigned)key < WVS_COUNT ? NAMES[key] : ""; }

static bool in(long v, const int *list, size_t n) {
    for (size_t i = 0; i < n; ++i) if (v == list[i]) return true;
    return false;
}

bool wvs_valid(wvs_key_t key, long v) {
    static const int home[] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12};  /* APP_HOME_*, id 3 retired */
    static const int shelf[] = {1, 2, 5, 6};                            /* dark rail, acrylic, list, liquid glass */
    static const int lock[] = {0, 1, 2, 4, 5, 6};                       /* 3 = transparent cover needs a PNG picked on the device */
    switch (key) {
    case WVS_HOME: return in(v, home, sizeof home / sizeof *home);
    case WVS_SHELF: return in(v, shelf, sizeof shelf / sizeof *shelf);
    case WVS_FONT: return v >= 100 && v <= 200 && v % 10 == 0;
    case WVS_LOCK: return in(v, lock, sizeof lock / sizeof *lock);
    case WVS_NOTEFRAME: return v >= 0 && v <= 3;
    case WVS_TURN: return v >= 0 && v <= 2;
    case WVS_FRAME: return v >= 0 && v <= 4;
    case WVS_BIGTEXT: case WVS_LUNAR: case WVS_BATT: case WVS_KOSYNC: return v == 0 || v == 1;
    default: return false;
    }
}

static const char *skip(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    return p;
}

int wvs_parse(const char *body, size_t len, wvs_cmd_t *out) {
    if (!body || !out || len == 0 || len > WVS_BODY_MAX) return WVS_ERR_SYNTAX;
    const char *p = body, *end = body + len;
    int key = -1, have_key = 0, have_val = 0;
    long value = 0;
    p = skip(p, end);
    if (p >= end || *p++ != '{') return WVS_ERR_SYNTAX;
    for (int member = 0; member < 2; ++member) {
        p = skip(p, end);
        if (p >= end || *p++ != '"') return WVS_ERR_SYNTAX;
        const char *s = p;
        while (p < end && *p != '"' && *p != '\\' && (unsigned char)*p >= 0x20) ++p;
        if (p >= end || *p != '"') return WVS_ERR_SYNTAX;
        size_t n = (size_t)(p - s);
        ++p;
        p = skip(p, end);
        if (p >= end || *p++ != ':') return WVS_ERR_SYNTAX;
        p = skip(p, end);
        if (n == 3 && !memcmp(s, "key", 3)) {
            if (have_key || p >= end || *p++ != '"') return WVS_ERR_SYNTAX;
            const char *v = p;
            while (p < end && *p != '"' && *p != '\\' && (unsigned char)*p >= 0x20) ++p;
            if (p >= end || *p != '"') return WVS_ERR_SYNTAX;
            size_t vn = (size_t)(p - v);
            ++p;
            key = -1;
            for (int k = 0; k < WVS_COUNT; ++k)
                if (strlen(NAMES[k]) == vn && !memcmp(NAMES[k], v, vn)) key = k;
            have_key = 1;
        } else if (n == 5 && !memcmp(s, "value", 5)) {
            if (have_val) return WVS_ERR_SYNTAX;
            int digits = 0;
            long acc = 0;
            while (p < end && *p >= '0' && *p <= '9' && digits < 5) { acc = acc * 10 + (*p++ - '0'); ++digits; }
            if (!digits || (p < end && *p >= '0' && *p <= '9')) return WVS_ERR_SYNTAX;
            value = acc;
            have_val = 1;
        } else {
            return WVS_ERR_SYNTAX;  /* unknown member */
        }
        p = skip(p, end);
        if (member == 0) { if (p >= end || *p++ != ',') return WVS_ERR_SYNTAX; }
    }
    if (p >= end || *p++ != '}') return WVS_ERR_SYNTAX;
    if (skip(p, end) != end) return WVS_ERR_SYNTAX;
    if (!have_key || !have_val) return WVS_ERR_SYNTAX;
    if (key < 0) return WVS_ERR_KEY;
    if (!wvs_valid((wvs_key_t)key, value)) return WVS_ERR_VALUE;
    out->key = (wvs_key_t)key;
    out->value = (int)value;
    return WVS_OK;
}

size_t wvs_format(char *buf, size_t cap, const int vals[WVS_COUNT], int battery, int charging, int wallpaper) {
    size_t n = 0;
    int w = snprintf(buf, cap, "{");
    if (w < 0 || (size_t)w >= cap) return 0;
    n = (size_t)w;
    for (int k = 0; k < WVS_COUNT; ++k) {
        w = snprintf(buf + n, cap - n, "\"%s\":%d,", NAMES[k], vals[k]);
        if (w < 0 || (size_t)w >= cap - n) return 0;
        n += (size_t)w;
    }
    w = snprintf(buf + n, cap - n, "\"battery\":%d,\"charging\":%d,\"wallpaper\":%d}", battery, charging ? 1 : 0, wallpaper ? 1 : 0);
    if (w < 0 || (size_t)w >= cap - n) return 0;
    return n + (size_t)w;
}
