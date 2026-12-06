/* SPDX-License-Identifier: Apache-2.0
 * OPDS 1.2 Atom streaming parser and URL/name helpers (vi profile). Own implementation, no IO.
 * Memory is fixed: one tag buffer, one text buffer, caller-owned entry array. Oversized markup (e.g. data: URI
 * thumbnails) is consumed but its truncated attribute is ignored.
 */
#include "opds.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum { S_TEXT, S_LT, S_TAG, S_BANG, S_COMMENT, S_CDATA, S_PI, S_DECL };

/* ---- UTF-8 safe copies ---- */
static void utf8_trim(char *s) {
    size_t n = strlen(s), i = n;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) --i;
    if (i == 0) { if (n && ((unsigned char)s[0] & 0xC0) == 0x80) s[0] = 0; return; }
    unsigned char lead = (unsigned char)s[i - 1];
    size_t want = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    if (n - (i - 1) < want) s[i - 1] = 0;
}
static void copy_n(char *dst, size_t cap, const char *src, size_t n) {
    if (!cap) return;
    if (n > cap - 1) n = cap - 1;
    memcpy(dst, src, n); dst[n] = 0; utf8_trim(dst);
}
static size_t put_utf8(char *out, uint32_t cp) {
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | cp >> 6); out[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) { out[0] = (char)(0xE0 | cp >> 12); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[2] = (char)(0x80 | (cp & 0x3F)); return 3; }
    if (cp < 0x110000) { out[0] = (char)(0xF0 | cp >> 18); out[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (char)(0x80 | (cp & 0x3F)); return 4; }
    return 0;
}
/// Decode XML entities from in[0..n) into out (NUL-terminated, UTF-8 boundary safe).
static void decode(const char *in, size_t n, char *out, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < n && o + 5 < cap; ++i) {
        if (in[i] != '&') { out[o++] = in[i]; continue; }
        const char *semi = memchr(in + i, ';', n - i < 12 ? n - i : 12);
        if (!semi) { out[o++] = '&'; continue; }
        size_t len = (size_t)(semi - (in + i)) - 1; const char *e = in + i + 1;
        uint32_t cp = 0; bool ok = true;
        if (len >= 2 && e[0] == '#') {
            bool hex = e[1] == 'x' || e[1] == 'X';
            for (size_t k = hex ? 2 : 1; k < len && ok; ++k) {
                int c = (unsigned char)e[k], d = isdigit(c) ? c - '0' : hex && isxdigit(c) ? (tolower(c) - 'a' + 10) : -1;
                if (d < 0) ok = false; else cp = cp * (hex ? 16 : 10) + (uint32_t)d;
                if (cp > 0x10FFFF) ok = false;
            }
            if (cp == 0) ok = false;
        } else if (len == 3 && !memcmp(e, "amp", 3)) cp = '&';
        else if (len == 2 && !memcmp(e, "lt", 2)) cp = '<';
        else if (len == 2 && !memcmp(e, "gt", 2)) cp = '>';
        else if (len == 4 && !memcmp(e, "quot", 4)) cp = '"';
        else if (len == 4 && !memcmp(e, "apos", 4)) cp = '\'';
        else if (len == 4 && !memcmp(e, "nbsp", 4)) cp = ' ';
        else ok = false;
        if (!ok) { out[o++] = '&'; continue; }
        o += put_utf8(out + o, cp); i += len + 1;
    }
    out[o < cap ? o : cap - 1] = 0; utf8_trim(out);
}
/// Collapse whitespace runs (and control bytes) into single spaces, trim both ends; optionally drop <tags>.
static void tidy(char *s, bool strip_tags) {
    char *w = s; bool space = true, in_tag = false;
    for (char *r = s; *r; ++r) {
        unsigned char c = (unsigned char)*r;
        if (strip_tags) { if (c == '<') { in_tag = true; continue; } if (in_tag) { if (c == '>') { in_tag = false; c = ' '; } else continue; } }
        if (c <= ' ') { if (!space) *w++ = ' '; space = true; continue; }
        *w++ = (char)c; space = false;
    }
    if (w > s && w[-1] == ' ') --w;
    *w = 0;
}

/* ---- markup ---- */
static const char *local_name(const char *name, size_t *len) {
    const char *colon = memchr(name, ':', *len);
    if (colon) { *len -= (size_t)(colon + 1 - name); return colon + 1; }
    return name;
}
static bool name_is(const char *name, size_t len, const char *want) { return strlen(want) == len && !memcmp(name, want, len); }
/// Find attribute `want` (local name) in the tag body; false when absent or truncated.
static bool attr(const char *tag, const char *want, char *out, size_t cap) {
    const char *s = tag;
    while (*s && !isspace((unsigned char)*s) && *s != '/') ++s;  /* element name */
    while (*s) {
        while (isspace((unsigned char)*s)) ++s;
        const char *name = s;
        while (*s && *s != '=' && !isspace((unsigned char)*s) && *s != '/') ++s;
        size_t len = (size_t)(s - name);
        while (isspace((unsigned char)*s)) ++s;
        if (*s != '=') { if (!*s) break; ++s; continue; }
        ++s; while (isspace((unsigned char)*s)) ++s;
        char q = *s; if (q != '"' && q != '\'') return false;
        const char *value = ++s, *end = strchr(value, q);
        if (!end) return false;  /* truncated by OPDS_TAG_MAX */
        const char *local = local_name(name, &len);
        if (name_is(local, len, want)) { decode(value, (size_t)(end - value), out, cap); return true; }
        s = end + 1;
    }
    return false;
}
static bool starts(const char *s, const char *prefix) { return !strncasecmp(s, prefix, strlen(prefix)); }
static bool contains(const char *s, const char *needle) {
    for (size_t n = strlen(needle); *s; ++s) if (!strncasecmp(s, needle, n)) return true;
    return false;
}
static void begin_capture(opds_parser_t *p, char *dest, size_t cap, bool append) {
    p->capture = dest; p->capture_cap = cap; p->capture_append = append; p->capture_depth = p->depth; p->text_len = 0;
}
static void finish_capture(opds_parser_t *p) {
    char value[OPDS_TEXT_MAX];
    decode(p->text, p->text_len, value, sizeof(value));
    tidy(value, p->capture_cap == OPDS_SUMMARY_MAX);
    if (p->capture && value[0]) {
        if (p->capture_append && p->capture[0]) {
            size_t used = strlen(p->capture);
            if (used + 3 < p->capture_cap) { strcat(p->capture, ", "); copy_n(p->capture + used + 2, p->capture_cap - used - 2, value, strlen(value)); }
        } else copy_n(p->capture, p->capture_cap, value, strlen(value));
    }
    p->capture = NULL; p->capture_depth = 0; p->text_len = 0;
}
static opds_entry_t *current(opds_parser_t *p) {
    opds_feed_t *f = p->feed;
    return p->entry_depth && f->count < f->capacity ? &f->entries[f->count] : NULL;
}
static void entry_link(opds_entry_t *e, const char *tag) {
    char rel[96] = "", type[96] = "", href[OPDS_URL_MAX] = "", length[24] = "";
    attr(tag, "rel", rel, sizeof(rel)); attr(tag, "type", type, sizeof(type));
    if (!attr(tag, "href", href, sizeof(href)) || !href[0] || strlen(href) >= OPDS_URL_MAX - 1) return;
    if (!strcmp(rel, "http://opds-spec.org/acquisition") || !strcmp(rel, "http://opds-spec.org/acquisition/open-access")) {
        opds_acq_t kind = starts(type, "application/epub+zip") ? OPDS_ACQ_EPUB : starts(type, "text/plain") ? OPDS_ACQ_TXT : OPDS_ACQ_NONE;
        if (kind > e->acq_type) {
            e->acq_type = kind; copy_n(e->acq, sizeof(e->acq), href, strlen(href));
            e->acq_length = attr(tag, "length", length, sizeof(length)) ? (uint32_t)strtoul(length, NULL, 10) : 0;
        }
        return;
    }
    static const char *const skip[] = {"self", "start", "up", "related", "search", "next", "previous", "prev", "first", "last", "alternate"};
    for (unsigned i = 0; i < sizeof(skip) / sizeof(skip[0]); ++i) if (!strcmp(rel, skip[i])) return;
    if (contains(type, "application/atom+xml") && !e->nav[0]) copy_n(e->nav, sizeof(e->nav), href, strlen(href));
}
static void feed_link(opds_feed_t *f, const char *tag) {
    char rel[64] = "", type[96] = "", href[OPDS_URL_MAX] = "";
    attr(tag, "rel", rel, sizeof(rel)); attr(tag, "type", type, sizeof(type));
    if (!attr(tag, "href", href, sizeof(href)) || !href[0] || strlen(href) >= OPDS_URL_MAX - 1) return;
    if (!strcmp(rel, "next") && !f->next[0]) copy_n(f->next, sizeof(f->next), href, strlen(href));
    else if ((!strcmp(rel, "previous") || !strcmp(rel, "prev")) && !f->prev[0]) copy_n(f->prev, sizeof(f->prev), href, strlen(href));
    else if (!strcmp(rel, "search")) {
        if (contains(type, "atom+xml") && strstr(href, "{searchTerms}")) { copy_n(f->search, sizeof(f->search), href, strlen(href)); f->search_template = true; }
        else if (contains(type, "opensearchdescription") && !f->search[0]) copy_n(f->search, sizeof(f->search), href, strlen(href));
    }
}
static void end_element(opds_parser_t *p, const char *name, size_t len) {
    if (p->capture_depth == p->depth) finish_capture(p);
    if (p->author_depth == p->depth) p->author_depth = 0;
    if (p->entry_depth == p->depth && name_is(name, len, "entry")) {
        opds_entry_t *e = current(p);
        if (e && (e->title[0] || e->nav[0] || e->acq[0])) p->feed->count++;
        p->entry_depth = 0;
    }
}
static void process_tag(opds_parser_t *p) {
    p->tag[p->tag_len < OPDS_TAG_MAX ? p->tag_len : OPDS_TAG_MAX - 1] = 0;
    char *tag = p->tag; bool closing = tag[0] == '/'; if (closing) ++tag;
    size_t n = 0; while (tag[n] && !isspace((unsigned char)tag[n]) && tag[n] != '/') ++n;
    size_t len = n; const char *name = local_name(tag, &len);
    if (closing) { end_element(p, name, len); if (p->depth > 0) --p->depth; return; }
    size_t end = strlen(tag); while (end && isspace((unsigned char)tag[end - 1])) --end;
    bool self = end && tag[end - 1] == '/';
    ++p->depth;
    opds_feed_t *f = p->feed; opds_entry_t *e = current(p);
    if (name_is(name, len, "entry") && !p->entry_depth) {
        p->entry_depth = p->depth;
        if (f->count < f->capacity) memset(&f->entries[f->count], 0, sizeof(opds_entry_t)); else f->skipped++;
    } else if (name_is(name, len, "link")) {
        if (p->entry_depth) { if (e) entry_link(e, tag); }
        else if (p->depth == 2) feed_link(f, tag);
    } else if (name_is(name, len, "Url")) {
        char tmpl[OPDS_URL_MAX] = "", type[96] = "";
        attr(tag, "type", type, sizeof(type));
        if (attr(tag, "template", tmpl, sizeof(tmpl)) && strstr(tmpl, "{searchTerms}") && strlen(tmpl) < OPDS_URL_MAX - 1 &&
            (contains(type, "atom") || (!f->osd_template[0] && !contains(type, "html"))))
            copy_n(f->osd_template, sizeof(f->osd_template), tmpl, strlen(tmpl));
    } else if (!p->capture_depth && !self) {
        if (name_is(name, len, "title")) {
            if (p->entry_depth && p->depth == p->entry_depth + 1) { if (e) begin_capture(p, e->title, sizeof(e->title), false); }
            else if (!p->entry_depth && p->depth == 2) begin_capture(p, f->title, sizeof(f->title), false);
        } else if (name_is(name, len, "author") && p->entry_depth && p->depth == p->entry_depth + 1) p->author_depth = p->depth;
        else if (name_is(name, len, "name") && p->author_depth && p->depth == p->author_depth + 1) { if (e) begin_capture(p, e->author, sizeof(e->author), true); }
        else if (e && p->depth == p->entry_depth + 1 && (name_is(name, len, "summary") || (name_is(name, len, "content") && !e->summary[0])))
            begin_capture(p, e->summary, sizeof(e->summary), false);
    }
    if (self) { end_element(p, name, len); --p->depth; }
}
static void text_byte(opds_parser_t *p, char c) {
    if (p->capture_depth && p->text_len < sizeof(p->text) - 1) p->text[p->text_len++] = c;
}

void opds_parser_init(opds_parser_t *p, opds_feed_t *feed) {
    opds_entry_t *entries = feed->entries; unsigned capacity = feed->capacity;
    memset(feed, 0, sizeof(*feed)); feed->entries = entries; feed->capacity = capacity;
    memset(p, 0, sizeof(*p)); p->feed = feed;
}
void opds_parser_feed(opds_parser_t *p, const char *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        char c = data[i];
        switch (p->state) {
        case S_TEXT: if (c == '<') p->state = S_LT; else text_byte(p, c); break;
        case S_LT:
            p->tag_len = 0; p->quote = 0; p->match = 0;
            if (c == '!') p->state = S_BANG; else if (c == '?') p->state = S_PI;
            else { p->state = S_TAG; p->tag[p->tag_len++] = c; }
            break;
        case S_TAG:
            if (p->quote) { if (c == p->quote) p->quote = 0; }
            else if (c == '"' || c == '\'') p->quote = (uint8_t)c;
            else if (c == '>') { process_tag(p); p->state = S_TEXT; break; }
            if (p->tag_len < OPDS_TAG_MAX - 1) p->tag[p->tag_len++] = c;
            else p->tag[OPDS_TAG_MAX - 2] = c;  /* oversized: keep the last byte so a closing "/" survives */
            break;
        case S_BANG:
            if (p->tag_len < 8) p->tag[p->tag_len++] = c;
            if (p->tag_len == 2 && !memcmp(p->tag, "--", 2)) { p->state = S_COMMENT; p->match = 0; }
            else if (p->tag_len == 7 && !memcmp(p->tag, "[CDATA[", 7)) p->state = S_CDATA;
            else if (memcmp(p->tag, "--", p->tag_len < 2 ? p->tag_len : 2) && memcmp(p->tag, "[CDATA[", p->tag_len < 7 ? p->tag_len : 7))
                p->state = c == '>' ? S_TEXT : S_DECL;
            break;
        case S_COMMENT: if (c == '-') { if (p->match < 2) p->match++; } else if (c == '>' && p->match == 2) p->state = S_TEXT; else p->match = 0; break;
        case S_CDATA:
            if (c == ']') { if (p->match < 2) p->match++; else text_byte(p, ']'); }
            else if (c == '>' && p->match == 2) p->state = S_TEXT;
            else { while (p->match) { text_byte(p, ']'); p->match--; } text_byte(p, c); }
            break;
        case S_PI: if (c == '?') p->match = 1; else if (c == '>' && p->match) p->state = S_TEXT; else p->match = 0; break;
        default: if (c == '>') p->state = S_TEXT; break;  /* S_DECL: <!DOCTYPE ...> */
        }
    }
}

/* ---- URLs ---- */
static size_t scheme_len(const char *s) {
    if (!isalpha((unsigned char)s[0])) return 0;
    size_t i = 1; while (isalnum((unsigned char)s[i]) || s[i] == '+' || s[i] == '-' || s[i] == '.') ++i;
    return s[i] == ':' ? i : 0;
}
static bool put(char *out, size_t cap, const char *a, size_t na, const char *b) {
    size_t nb = strlen(b);
    if (na + nb + 1 > cap) return false;
    memmove(out, a, na); memcpy(out + na, b, nb + 1); return true;
}
/// RFC 3986 5.2.4: remove "." and ".." segments from the path that starts at out+from (query/fragment kept).
static void remove_dots(char *out, size_t from) {
    char *path = out + from; size_t plen = strcspn(path, "?#");
    char rest[OPDS_URL_MAX], in[OPDS_URL_MAX], buf[OPDS_URL_MAX]; size_t w = 0;
    snprintf(rest, sizeof(rest), "%s", path + plen);
    memcpy(in, path, plen); in[plen] = 0;
    for (char *r = in; *r; ) {
        if (!strncmp(r, "../", 3)) r += 3;
        else if (!strncmp(r, "./", 2) || !strncmp(r, "/./", 3)) r += 2;
        else if (!strcmp(r, "/.")) r[1] = 0;
        else if (!strncmp(r, "/../", 4) || !strcmp(r, "/..")) {
            if (r[3]) r += 3; else r[1] = r[2] = 0;
            while (w > 0 && buf[--w] != '/') {}
        } else if (!strcmp(r, ".") || !strcmp(r, "..")) break;
        else {
            size_t seg = (*r == '/') + strcspn(r + (*r == '/'), "/");
            memcpy(buf + w, r, seg); w += seg; r += seg;
        }
    }
    buf[w] = 0;
    snprintf(path, OPDS_URL_MAX - from, "%s%s", buf, rest);
}
bool opds_url_resolve(const char *base, const char *ref, char *out, size_t cap) {
    if (!ref || !cap) return false;
    while (isspace((unsigned char)*ref)) ++ref;
    if (scheme_len(ref)) return put(out, cap, ref, strlen(ref), "");
    size_t sl = base ? scheme_len(base) : 0;
    if (!sl || strncmp(base + sl, "://", 3)) return false;
    const char *auth = base + sl + 3, *path = auth + strcspn(auth, "/?#");
    char tmp[OPDS_URL_MAX];
    if (!strncmp(ref, "//", 2)) return put(out, cap, base, sl + 1, ref);
    if (ref[0] == '/') { if (!put(tmp, sizeof(tmp), base, (size_t)(path - base), ref)) return false; remove_dots(tmp, (size_t)(path - base)); }
    else if (ref[0] == '?') { if (!put(tmp, sizeof(tmp), base, (size_t)(path - base) + strcspn(path, "?#"), ref)) return false; }
    else if (ref[0] == '#' || !ref[0]) { if (!put(tmp, sizeof(tmp), base, (size_t)(path - base) + strcspn(path, "#"), ref)) return false; }
    else {
        size_t plen = strcspn(path, "?#"); const char *slash = NULL;
        for (const char *s = path; s < path + plen; ++s) if (*s == '/') slash = s;
        if (slash) { if (!put(tmp, sizeof(tmp), base, (size_t)(slash + 1 - base), ref)) return false; }
        else { char joined[OPDS_URL_MAX]; if (snprintf(joined, sizeof(joined), "/%s", ref) >= (int)sizeof(joined) || !put(tmp, sizeof(tmp), base, (size_t)(path - base), joined)) return false; }
        remove_dots(tmp, (size_t)(path - base));
    }
    if (strlen(tmp) + 1 > cap) return false;
    strcpy(out, tmp); return true;
}
bool opds_url_host(const char *url, char *out, size_t cap) {
    size_t sl = scheme_len(url);
    if (!sl || strncmp(url + sl, "://", 3)) return false;
    const char *auth = url + sl + 3; size_t n = strcspn(auth, "/?#");
    const char *at = memchr(auth, '@', n); if (at) { n -= (size_t)(at + 1 - auth); auth = at + 1; }
    if (!n || n >= cap) return false;
    for (size_t i = 0; i < n; ++i) out[i] = (char)tolower((unsigned char)auth[i]);
    out[n] = 0; return true;
}
bool opds_credentials_allowed(const char *url) { return url && !strncasecmp(url, "https://", 8); }

bool opds_search_fill(const char *tmpl, const char *terms, char *out, size_t cap) {
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const char *s = tmpl; *s; ) {
        if (*s != '{') { if (o + 1 >= cap) return false; out[o++] = *s++; continue; }
        const char *close = strchr(s, '}');
        if (!close) return false;
        char name[48]; size_t n = (size_t)(close - s - 1); if (n >= sizeof(name)) n = sizeof(name) - 1;
        memcpy(name, s + 1, n); name[n] = 0;
        bool optional = n && name[n - 1] == '?'; if (optional) name[--n] = 0;
        const char *colon = strrchr(name, ':'); const char *key = colon ? colon + 1 : name;
        const char *value = "";
        if (!strcmp(key, "searchTerms")) {
            for (const unsigned char *t = (const unsigned char *)terms; *t; ++t) {
                if (isalnum(*t) || strchr("-._~", *t)) { if (o + 1 >= cap) return false; out[o++] = (char)*t; }
                else { if (o + 3 >= cap) return false; out[o++] = '%'; out[o++] = hex[*t >> 4]; out[o++] = hex[*t & 15]; }
            }
        } else if (!optional) {
            if (!strcmp(key, "startPage") || !strcmp(key, "startIndex")) value = "1";
            else if (!strcmp(key, "count")) value = "20";
            else if (!strcmp(key, "language")) value = "*";
            else if (!strcmp(key, "inputEncoding") || !strcmp(key, "outputEncoding")) value = "UTF-8";
        }
        size_t vl = strlen(value); if (o + vl >= cap) return false;
        memcpy(out + o, value, vl); o += vl; s = close + 1;
    }
    out[o] = 0; return true;
}

void opds_safe_filename(const char *title, const char *ext, char *out, size_t cap) {
    char base[104]; size_t w = 0; bool space = false;
    for (const unsigned char *s = (const unsigned char *)(title ? title : ""); *s && w < sizeof(base) - 1; ++s) {
        unsigned char c = *s;
        if (c < 0x20 || c == 0x7F || strchr("/\\:*?\"<>|", c)) c = '_';
        if (c == ' ') { if (w && !space) { base[w++] = ' '; } space = true; continue; }
        if (!w && c == '.') continue;  /* no hidden files, no "..": leading dots dropped */
        base[w++] = (char)c; space = false;
    }
    base[w] = 0; utf8_trim(base); w = strlen(base);
    while (w && (base[w - 1] == ' ' || base[w - 1] == '.')) base[--w] = 0;
    if (!w) snprintf(base, sizeof(base), "book");
    snprintf(out, cap, "%s.%s", base, ext && ext[0] ? ext : "epub");
}

bool opds_base64(const char *in, char *out, size_t cap) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t n = strlen(in), need = (n + 2) / 3 * 4 + 1, o = 0;
    if (need > cap) return false;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)(unsigned char)in[i] << 16 | (i + 1 < n ? (uint32_t)(unsigned char)in[i + 1] << 8 : 0) | (i + 2 < n ? (unsigned char)in[i + 2] : 0);
        out[o++] = t[v >> 18 & 63]; out[o++] = t[v >> 12 & 63];
        out[o++] = i + 1 < n ? t[v >> 6 & 63] : '='; out[o++] = i + 2 < n ? t[v & 63] : '=';
    }
    out[o] = 0; return true;
}
