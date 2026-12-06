/* SPDX-License-Identifier: Apache-2.0
 * OPDS library page helpers (vi profile), see opds_ui.h.
 */
#include "opds_ui.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

void opds_back_clear(opds_back_t *b) { b->count = 0; }
bool opds_back_push(opds_back_t *b, const char *url) {
    if (!url || !url[0] || strlen(url) >= OPDS_URL_MAX) return false;
    if (b->count == OPDS_BACK_DEPTH) {
        memmove(b->url[0], b->url[1], sizeof(b->url[0]) * (OPDS_BACK_DEPTH - 1));
        --b->count;
    }
    strcpy(b->url[b->count++], url);
    return true;
}
bool opds_back_pop(opds_back_t *b, char *out, size_t cap) {
    if (!b->count || strlen(b->url[b->count - 1]) >= cap) return false;
    strcpy(out, b->url[--b->count]);
    return true;
}

static bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
void opds_trim(char *s) {
    size_t n = strlen(s), start = 0;
    while (n && space(s[n - 1])) s[--n] = 0;
    while (start < n && space(s[start])) ++start;
    if (start) memmove(s, s + start, n - start + 1);
}

const char *opds_form_check(const char *name, const char *url, const char *user, const char *pass, size_t url_cap) {
    if (!name[0]) return "Hãy nhập tên thư viện";
    size_t skip = !strncasecmp(url, "https://", 8) ? 8 : !strncasecmp(url, "http://", 7) ? 7 : 0;
    if (!skip) return "Địa chỉ phải bắt đầu bằng http:// hoặc https://";
    if (strlen(url) >= url_cap) return "Địa chỉ quá dài";
    if (!url[skip] || url[skip] == '/' || url[skip] == ':' || url[skip] == '?' || url[skip] == '#') return "Địa chỉ thiếu tên máy chủ";
    for (const unsigned char *p = (const unsigned char *)url; *p; ++p)
        if (*p <= ' ' || *p == 0x7f) return "Địa chỉ không được có dấu cách";
    if (pass[0] && !user[0]) return "Có mật khẩu thì cần tên đăng nhập";
    if (user[0] && !opds_credentials_allowed(url)) return "Chỉ lưu tài khoản cho địa chỉ https:// (http:// không mã hóa)";
    return NULL;
}

void opds_format_size(uint32_t bytes, char *out, size_t cap) {
    if (!bytes) { if (cap) out[0] = 0; return; }
    if (bytes < 1024u * 1024u) { snprintf(out, cap, "%u KB", (unsigned)((bytes + 1023u) / 1024u)); return; }
    unsigned tenths = (unsigned)(((uint64_t)bytes * 10u + 524288u) / 1048576u);
    snprintf(out, cap, "%u,%u MB", tenths / 10u, tenths % 10u);
}
