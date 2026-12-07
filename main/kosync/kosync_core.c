/* SPDX-License-Identifier: Apache-2.0
 * KOSync core (vi profile wave 6a): document id, account rules, progress JSON, position mapping.
 * Ported in part from CrossPoint Reader lib/KOReaderSync (MIT, Copyright (c) 2025 CrossPoint Reader
 * organization; see LICENSE-CrossPoint.txt): KOReaderDocumentId, ProgressMapper (chapter level), ProgressComparison.
 */
#include "kosync.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---------- document id ---------- */
bool kosync_doc_id_valid(const char *id) {
    if (!id || strlen(id) != 32) return false;
    for (int i = 0; i < 32; ++i) if (!isxdigit((unsigned char)id[i])) return false;
    return true;
}
bool kosync_doc_id_content(const char *path, char out[33]) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    kosync_md5_t md5;
    kosync_md5_init(&md5);
    uint8_t buf[1024];
    bool ok = true;
    /* KOReader: i = -1..10, offset 1024 << 2i; i = -1 shifts out to 0. Offsets only grow, so stop at the first miss. */
    for (int i = -1; i <= 10 && ok; ++i) {
        long offset = i < 0 ? 0 : (long)(1024u << (2 * i));
        if (fseek(f, offset, SEEK_SET) != 0) break;
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n == 0) { ok = !ferror(f); break; }    /* end of file ends the sampling; a read error is not a hash */
        kosync_md5_update(&md5, buf, n);
    }
    fclose(f);
    if (!ok) return false;
    kosync_md5_hex(&md5, out);
    return true;
}
bool kosync_doc_id_filename(const char *path, char out[33]) {
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    if (!*name) return false;
    kosync_md5_string(name, out);
    return true;
}

/* ---------- account ---------- */
void kosync_cfg_defaults(kosync_cfg_t *c) {
    memset(c, 0, sizeof(*c));
    snprintf(c->server, sizeof(c->server), "%s", KOSYNC_DEFAULT_SERVER);
}
bool kosync_cfg_has_account(const kosync_cfg_t *c) { return c->user[0] && strlen(c->key) == 32; }

static const char *authority(const char *url, size_t *len) {
    const char *p;
    if (!strncasecmp(url, "https://", 8)) p = url + 8;
    else if (!strncasecmp(url, "http://", 7)) p = url + 7;
    else return NULL;
    size_t n = strcspn(p, "/?#");
    *len = n;
    return p;
}
bool kosync_url_valid(const char *url, size_t cap) {
    if (!url || strlen(url) >= cap) return false;
    for (const unsigned char *p = (const unsigned char *)url; *p; ++p) if (*p <= ' ' || *p == 0x7f) return false;
    size_t n;
    const char *a = authority(url, &n);
    if (!a || !n) return false;
    for (size_t i = 0; i < n; ++i) if (a[i] == '@' || a[i] == '\\') return false;   /* no user-info: http://10.0.0.1@evil */
    return a[0] != ':';
}
static bool private_ipv4(const char *a, size_t n) {
    char host[64];
    const char *colon = memchr(a, ':', n);
    size_t hn = colon ? (size_t)(colon - a) : n;
    if (hn == 0 || hn >= sizeof(host)) return false;
    memcpy(host, a, hn); host[hn] = 0;
    if (colon) for (const char *p = colon + 1; p < a + n; ++p) if (!isdigit((unsigned char)*p)) return false;
    unsigned o[4]; int pos = 0;
    if (sscanf(host, "%u.%u.%u.%u%n", &o[0], &o[1], &o[2], &o[3], &pos) != 4 || host[pos]) return false;
    for (int i = 0; i < 4; ++i) if (o[i] > 255) return false;
    for (const char *p = host; *p; ++p) {
        if (!isdigit((unsigned char)*p) && *p != '.') return false;
        if (*p == '0' && (p == host || p[-1] == '.') && isdigit((unsigned char)p[1])) return false;   /* 010.x may be octal */
    }
    return o[0] == 10 || o[0] == 127 || (o[0] == 192 && o[1] == 168) || (o[0] == 172 && o[1] >= 16 && o[1] <= 31);
}
bool kosync_url_key_allowed(const char *url) {
    if (!url || !kosync_url_valid(url, 4096)) return false;
    if (!strncasecmp(url, "https://", 8)) return true;
    size_t n; const char *a = authority(url, &n);
    return a && private_ipv4(a, n);
}
void kosync_url_normalize(char *url) {
    char *s = url;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == '/')) --n;
    memmove(url, s, n); url[n] = 0;
}
const char *kosync_cfg_check(const kosync_cfg_t *c) {
    if (!kosync_url_valid(c->server, sizeof(c->server))) return "Địa chỉ máy chủ phải bắt đầu bằng http:// hoặc https://";
    if (!c->user[0]) return "Hãy nhập tên đăng nhập";
    for (const unsigned char *p = (const unsigned char *)c->user; *p; ++p) if (*p < 0x20 || *p == 0x7f) return "Tên đăng nhập có ký tự không hợp lệ";
    if (!kosync_doc_id_valid(c->key)) return "Hãy nhập mật khẩu";
    return NULL;
}

/* ---------- progress JSON ---------- */
static size_t put_str(char *out, size_t cap, size_t n, const char *s) {
    if (n >= cap) return cap;
    out[n++] = '"';
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        char esc[8]; size_t k;
        if (*p == '"' || *p == '\\') { esc[0] = '\\'; esc[1] = (char)*p; k = 2; }
        else if (*p < 0x20) k = (size_t)snprintf(esc, sizeof(esc), "\\u%04x", *p);
        else { esc[0] = (char)*p; k = 1; }
        if (n + k >= cap) return cap;
        memcpy(out + n, esc, k); n += k;
    }
    if (n + 1 >= cap) return cap;
    out[n++] = '"';
    return n;
}
size_t kosync_json_build_progress(char *out, size_t cap, const char *doc, const kosync_progress_t *p) {
    size_t n = 0;
    struct { const char *key; const char *val; } f[] = {{"document", doc}, {"progress", p->progress}};
    if (cap < 2) return 0;
    out[n++] = '{';
    for (unsigned i = 0; i < 2; ++i) {
        n = put_str(out, cap, n, f[i].key); if (n >= cap) return 0;
        out[n++] = ':';
        n = put_str(out, cap, n, f[i].val); if (n >= cap) return 0;
        out[n++] = ',';
    }
    float pct = isfinite(p->percentage) ? (p->percentage < 0 ? 0 : p->percentage > 1 ? 1 : p->percentage) : 0;
    int w = snprintf(out + n, cap - n, "\"percentage\":%.6f,", (double)pct);
    if (w < 0 || (size_t)w >= cap - n) return 0;
    n += (size_t)w;
    struct { const char *key; const char *val; } g[] = {{"device", p->device}, {"device_id", p->device_id}};
    for (unsigned i = 0; i < 2; ++i) {
        n = put_str(out, cap, n, g[i].key); if (n >= cap) return 0;
        out[n++] = ':';
        n = put_str(out, cap, n, g[i].val); if (n >= cap) return 0;
        if (n + 1 >= cap) return 0;
        out[n++] = i ? '}' : ',';
    }
    out[n] = 0;
    return n;
}

/* Tiny reader for one flat JSON object. */
static const char *skip_ws(const char *p, const char *e) { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; return p; }
/// Parse a JSON string at p (on the opening quote); decodes the common escapes into out (truncating) and returns
/// the position after the closing quote, or NULL.
static const char *read_string(const char *p, const char *e, char *out, size_t cap) {
    size_t n = 0;
    if (p >= e || *p != '"') return NULL;
    for (++p; p < e && *p != '"'; ++p) {
        char c = *p;
        if (c == '\\') {
            if (++p >= e) return NULL;
            switch (*p) {
                case 'n': c = '\n'; break; case 't': c = '\t'; break; case 'r': c = '\r'; break;
                case 'b': c = '\b'; break; case 'f': c = '\f'; break;
                case 'u': {     /* ASCII escapes decode, anything above 0x7f becomes '?' (only identifiers matter here) */
                    if (e - p < 5) return NULL;
                    unsigned v = 0;
                    for (int k = 1; k <= 4; ++k) {
                        if (!isxdigit((unsigned char)p[k])) return NULL;
                        v = v * 16 + (unsigned)(isdigit((unsigned char)p[k]) ? p[k] - '0' : (p[k] | 0x20) - 'a' + 10);
                    }
                    p += 4; c = v && v < 0x80 ? (char)v : '?';
                    break;
                }
                default: c = *p;
            }
        }
        if (out && n + 1 < cap) out[n++] = c;
    }
    if (p >= e) return NULL;
    if (out && cap) out[n] = 0;
    return p + 1;
}
/// Skip any JSON value (string, number, literal, object, array).
static const char *skip_value(const char *p, const char *e) {
    p = skip_ws(p, e);
    if (p >= e) return NULL;
    if (*p == '"') return read_string(p, e, NULL, 0);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        for (; p < e; ++p) {
            if (*p == '"') { p = read_string(p, e, NULL, 0); if (!p) return NULL; --p; }
            else if (*p == '{' || *p == '[') ++depth;
            else if (*p == '}' || *p == ']') { if (--depth == 0) return p + 1; }
        }
        return NULL;
    }
    while (p < e && *p != ',' && *p != '}' && *p != ']') ++p;
    return p;
}
bool kosync_json_parse_progress(const char *json, size_t len, kosync_progress_t *out) {
    const char *p = json, *e = json + len;
    bool have_progress = false, have_pct = false;
    memset(out, 0, sizeof(*out));
    p = skip_ws(p, e);
    if (p >= e || *p != '{') return false;
    for (++p;;) {
        char key[24];
        p = skip_ws(p, e);
        if (p >= e) return false;
        if (*p == '}') break;
        if (*p == ',') { ++p; continue; }
        if (!(p = read_string(p, e, key, sizeof(key)))) return false;
        p = skip_ws(p, e);
        if (p >= e || *p != ':') return false;
        p = skip_ws(p + 1, e);
        if (p >= e) return false;
        if (!strcmp(key, "progress") && *p == '"') { if (!(p = read_string(p, e, out->progress, sizeof(out->progress)))) return false; have_progress = true; }
        else if (!strcmp(key, "device") && *p == '"') { if (!(p = read_string(p, e, out->device, sizeof(out->device)))) return false; }
        else if (!strcmp(key, "device_id") && *p == '"') { if (!(p = read_string(p, e, out->device_id, sizeof(out->device_id)))) return false; }
        else if ((!strcmp(key, "percentage") || !strcmp(key, "timestamp")) && (*p == '-' || isdigit((unsigned char)*p))) {
            char num[40]; size_t n = 0;
            const char *q = p;
            while (q < e && n + 1 < sizeof(num) && (isdigit((unsigned char)*q) || strchr("+-.eE", *q))) num[n++] = *q++;
            num[n] = 0;
            if (key[0] == 'p') { double v = strtod(num, NULL); out->percentage = isfinite(v) ? (float)(v < 0 ? 0 : v > 1 ? 1 : v) : 0; have_pct = true; }
            else out->timestamp = (int64_t)strtod(num, NULL);
            p = q;
        } else if (!(p = skip_value(p, e))) return false;
    }
    return have_progress || have_pct;
}

/* ---------- position mapping ---------- */
static bool layout_ok(const kosync_layout_t *l) { return l && l->chapters >= 1 && l->total > 0 && l->start; }
static uint32_t chapter_end(const kosync_layout_t *l, uint32_t ch) { return ch + 1 < l->chapters ? l->start(l->ctx, ch + 1) : l->total; }

bool kosync_to_remote(const kosync_layout_t *l, uint32_t chapter, uint32_t byte_off, char *xpath, size_t cap, float *pct) {
    if (!layout_ok(l) || chapter >= l->chapters) return false;
    uint32_t start = l->start(l->ctx, chapter), end = chapter_end(l, chapter);
    if (start > l->total) start = l->total;
    if (end < start) end = start;
    if (byte_off > end - start) byte_off = end - start;
    int w = snprintf(xpath, cap, "/body/DocFragment[%u]/body", (unsigned)(chapter + 1));
    if (w < 0 || (size_t)w >= cap) return false;
    *pct = (float)((double)(start + byte_off) / (double)l->total);
    return true;
}
bool kosync_from_remote(const kosync_layout_t *l, const char *xpath, float pct, uint32_t *chapter, uint32_t *byte_off,
                        bool *chapter_from_xpath) {
    if (!layout_ok(l)) return false;
    if (!isfinite(pct) || pct < 0) pct = 0;
    if (pct > 1) pct = 1;
    uint32_t target = (uint32_t)((double)pct * (double)l->total);
    if (target >= l->total) target = l->total - 1;
    uint32_t ch = 0, found = 0;
    const char *frag = xpath ? strstr(xpath, "/body/DocFragment[") : NULL;
    if (frag) {
        const char *d = frag + 18; unsigned long n = 0; int digits = 0;
        for (; isdigit((unsigned char)*d) && digits < 9; ++d, ++digits) n = n * 10 + (unsigned long)(*d - '0');
        if (digits && *d == ']' && n >= 1 && n <= l->chapters) { ch = (uint32_t)(n - 1); found = 1; }
    }
    if (!found) {      /* last chapter whose start is not after the target */
        uint32_t lo = 0, hi = l->chapters - 1;
        while (lo < hi) { uint32_t mid = lo + (hi - lo + 1) / 2; if (l->start(l->ctx, mid) <= target) lo = mid; else hi = mid - 1; }
        ch = lo;
    }
    uint32_t start = l->start(l->ctx, ch), end = chapter_end(l, ch);
    *chapter = ch;
    *byte_off = (target >= start && target < end) ? target - start : 0;
    if (chapter_from_xpath) *chapter_from_xpath = found != 0;
    return true;
}
kosync_cmp_t kosync_compare(float local_pct, float remote_pct) {
    float d = local_pct - remote_pct;
    if (!isfinite(d) || fabsf(d) <= 0.001f) return KOSYNC_SAME;
    return d > 0 ? KOSYNC_LOCAL_AHEAD : KOSYNC_REMOTE_AHEAD;
}

bool kosync_doc_id(const kosync_cfg_t *c, const char *path, char out[33]) {
    return c->match == KOSYNC_MATCH_FILENAME ? kosync_doc_id_filename(path, out) : kosync_doc_id_content(path, out);
}
kosync_plan_t kosync_plan(bool have_remote, float local_pct, float remote_pct, bool remote_is_self) {
    if (!have_remote) return KOSYNC_PLAN_PUSH;
    switch (kosync_compare(local_pct, remote_pct)) {
    case KOSYNC_SAME: return KOSYNC_PLAN_SAME;
    case KOSYNC_LOCAL_AHEAD: return KOSYNC_PLAN_PUSH;
    default: return remote_is_self ? KOSYNC_PLAN_PUSH : KOSYNC_PLAN_ASK;
    }
}
void kosync_describe(uint32_t chapters, uint32_t chapter, float pct, char *out, size_t cap) {
    if (!isfinite(pct) || pct < 0) pct = 0;
    if (pct > 1) pct = 1;
    int p = (int)(pct * 100.0f + 0.5f);
    if (chapters > 1) snprintf(out, cap, "chương %u/%u · %d%%", (unsigned)chapter + 1, (unsigned)chapters, p);
    else snprintf(out, cap, "%d%%", p);
}
bool kosync_split_abs(const kosync_layout_t *l, uint32_t abs, uint32_t *chapter, uint32_t *byte_off) {
    if (!l || !l->chapters || !l->start) return false;
    uint32_t c = 0;
    while (c + 1 < l->chapters && l->start(l->ctx, c + 1) <= abs) ++c;
    uint32_t s = l->start(l->ctx, c);
    *chapter = c; *byte_off = abs > s ? abs - s : 0;
    return true;
}
