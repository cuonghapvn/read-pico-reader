/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 11: see lock_plate.h. */
#include "lock_plate.h"
#include "lock_extra.h"
#include <stdio.h>
#include <string.h>

/* Declared here because the espressif/qrcode component only exports qrcode.h; the Nayuki symbols are linked in with it. */
extern bool qrcodegen_encodeText(const char *text, uint8_t tempBuffer[], uint8_t qrcode[], int ecl, int minVersion,
                                 int maxVersion, int mask, bool boostEcl);
extern int qrcodegen_getSize(const uint8_t qrcode[]);
extern bool qrcodegen_getModule(const uint8_t qrcode[], int x, int y);
#define QR_ECC_MEDIUM 1
#define QR_MASK_AUTO (-1)

#define BLOB_MAGIC UINT32_C(0x4C504C31)   /* "LPL1" */
#define BLOB_VERSION 2
static const char *const PRESETS[3] = {"Đang họp", "Đi vắng", "Không làm phiền"};

void lp_defaults(lock_plate_t *p) { memset(p, 0, sizeof(*p)); }

static int seq_len(const unsigned char *s) {
    if (s[0] < 0x80) return 1;
    int n = (s[0] & 0xE0) == 0xC0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : (s[0] & 0xF8) == 0xF0 ? 4 : 0;
    if (!n || s[0] < 0xC2 || s[0] > 0xF4) return 0;
    for (int i = 1; i < n; ++i) if ((s[i] & 0xC0) != 0x80) return 0;
    return n;
}
size_t lp_clean(char *dst, size_t cap, size_t max_chars, const char *src) {
    if (!cap) return 0;
    size_t o = 0, chars = 0;
    bool pend = false;                                   /* a blank waits until the next visible character */
    for (const unsigned char *s = (const unsigned char *)(src ? src : ""); *s;) {
        int n = seq_len(s);
        if (!n) break;                                   /* invalid UTF-8: keep what is valid so far */
        const unsigned char *c = s;
        s += n;
        if (n == 1) {
            if (*c == ' ' || *c == '\n' || *c == '\t' || *c == '\r') { pend = o > 0; continue; }
            if (*c < 0x20 || *c == 0x7f) continue;
        } else if (n == 2 && c[0] == 0xC2 && c[1] < 0xA0) continue;   /* C1 controls */
        size_t extra = pend ? 1 : 0;
        if (chars + extra + 1 > max_chars || o + extra + (size_t)n + 1 > cap) break;
        if (pend) { dst[o++] = ' '; ++chars; pend = false; }
        memcpy(dst + o, c, (size_t)n);
        o += (size_t)n;
        ++chars;
    }
    dst[o] = 0;
    return o;
}
static void clean_in_place(char *f, size_t cap, size_t max_chars) {
    char t[LP_BUF];
    f[cap - 1] = 0;
    lp_clean(t, cap, max_chars, f);
    memset(f, 0, cap);
    strcpy(f, t);
}
void lp_sanitize(lock_plate_t *p) {
    if (p->text_sel > LP_TEXT_CUSTOM) p->text_sel = 0;
    if (p->orient >= LP_ORIENTS) p->orient = 0;
    if (p->card_orient >= LP_ORIENTS) p->card_orient = 0;
    if (p->frame >= LP_FRAMES) p->frame = 0;
    p->card_back = p->card_back ? 1 : 0;
    if (p->note_frame >= LE_NOTE_FRAMES) p->note_frame = 0;
    p->reserved = 0;
    clean_in_place(p->custom, sizeof(p->custom), LP_CHARS);
    clean_in_place(p->line2, sizeof(p->line2), LP_CHARS);
    clean_in_place(p->name, sizeof(p->name), LP_CHARS);
    clean_in_place(p->phone, sizeof(p->phone), LP_PHONE_CHARS);
    clean_in_place(p->email, sizeof(p->email), LP_EMAIL_CHARS);
    clean_in_place(p->note, sizeof(p->note), LP_CHARS);
    p->idnum[sizeof(p->idnum) - 1] = 0;
    char id[LP_ID_BUF];                                  /* Code 128 B: printable ASCII only, kept as typed (spaces too) */
    size_t k = 0;
    for (const char *c = p->idnum; *c && k < LP_ID_CHARS; ++c) if ((unsigned char)*c >= 32 && (unsigned char)*c <= 126) id[k++] = *c;
    id[k] = 0;
    memset(p->idnum, 0, sizeof(p->idnum));
    strcpy(p->idnum, id);
}

static uint32_t fnv(const uint8_t *b, size_t n) {
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}
#define BODY_AT 5
#define V1_BODY (sizeof(lock_plate_t) - LP_ID_BUF)       /* wave 11 struct = the same fields without idnum, same offsets */
#define BLOB_SIZE (BODY_AT + sizeof(lock_plate_t) + 4)
#define BLOB_SIZE_V1 (BODY_AT + V1_BODY + 4)
size_t lp_encode(const lock_plate_t *p, uint8_t *out, size_t cap) {
    if (cap < BLOB_SIZE) return 0;
    uint32_t m = BLOB_MAGIC;
    memcpy(out, &m, 4);
    out[4] = BLOB_VERSION;
    memcpy(out + BODY_AT, p, sizeof(*p));
    uint32_t c = fnv(out, BODY_AT + sizeof(*p));
    memcpy(out + BODY_AT + sizeof(*p), &c, 4);
    return BLOB_SIZE;
}
bool lp_decode(lock_plate_t *p, const uint8_t *in, size_t len) {
    const bool v1 = len == BLOB_SIZE_V1;
    if (len != BLOB_SIZE && !v1) return false;
    const size_t body = v1 ? V1_BODY : sizeof(*p);
    uint32_t m, c;
    memcpy(&m, in, 4);
    memcpy(&c, in + BODY_AT + body, 4);
    if (m != BLOB_MAGIC || in[4] != (v1 ? 1 : BLOB_VERSION) || c != fnv(in, BODY_AT + body)) return false;
    lock_plate_t t, u;
    memset(&t, 0, sizeof(t));
    memcpy(&t, in + BODY_AT, body);
    if (v1) t.note_frame = t.avatar_rev = t.reserved = 0;      /* wave 11 kept these bytes as zero padding */
    if (t.text_sel > LP_TEXT_CUSTOM || t.orient >= LP_ORIENTS || t.card_orient >= LP_ORIENTS || t.frame >= LP_FRAMES ||
        t.note_frame >= LE_NOTE_FRAMES) return false;
    u = t;
    lp_sanitize(&u);                                     /* refuse a blob whose strings are not already clean */
    if (memcmp(&u, &t, sizeof(t))) return false;
    *p = t;
    return true;
}

const char *lp_preset(int i) { return PRESETS[i < 0 || i > 2 ? 0 : i]; }
const char *lp_plate_text(const lock_plate_t *p) {
    if (p->text_sel == LP_TEXT_CUSTOM) return p->custom[0] ? p->custom : PRESETS[0];
    return PRESETS[p->text_sel > 2 ? 0 : p->text_sel];
}

typedef struct { const lp_metrics_t *m; int eff; void *ctx; } fit_ctx_t;
static int fit_width(const char *s, size_t len, void *c) {
    const fit_ctx_t *f = c;
    return f->m->width(f->eff, s, len, f->ctx);
}
int lp_fit(const char *text, int box_w, int box_h, const int *sizes, int nsizes, const lp_metrics_t *m, void *ctx,
           text_span_t *spans, int max_spans, int *out_px, bool *fits) {
    const size_t len = strlen(text);
    int n = 0;
    for (int i = 0; i < nsizes; ++i) {
        fit_ctx_t f = {m, m->eff_px(sizes[i]), ctx};
        const bool last = i == nsizes - 1;
        bool words_ok = true;
        for (size_t a = 0; a < len && words_ok;) {       /* no single word wider than the box: it would break mid-word */
            while (a < len && text[a] == ' ') ++a;
            size_t b = a;
            while (b < len && text[b] != ' ') ++b;
            if (b > a && fit_width(text + a, b - a, &f) > box_w) words_ok = false;
            a = b;
        }
        if (!words_ok && !last) continue;
        n = text_wrap(text, len, box_w, fit_width, &f, spans, max_spans);
        bool ok = words_ok && n < max_spans && n * (f.eff * 14 / 10) <= box_h;
        *out_px = sizes[i];
        *fits = ok;
        if (ok || last) return n;
    }
    return n;
}

void lp_layout(int W, int H, int frame, bool has_line2, lp_rect_t *fr, lp_rect_t *mr, lp_rect_t *lr) {
    const int margin = 24, pad = frame == 3 ? 84 : 60;
    *fr = (lp_rect_t){margin, margin, W - 2 * margin, H - 2 * margin};
    const lp_rect_t in = {fr->x + pad, fr->y + pad, fr->w - 2 * pad, fr->h - 2 * pad};
    if (!has_line2) { *mr = in; *lr = (lp_rect_t){in.x, in.y + in.h, in.w, 0}; return; }
    const int line_h = in.h * 22 / 100 < 110 ? 110 : in.h * 22 / 100;
    *mr = (lp_rect_t){in.x, in.y, in.w, in.h - line_h - 16};
    *lr = (lp_rect_t){in.x, in.y + in.h - line_h, in.w, line_h};
}

static char *esc(char *o, char *end, const char *v) {
    for (; *v; ++v) {
        if (*v == '\r') continue;
        const bool two = *v == '\n' || *v == '\\' || *v == ',' || *v == ';';
        if (o + (two ? 2 : 1) > end) return end + 1;     /* overflow marker */
        if (two) *o++ = '\\';
        *o++ = *v == '\n' ? 'n' : *v;
    }
    return o;
}
static char *put(char *o, char *end, const char *s) {
    size_t n = strlen(s);
    if (o > end || o + n > end) return end + 1;
    memcpy(o, s, n);
    return o + n;
}
size_t lp_vcard(const lock_plate_t *p, char *out, size_t cap) {
    if (!cap || !(p->name[0] || p->phone[0] || p->email[0] || p->note[0])) return 0;
    char *o = out, *end = out + cap - 1;
    o = put(o, end, "BEGIN:VCARD\r\nVERSION:3.0\r\nFN:");
    o = esc(o, end, p->name[0] ? p->name : p->email[0] ? p->email : p->phone[0] ? p->phone : "-");
    o = put(o, end, "\r\nN:");
    o = esc(o, end, p->name);
    o = put(o, end, ";;;;\r\n");
    if (p->phone[0]) { o = put(o, end, "TEL;TYPE=CELL:"); o = esc(o, end, p->phone); o = put(o, end, "\r\n"); }
    if (p->email[0]) { o = put(o, end, "EMAIL;TYPE=INTERNET:"); o = esc(o, end, p->email); o = put(o, end, "\r\n"); }
    if (p->note[0]) { o = put(o, end, "NOTE:"); o = esc(o, end, p->note); o = put(o, end, "\r\n"); }
    o = put(o, end, "END:VCARD\r\n");
    if (o > end) { out[0] = 0; return 0; }               /* did not fit: never a truncated card */
    *o = 0;
    return (size_t)(o - out);
}

int lp_qr_encode(const char *text, uint8_t *qr, uint8_t *tmp) {
    if (!text || !*text) return 0;
    return qrcodegen_encodeText(text, tmp, qr, QR_ECC_MEDIUM, 1, LP_QR_MAX_VERSION, QR_MASK_AUTO, false) ? qrcodegen_getSize(qr) : 0;
}
bool lp_qr_module(const uint8_t *qr, int x, int y) { return qrcodegen_getModule(qr, x, y); }
