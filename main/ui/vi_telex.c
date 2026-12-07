/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile Telex engine; rules in vi_telex.h. No heap, no globals, reentrant. */
#include "vi_telex.h"
#ifdef KIIKO_VI_PROFILE  /* compiled for the vi profile only: the default build stays byte-identical */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "vi_telex_table.inc"

enum { MOD_NONE, MOD_CIRC, MOD_BREVE, MOD_HORN, MOD_STROKE };
enum { MAX_UNITS = 32 };
typedef struct { char base; uint8_t mod, tone; bool up; } unit_t;   /* base: lower-case ASCII letter */

static int vowel_index(char base, int mod) {
    switch (base) {
    case 'a': return mod == MOD_NONE ? 0 : mod == MOD_BREVE ? 1 : mod == MOD_CIRC ? 2 : -1;
    case 'e': return mod == MOD_NONE ? 3 : mod == MOD_CIRC ? 4 : -1;
    case 'i': return mod == MOD_NONE ? 5 : -1;
    case 'o': return mod == MOD_NONE ? 6 : mod == MOD_CIRC ? 7 : mod == MOD_HORN ? 8 : -1;
    case 'u': return mod == MOD_NONE ? 9 : mod == MOD_HORN ? 10 : -1;
    case 'y': return mod == MOD_NONE ? 11 : -1;
    default: return -1;
    }
}
static const char vowel_base[12] = {'a', 'a', 'a', 'e', 'e', 'i', 'o', 'o', 'o', 'u', 'u', 'y'};
static const uint8_t vowel_mod[12] = {MOD_NONE, MOD_BREVE, MOD_CIRC, MOD_NONE, MOD_CIRC, MOD_NONE, MOD_NONE, MOD_CIRC, MOD_HORN, MOD_NONE, MOD_HORN, MOD_NONE};

static bool is_vowel(const unit_t *u) { return u->base == 'a' || u->base == 'e' || u->base == 'i' || u->base == 'o' || u->base == 'u' || u->base == 'y'; }
static bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* Decode one code point into a unit; false when it is not a Vietnamese/ASCII letter. */
static bool decode_cp(uint32_t cp, unit_t *u) {
    if (cp < 0x80) {
        if (!alpha((char)cp)) return false;
        *u = (unit_t){lower((char)cp), MOD_NONE, 0, cp < 'a'};
        return true;
    }
    if (cp == 0x111 || cp == 0x110) { *u = (unit_t){'d', MOD_STROKE, 0, cp == 0x110}; return true; }
    for (int up = 0; up < 2; ++up)
        for (int v = 0; v < 12; ++v)
            for (int t = 0; t < 6; ++t)
                if ((up ? vt_upper : vt_lower)[v][t] == cp) { *u = (unit_t){vowel_base[v], vowel_mod[v], (uint8_t)t, up != 0}; return true; }
    return false;
}
/* Last code point before `end` (BMP only, strict UTF-8); returns its length or 0. */
static size_t last_cp(const char *s, size_t end, uint32_t *cp) {
    for (size_t n = 1; n <= 3 && n <= end; ++n) {
        unsigned char c = (unsigned char)s[end - n];
        if ((c & 0xc0) == 0x80) continue;
        if (n == 1 && c < 0x80) { *cp = c; return 1; }
        if (n == 2 && (c & 0xe0) == 0xc0) { *cp = ((uint32_t)(c & 0x1f) << 6) | ((unsigned char)s[end - 1] & 63); return *cp >= 0x80 ? 2 : 0; }
        if (n == 3 && (c & 0xf0) == 0xe0) {
            *cp = ((uint32_t)(c & 0x0f) << 12) | ((uint32_t)((unsigned char)s[end - 2] & 63) << 6) | ((unsigned char)s[end - 1] & 63);
            return *cp >= 0x800 ? 3 : 0;
        }
        return 0;
    }
    return 0;
}
size_t vi_telex_word_start(const char *text, size_t cursor) {
    size_t at = cursor;
    while (at) {
        uint32_t cp; unit_t u;
        size_t n = last_cp(text, at, &cp);
        if (!n || !decode_cp(cp, &u)) break;
        at -= n;
    }
    return at;
}

static size_t encode(const unit_t *u, char *out) {
    uint32_t cp;
    int v = vowel_index(u->base, u->mod);
    if (u->base == 'd' && u->mod == MOD_STROKE) cp = u->up ? 0x110 : 0x111;
    else if (v >= 0) cp = (u->up ? vt_upper : vt_lower)[v][u->tone];
    else cp = (unsigned char)(u->up ? u->base - 32 : u->base);
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xc0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 63)); return 2; }
    out[0] = (char)(0xe0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 63)); out[2] = (char)(0x80 | (cp & 63)); return 3;
}

/* Nucleus = last run of vowels, minus the u of "qu" and the i of "gi" (when another vowel follows in the run). */
static bool nucleus(const unit_t *w, size_t n, size_t *s, size_t *e) {
    size_t end = n;
    while (end && !is_vowel(&w[end - 1])) --end;
    if (!end) return false;
    size_t start = end;
    while (start && is_vowel(&w[start - 1])) --start;
    if (start && w[start].base == 'u' && w[start - 1].base == 'q') ++start;
    else if (start && w[start].base == 'i' && w[start - 1].base == 'g' && end - start >= 2) ++start;
    if (start >= end) return false;
    *s = start; *e = end; return true;
}
static void place_tone(unit_t *w, size_t n, unsigned tone) {
    size_t s, e;
    if (!tone || !nucleus(w, n, &s, &e)) return;
    size_t at = s + (e - s >= 3 ? 1 : 0);
    bool marked = false;
    for (size_t i = s; i < e; ++i) if (w[i].mod != MOD_NONE) { at = i; marked = true; }
    if (!marked && e - s == 2) {
        at = e < n ? s + 1 : s;   /* final consonant: second vowel (toan -> toan with the tone on a), open: first */
    }
    w[at].tone = (uint8_t)tone;
}
static unsigned word_tone(const unit_t *w, size_t n) {
    unsigned tone = 0;
    for (size_t i = 0; i < n; ++i) if (w[i].tone) tone = w[i].tone;
    return tone;
}
static void normalize(unit_t *w, size_t n) {
    unsigned tone = word_tone(w, n);
    if (!tone) return;
    size_t s, e;
    if (!nucleus(w, n, &s, &e)) return;
    for (size_t i = 0; i < n; ++i) w[i].tone = 0;
    place_tone(w, n, tone);
}
static bool vowel_after(const unit_t *w, size_t n, size_t at) {
    for (size_t i = at + 1; i < n; ++i) if (is_vowel(&w[i])) return true;
    return false;
}
static bool append(unit_t *w, size_t *n, char key) {
    if (*n >= MAX_UNITS) return false;
    w[(*n)++] = (unit_t){lower(key), MOD_NONE, 0, key >= 'A' && key <= 'Z'};
    return true;
}
static bool apply(unit_t *w, size_t *n, char key) {
    char k = lower(key);
    const char *tones = "sfrxj";
    const char *hit = strchr(tones, k);
    if (hit && k) {
        size_t s, e;
        if (!nucleus(w, *n, &s, &e)) return append(w, n, key);
        unsigned want = (unsigned)(hit - tones) + 1, cur = word_tone(w, *n);
        for (size_t i = 0; i < *n; ++i) w[i].tone = 0;
        if (cur == want) return append(w, n, key);              /* undo: "ass" -> "as" */
        place_tone(w, *n, want);
        return true;
    }
    if (k == 'z') {
        if (!word_tone(w, *n)) return append(w, n, key);
        for (size_t i = 0; i < *n; ++i) w[i].tone = 0;
        return true;
    }
    if (k == 'd') {
        if (*n && w[*n - 1].base == 'd') {
            if (w[*n - 1].mod == MOD_NONE) { w[*n - 1].mod = MOD_STROKE; return true; }
            w[*n - 1].mod = MOD_NONE; return append(w, n, key);
        }
        return append(w, n, key);
    }
    if (k == 'a' || k == 'e' || k == 'o') {
        for (size_t i = *n; i-- > 0;) {
            if (w[i].base != k) continue;
            if (vowel_after(w, *n, i)) break;
            if (w[i].mod == MOD_NONE) { w[i].mod = MOD_CIRC; return true; }
            if (w[i].mod == MOD_CIRC) { w[i].mod = MOD_NONE; return append(w, n, key); }
            break;                                              /* a-breve, o-horn: leave */
        }
        return append(w, n, key);
    }
    if (k == 'w') {
        for (size_t i = *n; i-- > 0;) {
            char b = w[i].base;
            if (b != 'a' && b != 'o' && b != 'u') continue;
            if (vowel_after(w, *n, i)) break;
            bool pair = b == 'o' && i && w[i - 1].base == 'u' && !(i > 1 && w[i - 2].base == 'q');
            if (b == 'a') {
                if (w[i].mod == MOD_NONE) { w[i].mod = MOD_BREVE; return true; }
                if (w[i].mod == MOD_BREVE) { w[i].mod = MOD_NONE; return append(w, n, key); }
                break;
            }
            if (w[i].mod == MOD_HORN) {
                w[i].mod = MOD_NONE;
                if (pair && w[i - 1].mod == MOD_HORN) w[i - 1].mod = MOD_NONE;
                return append(w, n, key);
            }
            w[i].mod = MOD_HORN;
            if (pair) w[i - 1].mod = MOD_HORN;
            return true;
        }
        return append(w, n, key);
    }
    return append(w, n, key);
}

size_t vi_telex_feed(const char *word, size_t len, char key, char *out, size_t cap) {
    unit_t w[MAX_UNITS + 1];
    size_t n = 0, at = 0;
    if (!word || !out || !cap || !alpha(key) || len > 3 * MAX_UNITS) return 0;
    while (at < len) {
        uint32_t cp = 0; size_t used = 0;
        unsigned char c = (unsigned char)word[at];
        if (c < 0x80) { cp = c; used = 1; }
        else if ((c & 0xe0) == 0xc0 && at + 1 < len && (word[at + 1] & 0xc0) == 0x80) { cp = ((uint32_t)(c & 0x1f) << 6) | (word[at + 1] & 63); used = 2; }
        else if ((c & 0xf0) == 0xe0 && at + 2 < len && (word[at + 1] & 0xc0) == 0x80 && (word[at + 2] & 0xc0) == 0x80) {
            cp = ((uint32_t)(c & 0x0f) << 12) | ((uint32_t)(word[at + 1] & 63) << 6) | (word[at + 2] & 63); used = 3;
        } else return 0;
        if (n >= MAX_UNITS || !decode_cp(cp, &w[n])) return 0;
        ++n; at += used;
    }
    if (!apply(w, &n, key)) return 0;
    normalize(w, n);
    size_t total = 0;
    for (size_t i = 0; i < n; ++i) {
        char tmp[3];
        size_t k = encode(&w[i], tmp);
        if (total + k + 1 > cap) return 0;
        memcpy(out + total, tmp, k); total += k;
    }
    out[total] = 0;
    return total;
}

bool vi_autocap_wanted(const char *text, size_t cursor) {
    if (!text) return false;
    size_t i = cursor, spaces = 0;
    while (i > 0 && text[i - 1] == ' ') { --i; ++spaces; }
    if (i == 0) return spaces == 0;  /* start of the text; only spaces before the caret is not a sentence start */
    return spaces > 0 && (text[i - 1] == '.' || text[i - 1] == '!' || text[i - 1] == '?');
}
#endif /* KIIKO_VI_PROFILE */
