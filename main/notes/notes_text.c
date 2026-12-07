/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7a: text helpers for notes and quotes, see notes_text.h. */
#include "notes_text.h"
#include <string.h>

static unsigned cp_len(const char *s, size_t remain) {
    unsigned c = (unsigned char)s[0], n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    return n > remain ? (unsigned)remain : n;
}
static uint32_t cp_at(const char *s, size_t remain, unsigned n) {
    uint32_t c = (unsigned char)s[0];
    if (n == 1) return c;
    c &= n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07;
    for (unsigned i = 1; i < n; ++i) c = (c << 6) | ((unsigned char)s[i] & 0x3F);
    (void)remain;
    return c;
}
static int blank(uint32_t cp) { return cp <= 32 || cp == 0x3000 || cp == 0xA0 || cp == 0xFFFC; }
static int closer(uint32_t cp) { return cp == '"' || cp == '\'' || cp == ')' || cp == 0x201D || cp == 0x2019 || cp == 0xBB || cp == 0x300D || cp == 0x300F || cp == 0xFF09; }

int quote_split(const char *s, size_t len, text_span_t *out, int max) {
    int count = 0;
    size_t start = 0, i = 0;
    while (start <= len && count < max) {
        size_t end = 0; int cut = 0;             /* cut: a sentence ended before i */
        for (i = start; i < len && !cut;) {
            unsigned n = cp_len(s + i, len - i);
            uint32_t cp = cp_at(s + i, len - i, n);
            if (cp == '\n') { end = i; i += n; cut = 1; break; }
            i += n;
            int term = cp == '!' || cp == '?' || cp == 0x2026 || cp == 0x3002 || cp == 0xFF01 || cp == 0xFF1F ||
                       (cp == '.' && (i >= len || blank((unsigned char)s[i]) || closer((unsigned char)s[i])));
            if (term) {
                while (i < len) { unsigned m = cp_len(s + i, len - i); uint32_t c2 = cp_at(s + i, len - i, m); if (!closer(c2)) break; i += m; }
                end = i; cut = 1;
            } else if (i - start >= QUOTE_SENTENCE_SOFT && (blank(cp) || cp >= 0x2E80)) { end = i; cut = 1; }
        }
        if (!cut) end = i;                       /* last piece */
        size_t a = start, b = end;
        while (a < b) { unsigned n = cp_len(s + a, b - a); if (!blank(cp_at(s + a, b - a, n))) break; a += n; }
        while (b > a) {                           /* trim trailing blanks (step back over UTF-8 continuation bytes) */
            size_t p = b - 1; while (p > a && ((unsigned char)s[p] & 0xC0) == 0x80) --p;
            if (!blank(cp_at(s + p, b - p, cp_len(s + p, b - p)))) break;
            b = p;
        }
        int visible = 0;
        for (size_t p = a; p < b; p += cp_len(s + p, b - p)) visible += !blank(cp_at(s + p, b - p, cp_len(s + p, b - p)));
        if (visible >= 2) out[count++] = (text_span_t){(uint32_t)a, (uint32_t)b};
        if (i >= len) break;
        start = i;
    }
    return count;
}

int text_wrap(const char *s, size_t len, int max_w, text_width_fn width, void *ctx, text_span_t *out, int max) {
    int lines = 0;
    size_t ls = 0;
    while (ls < len && lines < max) {
        size_t le = ls, nl_next = 0; int forced = 0;
        while (le < len) {                        /* extend by whole words */
            size_t te = le;
            while (te < len && s[te] != ' ' && s[te] != '\n') te += cp_len(s + te, len - te);
            size_t vis_end = te;
            while (te < len && s[te] == ' ') ++te;
            if (width(s + ls, vis_end - ls, ctx) > max_w) break;
            le = te;
            if (te < len && s[te] == '\n') { forced = 1; nl_next = te + 1; break; }
            if (vis_end == te && te >= len) break;
        }
        if (le == ls) {                           /* word wider than the line: break by character */
            while (le < len && s[le] != '\n') {
                size_t nx = le + cp_len(s + le, len - le);
                if (le > ls && width(s + ls, nx - ls, ctx) > max_w) break;
                le = nx;
            }
            if (le < len && s[le] == '\n') { forced = 1; nl_next = le + 1; }
        }
        size_t e = le;
        while (e > ls && (s[e - 1] == ' ' || s[e - 1] == '\n')) --e;
        out[lines++] = (text_span_t){(uint32_t)ls, (uint32_t)e};
        ls = forced ? nl_next : le;
    }
    return lines;
}
