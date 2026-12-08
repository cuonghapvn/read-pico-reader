#!/usr/bin/env python3
"""vi profile wave 11: lock-screen name plate + ID card (main/notes/lock_plate.c) under ASan/UBSan: field cleaning (control
characters, newline -> space, trim, 40-character UTF-8 cut, invalid UTF-8), enum bounds (frame/orientation/text choice),
versioned blob round trip and refusal of a flipped/short/dirty/out-of-range blob, plate text choice, auto text fit (biggest
size that fits, no word broken, monotonic), layout bounds for 4 frames x 3 orientations, vCard 3.0 escaping (comma,
semicolon, backslash, newline), and the QR encoder (ECC level M in the format bits, version <= 20, byte mode = same modules
as qrcodegen_encodeBinary of the UTF-8 bytes). Personal data in fixtures is made up (Nguyễn Văn A, 0900000000, a@example.com).
The QR part needs qrcodegen.c from the espressif/qrcode component, found in any build tree under build/."""
import subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
N = ROOT / 'main/notes'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lock_plate.h"
#include "qrcodegen.h"

static int cps(const char *s) { int n = 0; for (; *s; ++s) if (((unsigned char)*s & 0xC0) != 0x80) ++n; return n; }

static void test_clean(void) {
    char o[LP_BUF];
    assert(lp_clean(o, sizeof o, 40, "  Đang \t họp\n\n ngay  ") == strlen("Đang họp ngay") && !strcmp(o, "Đang họp ngay"));
    assert(lp_clean(o, sizeof o, 40, "a\x01\x7f" "b\r\nc") == 4 && !strcmp(o, "ab c"));            /* controls dropped, newline -> one space */
    assert(lp_clean(o, sizeof o, 40, "x\xC2\x85y") == 2 && !strcmp(o, "xy"));                       /* C1 control */
    assert(lp_clean(o, sizeof o, 40, "   ") == 0 && !o[0]);
    char big[400] = ""; for (int i = 0; i < 100; ++i) strcat(big, "\xE1\xBB\x87");                  /* 100 x ệ */
    size_t n = lp_clean(o, sizeof o, 40, big);
    assert(cps(o) == 40 && n == 120 && strlen(o) == 120);                                           /* 40 chars, 3 bytes each, fits LP_BUF */
    n = lp_clean(o, sizeof o, 100, big);
    assert(n <= sizeof o - 1 && n % 3 == 0 && cps(o) == (int)(n / 3));                              /* byte cap wins, never half a character */
    assert(lp_clean(o, sizeof o, 40, "ok\xC3") == 2 && !strcmp(o, "ok"));                           /* truncated sequence */
    assert(lp_clean(o, sizeof o, 40, "ok\xFF" "zz") == 2 && !strcmp(o, "ok"));                      /* invalid byte */
    assert(lp_clean(o, sizeof o, 40, "ok\xC0\x80") == 2);                                           /* overlong */
    assert(lp_clean(o, 5, 40, "abcdefgh") == 4 && !strcmp(o, "abcd"));
    assert(lp_clean(o, sizeof o, 40, NULL) == 0);
}

static void fill(lock_plate_t *p) {
    lp_defaults(p);
    strcpy(p->name, "Nguyễn Văn A"); strcpy(p->phone, "0900000000"); strcpy(p->email, "a@example.com"); strcpy(p->note, "Gặp ở triển lãm");
    strcpy(p->custom, "Quay lại sau"); strcpy(p->line2, "Quay lại lúc 15:00");
    p->text_sel = 3; p->orient = 1; p->frame = 2; p->card_orient = 2; p->card_back = 1;
}
static void test_blob(void) {
    lock_plate_t p, q; fill(&p); lp_sanitize(&p);
    uint8_t b[sizeof(lock_plate_t) + 16];
    size_t n = lp_encode(&p, b, sizeof b);
    assert(n && n <= sizeof b && lp_encode(&p, b, n - 1) == 0);
    lp_defaults(&q); assert(lp_decode(&q, b, n) && !memcmp(&p, &q, sizeof p));
    assert(!lp_decode(&q, b, n - 1) && !lp_decode(&q, b, n + 1) && !lp_decode(&q, b, 0));
    for (size_t i = 0; i < n; i += 7) { uint8_t c[sizeof b]; memcpy(c, b, n); c[i] ^= 0x04; lock_plate_t r = p; r.frame = 1; assert(!lp_decode(&r, c, n) && r.frame == 1); }
    /* out-of-range enums and dirty strings are refused even with a valid checksum */
    lock_plate_t bad = p; bad.frame = 9; n = lp_encode(&bad, b, sizeof b); assert(!lp_decode(&q, b, n));
    bad = p; bad.orient = LP_ORIENTS; n = lp_encode(&bad, b, sizeof b); assert(!lp_decode(&q, b, n));
    bad = p; bad.text_sel = 4; n = lp_encode(&bad, b, sizeof b); assert(!lp_decode(&q, b, n));
    bad = p; strcpy(bad.name, "  dirty\n"); n = lp_encode(&bad, b, sizeof b); assert(!lp_decode(&q, b, n));
    /* sanitize clamps: frame choice bounds */
    bad = p; bad.frame = 200; bad.orient = 77; bad.card_orient = 5; bad.text_sel = 9; bad.card_back = 7; memset(bad.name, 'x', sizeof bad.name);
    lp_sanitize(&bad);
    assert(bad.frame < LP_FRAMES && bad.orient < LP_ORIENTS && bad.card_orient < LP_ORIENTS && bad.text_sel <= LP_TEXT_CUSTOM && bad.card_back == 1);
    assert(cps(bad.name) == LP_CHARS && strlen(bad.name) == LP_CHARS);
    for (int f = 0; f < 256; ++f) { lock_plate_t t = p; t.frame = (uint8_t)f; lp_sanitize(&t); assert(t.frame < LP_FRAMES); }
}

static void test_text(void) {
    lock_plate_t p; lp_defaults(&p);
    assert(!strcmp(lp_plate_text(&p), "Đang họp"));
    p.text_sel = 1; assert(!strcmp(lp_plate_text(&p), "Đi vắng"));
    p.text_sel = 2; assert(!strcmp(lp_plate_text(&p), "Không làm phiền"));
    p.text_sel = 3; assert(!strcmp(lp_plate_text(&p), "Đang họp"));               /* empty custom falls back */
    strcpy(p.custom, "Ăn trưa"); assert(!strcmp(lp_plate_text(&p), "Ăn trưa"));
    assert(!strcmp(lp_preset(-1), "Đang họp") && !strcmp(lp_preset(9), "Đang họp"));
}

static int eff(int px) { return px + 2; }
static int width(int e, const char *s, size_t len, void *ctx) { (void)ctx; int n = 0; for (size_t i = 0; i < len; ++i) if (((unsigned char)s[i] & 0xC0) != 0x80) ++n; return n * e * 6 / 10; }
static void test_fit(void) {
    static const int S[] = {200, 170, 150, 130, 112, 96, 84, 72, 62, 54, 46, 40, 34};
    const lp_metrics_t m = {eff, width};
    text_span_t sp[8]; int px = 0; bool fits = false;
    int n = lp_fit("Đi vắng", 552, 700, S, 13, &m, NULL, sp, 8, &px, &fits);
    assert(fits && n >= 1 && n * (eff(px) * 14 / 10) <= 700);
    for (int i = 0; i < 13 && S[i] > px; ++i) {          /* every bigger size was rejected: the largest fitting size is chosen */
        int one = 0; bool f1 = true; const int single[1] = {S[i]};
        lp_fit("Đi vắng", 552, 700, single, 1, &m, NULL, sp, 8, &one, &f1);
        assert(!f1);
    }
    /* monotonic: a longer text never gets a bigger size */
    const char *texts[] = {"Đi", "Đi vắng", "Đang họp ở phòng lớn", "Không làm phiền xin cảm ơn nhiều lắm đấy", "Không làm phiền xin cảm ơn nhiều lắm đấy bạn ơi, quay lại sau nhé các bạn thân mến"};
    int last = 1000;
    for (int i = 0; i < 5; ++i) {
        n = lp_fit(texts[i], 552, 700, S, 13, &m, NULL, sp, 8, &px, &fits);
        assert(px <= last && n >= 1); last = px;
        if (fits) { assert(n * (eff(px) * 14 / 10) <= 700); for (int k = 0; k < n; ++k) { assert(width(eff(px), texts[i] + sp[k].start, sp[k].end - sp[k].start, NULL) <= 552); } }
    }
    /* no word is broken across lines when some size avoids it */
    n = lp_fit("Không làm phiền", 400, 900, S, 13, &m, NULL, sp, 8, &px, &fits);
    assert(fits);
    const char *whole = "Không làm phiền";
    for (int k = 0; k < n; ++k) { assert(whole[sp[k].start] != ' ' && (sp[k].start == 0 || whole[sp[k].start - 1] == ' ')); }
    /* a word wider than the box at every size: smallest size used, fits false */
    char w[100]; memset(w, 'a', 99); w[99] = 0;
    n = lp_fit(w, 100, 100, S, 13, &m, NULL, sp, 8, &px, &fits);
    assert(px == 34 && !fits && n >= 1);
}

static void test_layout(void) {
    for (int orient = 0; orient < LP_ORIENTS; ++orient) for (int frame = 0; frame < LP_FRAMES; ++frame) for (int two = 0; two < 2; ++two) {
        int W = orient ? 1216 : 684, H = orient ? 684 : 1216;
        lp_rect_t f, m, l; lp_layout(W, H, frame, two, &f, &m, &l);
        assert(f.x >= 0 && f.y >= 0 && f.x + f.w <= W && f.y + f.h <= H);
        assert(m.x >= f.x && m.y >= f.y && m.x + m.w <= f.x + f.w && m.y + m.h <= f.y + f.h && m.w > 200 && m.h > 100);
        if (two) { assert(l.h >= 110 && l.y >= m.y + m.h && l.y + l.h <= f.y + f.h && l.x == m.x); }
        else assert(l.h == 0);
    }
}

static void test_vcard(void) {
    lock_plate_t p; fill(&p); char o[LP_VCARD_MAX];
    size_t n = lp_vcard(&p, o, sizeof o);
    assert(n == strlen(o) && n > 60);
    assert(!strncmp(o, "BEGIN:VCARD\r\nVERSION:3.0\r\nFN:Nguyễn Văn A\r\nN:Nguyễn Văn A;;;;\r\n", 50));
    assert(strstr(o, "TEL;TYPE=CELL:0900000000\r\n") && strstr(o, "EMAIL;TYPE=INTERNET:a@example.com\r\n") && strstr(o, "NOTE:Gặp ở triển lãm\r\n"));
    assert(!strcmp(o + n - 11, "END:VCARD\r\n"));
    /* escaping */
    lp_defaults(&p); strcpy(p.name, "A, B; C\\D"); strcpy(p.note, "dòng1\ndòng2\r\nx");
    n = lp_vcard(&p, o, sizeof o);
    assert(strstr(o, "FN:A\\, B\\; C\\\\D\r\n") && strstr(o, "N:A\\, B\\; C\\\\D;;;;\r\n"));
    assert(strstr(o, "NOTE:dòng1\\ndòng2\\nx\r\n"));
    assert(!strchr(strstr(o, "NOTE:"), '\n') || strstr(o, "x\r\nEND"));               /* no raw newline inside the value */
    /* fallbacks and empties */
    lp_defaults(&p); assert(lp_vcard(&p, o, sizeof o) == 0);
    strcpy(p.phone, "0900000000"); assert(lp_vcard(&p, o, sizeof o) && strstr(o, "FN:0900000000\r\n") && !strstr(o, "EMAIL"));
    /* does not fit: nothing, never a truncated card */
    fill(&p); for (size_t cap = 1; cap < 120; cap += 13) { memset(o, 'z', sizeof o); assert(lp_vcard(&p, o, cap) == 0 && o[0] == 0); }
    size_t full = lp_vcard(&p, o, sizeof o); assert(lp_vcard(&p, o, full) == 0 && lp_vcard(&p, o, full + 1) == full);
    /* worst case: every character escaped */
    memset(&p, 0, sizeof p); for (int i = 0; i < 39; ++i) { strcat(p.name, ","); strcat(p.note, ";"); } strcpy(p.email, "a@example.com");
    n = lp_vcard(&p, o, sizeof o); assert(n > 0 && n < LP_VCARD_MAX);
}

static int format_bits(const uint8_t *q) {
    int bits = 0;
    for (int i = 0; i <= 5; ++i) bits |= (qrcodegen_getModule(q, 8, i) ? 1 : 0) << i;
    bits |= (qrcodegen_getModule(q, 8, 7) ? 1 : 0) << 6;
    bits |= (qrcodegen_getModule(q, 8, 8) ? 1 : 0) << 7;
    bits |= (qrcodegen_getModule(q, 7, 8) ? 1 : 0) << 8;
    for (int i = 9; i < 15; ++i) bits |= (qrcodegen_getModule(q, 14 - i, 8) ? 1 : 0) << i;
    return bits ^ 0x5412;
}
static void test_qr(void) {
    static uint8_t qr[LP_QR_BUF], tmp[LP_QR_BUF], ref[qrcodegen_BUFFER_LEN_MAX], reft[qrcodegen_BUFFER_LEN_MAX];
    lock_plate_t p; fill(&p); char vc[LP_VCARD_MAX];
    size_t len = lp_vcard(&p, vc, sizeof vc); assert(len);
    int side = lp_qr_encode(vc, qr, tmp);
    assert(side >= 21 && side <= 17 + 4 * LP_QR_MAX_VERSION && (side - 17) % 4 == 0);
    assert(((format_bits(qr) >> 13) & 3) == 0);                                  /* ECC indicator 00 = level M (L would be 01) */
    /* byte mode over the raw UTF-8 bytes: identical modules to encodeBinary at ECC M */
    memcpy(reft, vc, len);
    assert(qrcodegen_encodeBinary(reft, len, ref, qrcodegen_Ecc_MEDIUM, 1, LP_QR_MAX_VERSION, qrcodegen_Mask_AUTO, false));
    assert(qrcodegen_getSize(ref) == side);
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) assert(lp_qr_module(qr, x, y) == qrcodegen_getModule(ref, x, y));
    /* finder patterns in three corners, quiet area outside is not part of the matrix */
    for (int k = 0; k < 3; ++k) { int ox = k == 1 ? side - 7 : 0, oy = k == 2 ? side - 7 : 0;
        for (int i = 0; i < 7; ++i) for (int j = 0; j < 7; ++j) { bool ring = i == 0 || j == 0 || i == 6 || j == 6, core = i >= 2 && i <= 4 && j >= 2 && j <= 4; assert(lp_qr_module(qr, ox + i, oy + j) == (ring || core)); } }
    /* size grows with the payload (ECC M byte capacity: v1 14, v2 26, v3 42 bytes) */
    char t[200]; memset(t, 'a', sizeof t); t[14] = 0; assert(lp_qr_encode(t, qr, tmp) == 21);
    t[14] = 'a'; t[15] = 0; assert(lp_qr_encode(t, qr, tmp) == 25);
    /* longest card still fits the version cap, empty text and too long text give 0 */
    memset(&p, 0, sizeof p); memset(p.name, 'N', 40); memset(p.note, 'o', 40); memset(p.email, 'e', 60); memset(p.phone, '9', 20);
    assert(lp_vcard(&p, vc, sizeof vc) && lp_qr_encode(vc, qr, tmp) > 0);
    assert(lp_qr_encode("", qr, tmp) == 0 && lp_qr_encode(NULL, qr, tmp) == 0);
    char huge[1500]; memset(huge, 'h', sizeof huge - 1); huge[sizeof huge - 1] = 0; assert(lp_qr_encode(huge, qr, tmp) == 0);
}

int main(void) { test_clean(); test_blob(); test_text(); test_fit(); test_layout(); test_vcard(); test_qr(); puts("ok"); return 0; }
'''

def find_qrcodegen():
    hits = sorted((ROOT / 'build').glob('*/*/source/managed_components/espressif__qrcode/qrcodegen.c')) + \
           sorted((ROOT / 'build').glob('*/*/*/source/managed_components/espressif__qrcode/qrcodegen.c'))
    return hits[0] if hits else None

def run():
    qr = find_qrcodegen()
    assert qr, 'qrcodegen.c (espressif/qrcode component) not found under build/: run `sh hq/build.sh` once'
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-label', '-Wno-unused-variable',
                        '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-g', '-I' + str(N), '-I' + str(qr.parent),
                        str(src), str(N / 'lock_plate.c'), str(N / 'notes_text.c'), str(qr), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: lock plate + ID card (field cleaning, blob round trip/refusals, enum bounds, text fit, layout bounds, vCard escaping, QR ECC M byte mode)')

if __name__ == '__main__':
    run()
