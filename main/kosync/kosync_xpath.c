/* SPDX-License-Identifier: Apache-2.0
 * KOSync finer position inside a chapter, see kosync_xpath.h. Design after CrossPoint Reader
 * lib/KOReaderSync/ChapterXPathResolver (MIT, Copyright (c) 2025 CrossPoint Reader organization;
 * see LICENSE-CrossPoint.txt).
 */
#include "kosync_xpath.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KX_DEPTH 40         /* open elements below <body>; deeper = fail (fallback to percent) */
#define KX_NAMES 16         /* distinct child names per parent */
#define KX_NAME 16          /* names are lower-cased, prefix stripped, cut at 15 bytes */
#define KX_MAX_BYTES (16u << 20)

typedef enum { KX_MORE, KX_FOUND, KX_FAIL } kx_status_t;
typedef struct { char name[KX_NAME]; uint16_t n; } kx_cnt_t;
typedef struct { char name[KX_NAME]; uint16_t idx, textn; uint8_t ncnt; kx_cnt_t cnt[KX_NAMES]; } kx_lvl_t;
typedef struct { char name[KX_NAME]; uint16_t idx; } kx_step_t;
enum { S_TEXT, S_ENT, S_LT, S_NAME, S_ATTR, S_QUOTE, S_ENDNAME, S_ENDSKIP, S_BANG, S_COMMENT, S_PI, S_CDATA, S_DOCTYPE };

typedef struct {
    bool resolve;
    kx_status_t status;
    /* locate */
    uint32_t want_base, chapter1;
    char *out; size_t cap;
    /* resolve */
    kx_step_t steps[KX_DEPTH]; int nsteps; bool has_text; uint16_t want_node; uint32_t want_off;
    int match_depth; bool in_target;
    uint32_t base_result;
    /* tokenizer */
    uint8_t st, quote, tail, bang_n, entn, u8need, nlen;
    char name[KX_NAME], bang[8], ent[12];
    bool prev_slash;
    uint32_t u8cp;
    /* document */
    bool in_body, body_done, pending;
    int depth, invis_depth;
    uint32_t base, noff;
    uint8_t buf[1024];
    kx_lvl_t lvl[KX_DEPTH + 1];
} kx_t;

/* ---------- character classes ---------- */
static bool is_space(uint32_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0xA0 || (c >= 0x2000 && c <= 0x200B) ||
           c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}
static bool is_comb(uint32_t c) { return c >= 0x300 && c <= 0x36F; }
static bool is_base(uint32_t c) { return !is_space(c) && !is_comb(c); }
static bool name_is(const char *n, const char *list) {      /* list: space separated, lower case */
    size_t l = strlen(n);
    for (const char *p = list; *p;) {
        const char *e = strchr(p, ' '); size_t pl = e ? (size_t)(e - p) : strlen(p);
        if (pl == l && !memcmp(p, n, l)) return true;
        p += pl + (e ? 1 : 0);
    }
    return false;
}
static bool invisible(const char *n) { return name_is(n, "head style script title rp"); }
static bool is_void(const char *n) { return name_is(n, "br img hr meta link input col area base wbr source"); }

/* ---------- document walk ---------- */
static void boundary(kx_t *x) {
    x->pending = true;
    if (x->in_target) {
        x->in_target = false;
        if (x->resolve && x->status == KX_MORE) { x->base_result = x->base; x->status = KX_FOUND; }   /* offset past the node: clamp */
    }
}
static bool app(kx_t *x, size_t *n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static bool app(kx_t *x, size_t *n, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int w = vsnprintf(x->out + *n, x->cap - *n, fmt, ap);
    va_end(ap);
    if (w < 0 || (size_t)w >= x->cap - *n) return false;
    *n += (size_t)w;
    return true;
}
static void build_path(kx_t *x) {
    size_t n = 0;
    bool ok = app(x, &n, "/body/DocFragment[%u]/body", (unsigned)x->chapter1);
    for (int i = 1; ok && i <= x->depth; ++i) ok = app(x, &n, "/%s[%u]", x->lvl[i].name, (unsigned)x->lvl[i].idx);
    uint16_t tn = x->lvl[x->depth].textn;
    if (ok) ok = tn <= 1 ? app(x, &n, "/text().%u", (unsigned)x->noff) : app(x, &n, "/text()[%u].%u", (unsigned)tn, (unsigned)x->noff);
    x->status = ok ? KX_FOUND : KX_FAIL;
}
static void emit_cp(kx_t *x, uint32_t cp) {
    if (!x->in_body || x->invis_depth || x->status != KX_MORE) return;
    if (x->pending) {
        kx_lvl_t *l = &x->lvl[x->depth];
        if (l->textn < 65535) l->textn++;
        x->noff = 0; x->pending = false;
    }
    bool base = is_base(cp);
    if (!x->resolve) {
        if (base && x->base == x->want_base) { build_path(x); return; }
    } else if (x->has_text && x->depth == x->nsteps && x->match_depth == x->nsteps && x->lvl[x->depth].textn == x->want_node) {
        x->in_target = true;
        if (x->noff == x->want_off) { x->base_result = x->base; x->status = KX_FOUND; return; }
    }
    if (base) x->base++;
    x->noff++;
}
static void end_element(kx_t *x, const char *name) {
    if (!x->in_body) return;
    if (x->depth == 0) {
        if (!strcmp(name, "body")) { boundary(x); x->in_body = false; x->body_done = true; if (x->status == KX_MORE) x->status = KX_FAIL; }
        else if (!is_void(name)) x->status = KX_FAIL;
        return;
    }
    boundary(x);
    if (x->status != KX_MORE) return;
    if (strcmp(name, x->lvl[x->depth].name)) { if (!is_void(name)) x->status = KX_FAIL; return; }
    if (x->resolve) {
        if (x->has_text && x->depth == x->nsteps && x->match_depth == x->nsteps) { x->status = KX_FAIL; return; }   /* node never came */
        if (x->match_depth >= x->depth) x->match_depth = x->depth - 1;
    }
    if (x->invis_depth == x->depth) x->invis_depth = 0;
    x->depth--;
}
static void start_element(kx_t *x, const char *name, bool selfclose) {
    if (!x->in_body) {
        if (!x->body_done && !strcmp(name, "body")) {
            x->in_body = true; x->depth = 0; x->pending = true; x->match_depth = 0;
            memset(&x->lvl[0], 0, sizeof(x->lvl[0]));
            if (selfclose) end_element(x, "body");
        }
        return;
    }
    boundary(x);
    if (x->status != KX_MORE) return;
    if (x->depth >= KX_DEPTH) { x->status = KX_FAIL; return; }
    kx_lvl_t *p = &x->lvl[x->depth];
    kx_cnt_t *c = NULL;
    for (int i = 0; i < p->ncnt; ++i) if (!strcmp(p->cnt[i].name, name)) { c = &p->cnt[i]; break; }
    if (!c) {
        if (p->ncnt >= KX_NAMES) { x->status = KX_FAIL; return; }
        c = &p->cnt[p->ncnt++];
        memcpy(c->name, name, KX_NAME); c->n = 0;
    }
    if (c->n < 65535) c->n++;
    x->depth++;
    kx_lvl_t *l = &x->lvl[x->depth];
    memset(l, 0, sizeof(*l));
    memcpy(l->name, name, KX_NAME); l->idx = c->n;
    if (!x->invis_depth && invisible(name)) x->invis_depth = x->depth;
    if (x->resolve && x->match_depth == x->depth - 1 && x->depth <= x->nsteps &&
        x->steps[x->depth - 1].idx == l->idx && !strcmp(x->steps[x->depth - 1].name, name)) {
        x->match_depth = x->depth;
        if (!x->has_text && x->depth == x->nsteps) { x->base_result = x->base; x->status = KX_FOUND; return; }
    }
    if (selfclose || is_void(name)) end_element(x, name);
}

/* ---------- tokenizer ---------- */
static void text_byte(kx_t *x, unsigned char c) {
    if (c < 0x80) { x->u8need = 0; emit_cp(x, c); return; }
    if ((c & 0xC0) == 0x80) {
        if (!x->u8need) { emit_cp(x, 0xFFFD); return; }
        x->u8cp = (x->u8cp << 6) | (c & 0x3F);
        if (--x->u8need == 0) emit_cp(x, x->u8cp);
        return;
    }
    if (x->u8need) emit_cp(x, 0xFFFD);
    if ((c & 0xE0) == 0xC0) { x->u8need = 1; x->u8cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { x->u8need = 2; x->u8cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { x->u8need = 3; x->u8cp = c & 0x07; }
    else { x->u8need = 0; emit_cp(x, 0xFFFD); }
}
static void flush_u8(kx_t *x) { if (x->u8need) { x->u8need = 0; emit_cp(x, 0xFFFD); } }
static uint32_t decode_entity(kx_t *x) {
    x->ent[x->entn] = 0;
    const char *e = x->ent;
    if (e[0] == '#') {
        unsigned long v = 0; int base = 10; ++e;
        if (*e == 'x' || *e == 'X') { base = 16; ++e; }
        if (!*e) return 0xFFFD;
        for (; *e; ++e) {
            int d = isdigit((unsigned char)*e) ? *e - '0' : isxdigit((unsigned char)*e) ? (*e | 0x20) - 'a' + 10 : 99;
            if (d >= base) return 0xFFFD;
            v = v * (unsigned)base + (unsigned)d;
            if (v > 0x10FFFF) return 0xFFFD;
        }
        return v ? (uint32_t)v : 0xFFFD;
    }
    if (!strcmp(e, "amp")) return '&';
    if (!strcmp(e, "lt")) return '<';
    if (!strcmp(e, "gt")) return '>';
    if (!strcmp(e, "quot")) return '"';
    if (!strcmp(e, "apos")) return '\'';
    if (!strcmp(e, "nbsp")) return 0xA0;
    return 0x2022;      /* any other named entity: one visible character */
}
static void ent_flush(kx_t *x) {
    emit_cp(x, '&');
    for (int i = 0; i < x->entn; ++i) emit_cp(x, (unsigned char)x->ent[i]);
    x->entn = 0;
}
static void name_add(kx_t *x, unsigned char c) {
    if (c == ':') { x->nlen = 0; return; }
    if (x->nlen < KX_NAME - 1) x->name[x->nlen++] = (char)tolower(c);
}
static void name_done(kx_t *x) { x->name[x->nlen] = 0; }
static void step(kx_t *x, unsigned char c) {
again:
    switch (x->st) {
    case S_TEXT:
        if (c == '<') { flush_u8(x); x->st = S_LT; }
        else if (c == '&') { flush_u8(x); x->st = S_ENT; x->entn = 0; }
        else text_byte(x, c);
        break;
    case S_ENT:
        if (c == ';') { emit_cp(x, decode_entity(x)); x->st = S_TEXT; }
        else if ((isalnum(c) || c == '#') && x->entn < sizeof(x->ent) - 1) x->ent[x->entn++] = (char)c;
        else { ent_flush(x); x->st = S_TEXT; goto again; }
        break;
    case S_LT:
        if (c == '/') { x->st = S_ENDNAME; x->nlen = 0; }
        else if (c == '!') { x->st = S_BANG; x->bang_n = 0; }
        else if (c == '?') { x->st = S_PI; x->tail = 0; }
        else if (isalpha(c) || c == '_' || c == ':') { x->st = S_NAME; x->nlen = 0; x->prev_slash = false; name_add(x, c); }
        else { emit_cp(x, '<'); x->st = S_TEXT; goto again; }
        break;
    case S_NAME:
        if (isspace(c)) x->st = S_ATTR;
        else if (c == '/') { x->prev_slash = true; x->st = S_ATTR; }
        else if (c == '>') { name_done(x); x->st = S_TEXT; start_element(x, x->name, false); }
        else name_add(x, c);
        break;
    case S_ATTR:
        if (c == '"' || c == '\'') { x->quote = c; x->st = S_QUOTE; x->prev_slash = false; }
        else if (c == '>') { name_done(x); x->st = S_TEXT; start_element(x, x->name, x->prev_slash); }
        else if (c == '/') x->prev_slash = true;
        else if (!isspace(c)) x->prev_slash = false;
        break;
    case S_QUOTE:
        if (c == x->quote) x->st = S_ATTR;
        break;
    case S_ENDNAME:
        if (c == '>') { name_done(x); x->st = S_TEXT; end_element(x, x->name); }
        else if (isspace(c)) x->st = S_ENDSKIP;
        else name_add(x, c);
        break;
    case S_ENDSKIP:
        if (c == '>') { name_done(x); x->st = S_TEXT; end_element(x, x->name); }
        break;
    case S_BANG: {
        static const char *const pat[] = {"--", "[CDATA["};
        x->bang[x->bang_n++] = (char)c;
        int hit = -1;
        for (int k = 0; k < 2; ++k) if (!strncmp(x->bang, pat[k], x->bang_n)) hit = k;
        if (hit >= 0 && x->bang_n == strlen(pat[hit])) {
            x->st = hit ? S_CDATA : S_COMMENT; x->tail = 0;
            if (hit) boundary(x);
        } else if (hit < 0) { x->st = S_DOCTYPE; x->tail = 0; if (c == '>') x->st = S_TEXT; }
        break;
    }
    case S_COMMENT:
        if (c == '-') { if (x->tail < 2) x->tail++; }
        else if (c == '>' && x->tail >= 2) { x->st = S_TEXT; boundary(x); }
        else x->tail = 0;
        break;
    case S_PI:
        if (c == '>' && x->tail) { x->st = S_TEXT; boundary(x); }
        x->tail = c == '?';
        break;
    case S_CDATA:
        if (c == ']') { if (x->tail == 2) emit_cp(x, ']'); else x->tail++; }
        else if (c == '>' && x->tail >= 2) { x->st = S_TEXT; x->tail = 0; boundary(x); }
        else { for (; x->tail; --x->tail) emit_cp(x, ']'); text_byte(x, c); }
        break;
    case S_DOCTYPE:                 /* internal subset [...] may hold '>' */
        if (c == '[') x->tail++;
        else if (c == ']' && x->tail) x->tail--;
        else if (c == '>' && !x->tail) x->st = S_TEXT;
        break;
    }
}
static void finish(kx_t *x) {
    if (x->st == S_ENT) ent_flush(x);
    flush_u8(x);
    if (x->status == KX_MORE) x->status = KX_FAIL;      /* the body never closed: malformed */
}

/* ---------- xpointer parsing (resolve) ---------- */
static bool parse_uint(const char **p, uint32_t *v) {
    uint32_t n = 0; int digits = 0;
    while (isdigit((unsigned char)**p) && digits < 9) { n = n * 10 + (uint32_t)(**p - '0'); ++*p; ++digits; }
    if (!digits || isdigit((unsigned char)**p)) return false;
    *v = n;
    return true;
}
uint32_t kosync_xp_fragment(const char *xpath) {
    const char *f = xpath ? strstr(xpath, "/body/DocFragment[") : NULL;
    uint32_t n;
    if (!f) return 0;
    f += 18;
    return parse_uint(&f, &n) && *f == ']' ? n : 0;
}
static bool parse_xpath(kx_t *x, const char *xp) {
    const char *p = strstr(xp, "/body/DocFragment[");
    if (!p) return false;
    p = strchr(p, ']');
    if (!p || strncmp(p + 1, "/body", 5)) return false;
    p += 6;
    if (*p && *p != '/') return false;
    while (*p) {
        ++p;                                            /* the '/' */
        if (!*p) return false;
        if (!strncmp(p, "text()", 6)) {
            p += 6;
            uint32_t k = 1, off = 0;
            if (*p == '[') { ++p; if (!parse_uint(&p, &k) || *p++ != ']' || k < 1 || k > 65535) return false; }
            if (*p == '.') { ++p; if (!parse_uint(&p, &off)) return false; }
            if (*p) return false;
            x->has_text = true; x->want_node = (uint16_t)k; x->want_off = off;
            return true;
        }
        if (x->nsteps >= KX_DEPTH) return false;
        kx_step_t *s = &x->steps[x->nsteps];
        size_t n = 0;
        while (*p && *p != '/' && *p != '[') {
            if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-')) return false;
            if (n >= KX_NAME - 1) return false;
            s->name[n++] = (char)tolower((unsigned char)*p++);
        }
        if (!n) return false;
        s->name[n] = 0; s->idx = 1;
        if (*p == '[') { uint32_t k; ++p; if (!parse_uint(&p, &k) || *p++ != ']' || k < 1 || k > 65535) return false; s->idx = (uint16_t)k; }
        ++x->nsteps;
        if (*p && *p != '/') return false;
    }
    return true;
}

/* ---------- drivers ---------- */
static kx_status_t run(kx_t *x, kosync_xp_read_t rd, void *ctx) {
    size_t total = 0;
    while (x->status == KX_MORE) {
        size_t got = 0;
        if (!rd(ctx, x->buf, sizeof(x->buf), &got)) { x->status = KX_FAIL; break; }
        if (!got) { finish(x); break; }
        total += got;
        if (total > KX_MAX_BYTES) { x->status = KX_FAIL; break; }
        for (size_t i = 0; i < got && x->status == KX_MORE; ++i) step(x, x->buf[i]);
    }
    return x->status;
}
bool kosync_xp_locate(kosync_xp_read_t rd, void *ctx, uint32_t chapter1, uint32_t base_index, char *out, size_t cap) {
    if (!rd || !out || !cap || chapter1 < 1) return false;
    kx_t *x = calloc(1, sizeof(*x));
    if (!x) return false;
    x->want_base = base_index; x->chapter1 = chapter1; x->out = out; x->cap = cap; out[0] = 0;
    bool ok = run(x, rd, ctx) == KX_FOUND;
    free(x);
    if (!ok) out[0] = 0;
    return ok;
}
bool kosync_xp_resolve(kosync_xp_read_t rd, void *ctx, const char *xpath, uint32_t *base_index) {
    if (!rd || !xpath || !base_index) return false;
    kx_t *x = calloc(1, sizeof(*x));
    if (!x) return false;
    x->resolve = true;
    bool ok = parse_xpath(x, xpath);
    if (ok && x->nsteps == 0 && !x->has_text) { *base_index = 0; free(x); return true; }     /* chapter start */
    ok = ok && run(x, rd, ctx) == KX_FOUND;
    if (ok) *base_index = x->base_result;
    free(x);
    return ok;
}

/* ---------- our own text (UTF-8, already normalised) ---------- */
static uint32_t next_cp(const unsigned char **p, const unsigned char *e) {
    unsigned c = *(*p)++;
    int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
    uint32_t cp = more ? c & (0x3Fu >> more) : c;
    if (c >= 0x80 && !more) return 0xFFFD;
    for (; more && *p < e && (**p & 0xC0) == 0x80; --more) cp = (cp << 6) | (*(*p)++ & 0x3F);
    return more ? 0xFFFD : cp;
}
uint32_t kosync_xp_base_count(const char *s, size_t len) {
    const unsigned char *p = (const unsigned char *)s, *e = p + (s ? len : 0);
    uint32_t n = 0;
    while (p < e) if (is_base(next_cp(&p, e))) ++n;
    return n;
}
bool kosync_xp_text_offset(const char *s, size_t len, uint32_t index, size_t *off) {
    const unsigned char *b = (const unsigned char *)s, *p = b, *e = b + (s ? len : 0);
    uint32_t n = 0;
    while (p < e) {
        const unsigned char *at = p;
        if (!is_base(next_cp(&p, e))) continue;
        if (n++ == index) { *off = (size_t)(at - b); return true; }
    }
    return false;
}
