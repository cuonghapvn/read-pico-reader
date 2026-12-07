/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 10a: own OTA channel, pure core. See ota_vi_core.h.
 */
#include "ota_vi_core.h"
#include <ctype.h>
#include <string.h>

const char *ota_vi_err_text(ota_vi_err_t e) {
    switch (e) {
    case OTA_VI_OK: return "Đã mới nhất";
    case OTA_VI_E_ARG: return "Tham số không hợp lệ";
    case OTA_VI_E_FORMAT: return "Tệp kênh hoặc bản tin không đúng định dạng";
    case OTA_VI_E_SIG: return "Chữ ký bản tin không hợp lệ, đã từ chối";
    case OTA_VI_E_NOKEY: return "Firmware chưa có khoá ký, không nhận bản tải";
    case OTA_VI_E_BOARD: return "Bản cập nhật không dành cho máy này";
    case OTA_VI_E_PROFILE: return "Bản cập nhật không thuộc cấu hình tiếng Việt";
    case OTA_VI_E_TOO_OLD: return "Cần nạp lại qua USB, bản hiện tại quá cũ để cập nhật trực tiếp";
    case OTA_VI_E_URL: return "Địa chỉ kênh phải bắt đầu bằng https://";
    case OTA_VI_E_TOKEN: return "Mã truy cập kênh không hợp lệ";
    case OTA_VI_E_SHA: return "Mã băm không khớp, đã bỏ bản tải";
    }
    return "Lỗi không rõ";
}

bool ota_vi_url_ok(const char *base) {
    if (!base || strncmp(base, "https://", 8)) return false;
    size_t n = strlen(base);
    if (n <= 8 || n > OTA_VI_URL_MAX) return false;
    for (size_t i = 8; i < n; ++i) {
        unsigned char c = (unsigned char)base[i];
        if (c <= 0x20 || c >= 0x7f || c == '?' || c == '#' || c == '\\' || c == '@') return false;
    }
    return base[8] != '/' && base[8] != ':';
}
bool ota_vi_token_ok(const char *t) {
    if (!t) return false;
    size_t n = strlen(t);
    if (n < 16 || n > OTA_VI_TOKEN_MAX) return false;
    for (size_t i = 0; i < n; ++i)
        if (!isalnum((unsigned char)t[i]) && !strchr("._~+/=-", t[i])) return false;
    return true;
}
bool ota_vi_path_ok(const char *rel) {
    if (!rel || strncmp(rel, "fw/", 3)) return false;
    size_t n = strlen(rel);
    if (n < 3 + 1 + 4 || n > 90 || strcmp(rel + n - 4, ".bin") || strstr(rel, "..")) return false;
    for (size_t i = 3; i < n; ++i)
        if (!isalnum((unsigned char)rel[i]) && !strchr("._-", rel[i])) return false;
    return true;
}
bool ota_vi_join(const char *base, const char *rel, char *out, size_t cap) {
    if (!base || !rel || !out || !cap) return false;
    size_t a = strlen(base), b = strlen(rel);
    if (a + 1 + b + 1 > cap) return false;
    memcpy(out, base, a); out[a] = '/'; memcpy(out + a + 1, rel, b + 1);
    return true;
}
void ota_vi_url_host(const char *base, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!base || strncmp(base, "https://", 8)) return;
    size_t n = strcspn(base + 8, "/");
    if (n >= cap) n = cap - 1;
    memcpy(out, base + 8, n); out[n] = 0;
}

static ota_vi_err_t channel_parse(const char *text, size_t len, ota_vi_channel_t *out) {
    memset(out, 0, sizeof(*out));
    if (len > 1024 || memchr(text, 0, len)) return OTA_VI_E_FORMAT;
    const char *p = text, *end = text + len;
    if (len >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    bool have_url = false, have_token = false;
    while (p < end) {
        const char *eol = p;
        while (eol < end && *eol != '\n') ++eol;
        const char *a = p, *b = eol;
        while (a < b && isspace((unsigned char)*a)) ++a;
        while (b > a && isspace((unsigned char)b[-1])) --b;
        p = eol + 1;
        if (a == b || *a == '#') continue;
        const char *eq = memchr(a, '=', (size_t)(b - a));
        if (!eq) return OTA_VI_E_FORMAT;
        size_t kl = (size_t)(eq - a), vl = (size_t)(b - eq - 1);
        if (kl == 3 && !memcmp(a, "url", 3)) {
            if (have_url || vl > OTA_VI_URL_MAX) return OTA_VI_E_URL;
            memcpy(out->url, eq + 1, vl); out->url[vl] = 0; have_url = true;
        } else if (kl == 5 && !memcmp(a, "token", 5)) {
            if (have_token || vl > OTA_VI_TOKEN_MAX) return OTA_VI_E_TOKEN;
            memcpy(out->token, eq + 1, vl); out->token[vl] = 0; have_token = true;
        } else return OTA_VI_E_FORMAT;
    }
    if (have_url) {
        size_t n = strlen(out->url);
        if (n && out->url[n - 1] == '/') out->url[n - 1] = 0;   /* one trailing slash is harmless */
    }
    ota_vi_err_t r = !have_url || !ota_vi_url_ok(out->url) ? OTA_VI_E_URL :
                     !have_token || !ota_vi_token_ok(out->token) ? OTA_VI_E_TOKEN : OTA_VI_OK;
    return r;
}
ota_vi_err_t ota_vi_channel_parse(const char *text, size_t len, ota_vi_channel_t *out) {
    if (!text || !out) return OTA_VI_E_ARG;
    ota_vi_err_t r = channel_parse(text, len, out);
    if (r != OTA_VI_OK) memset(out, 0, sizeof(*out));   /* nothing partial survives a failure */
    return r;
}

/* ---- manifest: one flat JSON object of string / unsigned integer values ---- */
typedef struct { const char *p, *e; } cur_t;
static void ws(cur_t *c) { while (c->p < c->e && (*c->p == ' ' || *c->p == '\t' || *c->p == '\n' || *c->p == '\r')) ++c->p; }
static bool str(cur_t *c, char *out, size_t cap) {
    if (c->p >= c->e || *c->p != '"') return false;
    ++c->p;
    size_t n = 0;
    while (c->p < c->e && *c->p != '"') {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch < 0x20) return false;
        if (ch == '\\') {
            if (c->p >= c->e) return false;
            char x = *c->p++;
            if (x == 'n') ch = '\n'; else if (x == '"' || x == '\\' || x == '/') ch = (unsigned char)x; else return false;
        }
        if (n + 1 >= cap) return false;
        out[n++] = (char)ch;
    }
    if (c->p >= c->e) return false;
    ++c->p; out[n] = 0;
    return true;
}
static bool num(cur_t *c, uint32_t *out) {
    if (c->p >= c->e || !isdigit((unsigned char)*c->p)) return false;
    if (*c->p == '0' && c->p + 1 < c->e && isdigit((unsigned char)c->p[1])) return false;
    uint64_t v = 0;
    while (c->p < c->e && isdigit((unsigned char)*c->p)) { v = v * 10 + (uint64_t)(*c->p++ - '0'); if (v > UINT32_MAX) return false; }
    *out = (uint32_t)v;
    return true;
}
ota_vi_err_t ota_vi_manifest_parse(const char *json, size_t len, ota_vi_manifest_t *m) {
    if (!json || !m) return OTA_VI_E_ARG;
    memset(m, 0, sizeof(*m));
    if (!len || len > OTA_VI_MANIFEST_MAX || memchr(json, 0, len)) return OTA_VI_E_FORMAT;
    cur_t c = {json, json + len};
    uint32_t v = 0, seen = 0;
    bool ok = true;
    ws(&c);
    if (c.p >= c.e || *c.p++ != '{') return OTA_VI_E_FORMAT;
    ws(&c);
    if (c.p < c.e && *c.p == '}') ++c.p;
    else for (;;) {
        char key[16] = {0};
        ws(&c);
        if (!str(&c, key, sizeof key)) { memset(m, 0, sizeof(*m)); return OTA_VI_E_FORMAT; }   /* keys are short; a long one is malformed */
        ws(&c);
        if (c.p >= c.e || *c.p++ != ':') { ok = false; break; }
        ws(&c);
        static const char *const names[] = {"v", "board", "profile", "version", "build", "size", "sha256", "url", "notes", "minBuild"};
        unsigned idx = 0;
        while (idx < 10 && strcmp(key, names[idx])) ++idx;
        if (idx < 10 && (seen & (1u << idx))) { ok = false; break; }
        if (idx < 10) seen |= 1u << idx;
        switch (idx) {
        case 0: ok = num(&c, &v); break;
        case 1: ok = str(&c, m->board, sizeof m->board); break;
        case 2: ok = str(&c, m->profile, sizeof m->profile); break;
        case 3: ok = str(&c, m->version, sizeof m->version); break;
        case 4: ok = num(&c, &m->build); break;
        case 5: ok = num(&c, &m->size); break;
        case 6: ok = str(&c, m->sha256, sizeof m->sha256); break;
        case 7: ok = str(&c, m->path, sizeof m->path); break;
        case 8: ok = str(&c, m->notes, sizeof m->notes); break;
        case 9: ok = num(&c, &m->min_build); break;
        default: { char skip[384]; uint32_t n; ok = str(&c, skip, sizeof skip) || num(&c, &n); }  /* unknown key: ignored (it is signed anyway) */
        }
        if (!ok) break;
        ws(&c);
        if (c.p < c.e && *c.p == ',') { ++c.p; continue; }
        if (c.p < c.e && *c.p == '}') { ++c.p; break; }
        ok = false; break;
    }
    ws(&c);
    const uint32_t need = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7);
    if (ok && (c.p != c.e || (seen & need) != need || v != 1)) ok = false;
    if (ok) {
        size_t sl = strlen(m->sha256);
        ok = m->build > 0 && m->size >= 288 && m->size <= OTA_VI_IMAGE_MAX && m->version[0] && sl == 64 && ota_vi_path_ok(m->path) &&
             m->board[0] && m->profile[0];
        for (size_t i = 0; ok && i < sl; ++i) {
            if (!isxdigit((unsigned char)m->sha256[i])) ok = false;
            else m->sha256[i] = (char)tolower((unsigned char)m->sha256[i]);
        }
    }
    if (!ok) { memset(m, 0, sizeof(*m)); return OTA_VI_E_FORMAT; }
    return OTA_VI_OK;
}

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
ota_vi_err_t ota_vi_verify(const uint8_t pub[65], const uint8_t *msg, size_t len, const char *sig_text, size_t sig_len, ota_vi_verify_fn fn) {
    if (!pub || !msg || !sig_text || !fn || !len) return OTA_VI_E_ARG;
    uint8_t acc = 0;
    for (int i = 0; i < 65; ++i) acc |= pub[i];
    if (pub[0] != 0x04 || !acc) return OTA_VI_E_NOKEY;            /* placeholder (all zero) key: refuse everything */
    while (sig_len && isspace((unsigned char)sig_text[sig_len - 1])) --sig_len;
    if (sig_len != 128) return OTA_VI_E_SIG;
    uint8_t sig[64];
    for (int i = 0; i < 64; ++i) {
        int a = hexv(sig_text[i * 2]), b = hexv(sig_text[i * 2 + 1]);
        if (a < 0 || b < 0) return OTA_VI_E_SIG;
        sig[i] = (uint8_t)(a << 4 | b);
    }
    return fn(pub, msg, len, sig) == 0 ? OTA_VI_OK : OTA_VI_E_SIG;
}

ota_vi_err_t ota_vi_decide(const ota_vi_manifest_t *m, uint32_t current_build, bool *newer) {
    if (!m || !newer) return OTA_VI_E_ARG;
    *newer = false;
    if (strcmp(m->board, OTA_VI_BOARD)) return OTA_VI_E_BOARD;
    if (strcmp(m->profile, OTA_VI_PROFILE)) return OTA_VI_E_PROFILE;
    if (current_build < m->min_build) return OTA_VI_E_TOO_OLD;
    *newer = m->build > current_build;
    return OTA_VI_OK;
}

bool ota_vi_sha_equal(const uint8_t digest[32], const char *hex64) {
    if (!digest || !hex64 || strlen(hex64) != 64) return false;
    uint8_t diff = 0;
    for (int i = 0; i < 32; ++i) {
        int a = hexv(hex64[i * 2]), b = hexv(hex64[i * 2 + 1]);
        if (a < 0 || b < 0) return false;
        diff |= (uint8_t)(digest[i] ^ (a << 4 | b));
    }
    return diff == 0;
}
