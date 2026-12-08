#!/usr/bin/env python3
"""vi profile wave 24: pinned-note frames + ID card photo/barcode (main/notes/lock_extra.c, lock_plate.c) under ASan/UBSan:
 - frame geometry: 4 frames, every rectangle inside the 684x1216 canvas, body/head/foot inside the paper, never touching a
   decoration rectangle or each other, body still wide/tall enough for the 46->26 px fit; out-of-range frame = frame 0;
 - Code 128 B: symbol table sanity (11 modules per symbol, even bar parity, unique), the Wikipedia check value, and four
   vectors made by macOS CoreImage CICode128BarcodeGenerator (an independent encoder; quiet space 0), size formula, refusal of
   empty/non-ASCII/too long text, cap too small;
 - avatar: centre crop of a wide image, box scale, Floyd-Steinberg (flat white/black/mid grey, 4 levels), 2-bit packing, file
   image round trip + refusals (flipped byte, wrong size), tiny source;
 - lock_plate blob v2: round trip, v1 (wave 11) blob still reads with the new fields zero, version/size mismatches refused,
   sanitize of note frame / ID number (non-ASCII dropped, 20 chars).
The blob part needs qrcodegen.c from the espressif/qrcode component, found in any build tree under build/."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
N = ROOT / 'main/notes'

C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lock_extra.h"
#include "lock_plate.h"

static void test_geom(void) {
    for (int f = -1; f <= LE_NOTE_FRAMES; ++f) {
        le_note_geom_t g; le_note_geom(f, &g);
        const le_rect_t cv = {0, 0, LE_CANVAS_W, LE_CANVAS_H};
        const le_rect_t r[4] = {g.paper, g.body, g.head, g.foot};
        for (int i = 0; i < 4; ++i) assert(r[i].w > 0 && r[i].h > 0);
        assert(g.ndeco >= 2 && g.ndeco <= LE_MAX_DECO);
        for (int i = 1; i < 4; ++i)                       /* text boxes sit inside the sheet */
            assert(r[i].x >= g.paper.x && r[i].y >= g.paper.y && r[i].x + r[i].w <= g.paper.x + g.paper.w && r[i].y + r[i].h <= g.paper.y + g.paper.h);
        for (int d = 0; d < g.ndeco; ++d) {
            const le_rect_t q = g.deco[d];
            assert(q.x >= cv.x && q.y >= cv.y && q.x + q.w <= cv.w && q.y + q.h <= cv.h && q.w > 0 && q.h > 0);
            for (int i = 1; i < 4; ++i) assert(!le_rect_hit(r[i], q));          /* text never meets decoration */
        }
        assert(!le_rect_hit(g.head, g.body) && !le_rect_hit(g.body, g.foot) && !le_rect_hit(g.head, g.foot));
        assert(g.body.w >= 400 && g.body.h >= 500);
        if (f < 0 || f >= LE_NOTE_FRAMES) { le_note_geom_t z; le_note_geom(0, &z); assert(!memcmp(&z, &g, sizeof g)); }
    }
    le_note_geom_t a, b;                                  /* frames really differ */
    for (int i = 0; i < LE_NOTE_FRAMES; ++i) for (int j = i + 1; j < LE_NOTE_FRAMES; ++j) {
        le_note_geom(i, &a); le_note_geom(j, &b); assert(memcmp(&a, &b, sizeof a));
    }
    assert(le_rect_hit((le_rect_t){0, 0, 10, 10}, (le_rect_t){9, 9, 5, 5}) && !le_rect_hit((le_rect_t){0, 0, 10, 10}, (le_rect_t){10, 0, 5, 5}));
}

static void bits(const char *s, char *out) {
    uint8_t m[LE_C128_MAX_MODULES]; int n = le_c128_encode(s, m, sizeof m);
    assert(n == ((int)strlen(s) + 2) * 11 + 13);
    for (int i = 0; i < n; ++i) out[i] = m[i] ? '1' : '0';
    out[n] = 0;
}
static void test_c128(void) {
    int seen = 0;
    for (int v = 0; v <= 106; ++v) {                      /* table sanity */
        const char *p = le_c128_pattern(v);
        int sum = 0, bar = 0, n = (int)strlen(p);
        assert(n == (v == 106 ? 7 : 6));
        for (int i = 0; i < n; ++i) { assert(p[i] >= '1' && p[i] <= '4'); sum += p[i] - '0'; if (!(i & 1)) bar += p[i] - '0'; }
        assert(sum == (v == 106 ? 13 : 11) && bar % 2 == 0);
        for (int w = 0; w < v; ++w) assert(strcmp(p, le_c128_pattern(w)));
        ++seen;
    }
    assert(seen == 107 && !le_c128_pattern(-1)[0] && !le_c128_pattern(107)[0]);
    assert(le_c128_checksum("PJJ123C") == 55);            /* Wikipedia: 54 with start A (103); start B is 104 */
    assert(le_c128_checksum("A") == (104 + 33) % 103);
    char b[400];
    /* vectors from CoreImage CICode128BarcodeGenerator (independent encoder) */
    bits("A", b); assert(!strcmp(b, "1101001000010100011000100010110001100011101011"));
    bits("Hello", b); assert(!strcmp(b, "110100100001100010100010110010000110010100001100101000010001111010110010100001100011101011"));
    bits("ID-0042", b); assert(!strcmp(b, "1101001000011000100010101100010001001101110010011101100100111011001100100111011001110010111001101001100011101011"));
    bits("abc XYZ~", b); assert(!strcmp(b, "110100100001001011000010010000110100001011001101100110011100010110111011010001110110001010001011110100111011001100011101011"));
    /* every symbol starts with a bar and ends the stop with 2 bars */
    assert(b[0] == '1' && b[strlen(b) - 1] == '1' && b[strlen(b) - 2] == '1');
    /* longest ID */
    bits("12345678901234567890", b); assert(strlen(b) == 22 * 11 + 13);
    uint8_t m[LE_C128_MAX_MODULES];
    assert(le_c128_encode("", m, sizeof m) == 0 && le_c128_encode(NULL, m, sizeof m) == 0);
    assert(le_c128_encode("123456789012345678901", m, sizeof m) == 0);                   /* 21 chars */
    assert(le_c128_encode("Nguy\xE1\xBB\x85n", m, sizeof m) == 0 && le_c128_encode("a\tb", m, sizeof m) == 0 && le_c128_encode("a\x7f", m, sizeof m) == 0);
    assert(le_c128_encode(" ", m, sizeof m) > 0 && le_c128_encode("~", m, sizeof m) > 0); /* 32 and 126 */
    assert(le_c128_encode("Hello", m, 89) == 0 && le_c128_encode("Hello", m, 90) == 90);
    assert(!le_c128_valid("") && !le_c128_valid("\x80") && le_c128_valid("AB 12"));
}

static void test_avatar(void) {
    static uint8_t sq[LE_AV * LE_AV], pk[LE_AV_BYTES], pk2[LE_AV_BYTES], file[LE_AV_FILE + 8];
    static int work[2 * (LE_AV + 2)];
    /* 300x200 landscape: left 50 and right 50 columns black are cropped away, the middle 200x200 is white */
    uint8_t *w = malloc(300 * 200);
    for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x) w[y * 300 + x] = x < 50 || x >= 250 ? 0 : 255;
    assert(le_avatar_scale(w, 300, 200, sq));
    for (int i = 0; i < LE_AV * LE_AV; ++i) assert(sq[i] == 255);
    /* portrait 200x300: crop keeps the middle rows; top rows (y < 50) differ and are dropped */
    uint8_t *t = malloc(200 * 300);
    for (int y = 0; y < 300; ++y) for (int x = 0; x < 200; ++x) t[y * 200 + x] = y < 50 ? 0 : 128;
    assert(le_avatar_scale(t, 200, 300, sq));
    for (int i = 0; i < LE_AV * LE_AV; ++i) assert(sq[i] == 128);
    /* left half black, right half white (400x400): box scaling keeps the edge in the middle */
    uint8_t *h = malloc(400 * 400);
    for (int y = 0; y < 400; ++y) for (int x = 0; x < 400; ++x) h[y * 400 + x] = x < 200 ? 0 : 255;
    assert(le_avatar_scale(h, 400, 400, sq));
    assert(sq[5 * LE_AV + 10] == 0 && sq[5 * LE_AV + LE_AV - 10] == 255);
    free(w); free(t); free(h);
    uint8_t one = 77; assert(le_avatar_scale(&one, 1, 1, sq) && sq[0] == 77 && sq[LE_AV * LE_AV - 1] == 77);   /* 1x1 source */
    assert(!le_avatar_scale(NULL, 10, 10, sq) && !le_avatar_scale(&one, 0, 1, sq) && !le_avatar_scale(&one, 1, 5000, sq));
    /* dither: flat black/white exact, mid grey averages out */
    memset(sq, 0, sizeof sq); le_avatar_dither(sq, pk, work);
    for (int y = 0; y < LE_AV; ++y) for (int x = 0; x < LE_AV; ++x) assert(le_avatar_px(pk, x, y) == 0);
    memset(sq, 255, sizeof sq); le_avatar_dither(sq, pk, work);
    for (int y = 0; y < LE_AV; ++y) for (int x = 0; x < LE_AV; ++x) assert(le_avatar_px(pk, x, y) == 3);
    memset(sq, 128, sizeof sq); le_avatar_dither(sq, pk, work);
    long sum = 0; int lv[4] = {0, 0, 0, 0};
    for (int y = 0; y < LE_AV; ++y) for (int x = 0; x < LE_AV; ++x) { int l = le_avatar_px(pk, x, y); assert(l >= 0 && l <= 3); ++lv[l]; sum += le_avatar_gray(l); }
    assert(sum / (LE_AV * LE_AV) >= 125 && sum / (LE_AV * LE_AV) <= 131);              /* error diffusion keeps the mean */
    assert(lv[1] > 0 && lv[2] > 0 && lv[0] == 0 && lv[3] == 0);                       /* only the two neighbouring greys */
    assert(le_avatar_gray(0) == 0 && le_avatar_gray(1) == 85 && le_avatar_gray(2) == 170 && le_avatar_gray(3) == 255);
    /* a ramp stays monotonic in mean level per column band */
    for (int y = 0; y < LE_AV; ++y) for (int x = 0; x < LE_AV; ++x) sq[y * LE_AV + x] = (uint8_t)(x * 255 / (LE_AV - 1));
    le_avatar_dither(sq, pk, work);
    long left = 0, right = 0;
    for (int y = 0; y < LE_AV; ++y) for (int x = 0; x < 48; ++x) { left += le_avatar_px(pk, x, y); right += le_avatar_px(pk, LE_AV - 1 - x, y); }
    assert(left < right / 2);
    /* file image */
    assert(le_avatar_encode(pk, file, LE_AV_FILE - 1) == 0);
    assert(le_avatar_encode(pk, file, sizeof file) == LE_AV_FILE);
    memset(pk2, 0x55, sizeof pk2); assert(le_avatar_decode(file, LE_AV_FILE, pk2) && !memcmp(pk, pk2, LE_AV_BYTES));
    memset(pk2, 0x55, sizeof pk2);
    assert(!le_avatar_decode(file, LE_AV_FILE - 1, pk2) && !le_avatar_decode(file, LE_AV_FILE + 1, pk2) && !le_avatar_decode(file, 0, pk2));
    for (size_t i = 0; i < LE_AV_FILE; i += 331) { uint8_t c[LE_AV_FILE]; memcpy(c, file, sizeof c); c[i] ^= 0x10; assert(!le_avatar_decode(c, sizeof c, pk2)); }
    for (size_t i = 0; i < LE_AV_BYTES; ++i) assert(pk2[i] == 0x55);                  /* refusals leave the output alone */
}

static uint32_t fnv(const uint8_t *b, size_t n) { uint32_t h = 2166136261u; while (n--) h = (h ^ *b++) * 16777619u; return h; }
static void test_blob(void) {
    lock_plate_t p, q; lp_defaults(&p);
    strcpy(p.name, "Nguyễn Văn A"); strcpy(p.phone, "0900000000"); strcpy(p.custom, "Quay lại sau");
    p.frame = 2; p.orient = 1; p.card_back = 1; p.text_sel = 3;
    /* a version 1 blob as wave 11 wrote it: body = the same struct without idnum, zero padding bytes, FNV trailer */
    const size_t v1_body = sizeof(lock_plate_t) - LP_ID_BUF;
    assert(v1_body == 592);                                                           /* the wave 11 struct size */
    uint8_t v1[5 + 592 + 4]; uint32_t magic = 0x4C504C31;
    memcpy(v1, &magic, 4); v1[4] = 1; memcpy(v1 + 5, &p, v1_body);
    uint32_t c = fnv(v1, 5 + v1_body); memcpy(v1 + 5 + v1_body, &c, 4);
    lp_defaults(&q); q.note_frame = 3; q.avatar_rev = 9;
    assert(lp_decode(&q, v1, sizeof v1));
    assert(!strcmp(q.name, "Nguyễn Văn A") && !strcmp(q.phone, "0900000000") && !strcmp(q.custom, "Quay lại sau"));
    assert(q.frame == 2 && q.orient == 1 && q.card_back == 1 && q.text_sel == 3);
    assert(q.note_frame == 0 && q.avatar_rev == 0 && q.idnum[0] == 0);              /* new fields default */
    { uint8_t bad[sizeof v1]; memcpy(bad, v1, sizeof v1); bad[100] ^= 1; lock_plate_t r = p; r.frame = 1; assert(!lp_decode(&r, bad, sizeof bad) && r.frame == 1); }
    { uint8_t bad[sizeof v1]; memcpy(bad, v1, sizeof v1); bad[4] = 2; assert(!lp_decode(&q, bad, sizeof bad)); }   /* v1 size, v2 version */
    /* the migrated settings re-encode as v2 and read back the same */
    uint8_t b[sizeof(lock_plate_t) + 16]; size_t n = lp_encode(&q, b, sizeof b);
    assert(n == 5 + sizeof(lock_plate_t) + 4 && b[4] == 2 && n > sizeof v1);
    lock_plate_t r; lp_defaults(&r); assert(lp_decode(&r, b, n) && !memcmp(&q, &r, sizeof q));
    /* v2 with the new fields */
    q.note_frame = 2; q.avatar_rev = 7; strcpy(q.idnum, "ID-0042");
    n = lp_encode(&q, b, sizeof b); lp_defaults(&r);
    assert(lp_decode(&r, b, n) && r.note_frame == 2 && r.avatar_rev == 7 && !strcmp(r.idnum, "ID-0042"));
    { uint8_t bad[sizeof b]; memcpy(bad, b, n); bad[4] = 1; assert(!lp_decode(&r, bad, n)); bad[4] = 3; assert(!lp_decode(&r, bad, n)); }
    { lock_plate_t d = q; d.note_frame = 4; n = lp_encode(&d, b, sizeof b); assert(!lp_decode(&r, b, n)); }
    { lock_plate_t d = q; strcpy(d.idnum, "caf\xC3\xA9"); n = lp_encode(&d, b, sizeof b); assert(!lp_decode(&r, b, n)); }   /* dirty ID refused */
    /* sanitize */
    lock_plate_t d = q; d.note_frame = 200; d.reserved = 9; memset(d.idnum, 'x', sizeof d.idnum);
    lp_sanitize(&d); assert(d.note_frame == 0 && d.reserved == 0 && strlen(d.idnum) == LP_ID_CHARS);
    strcpy(d.idnum, "Số 12\tAB\n34 \xFF" "z"); lp_sanitize(&d);
    assert(!strcmp(d.idnum, "S 12AB34 z"));                                           /* only printable ASCII survives */
    memset(d.idnum, 0, sizeof d.idnum); lp_sanitize(&d); assert(!d.idnum[0]);
    d = q; memset(d.idnum, 'k', sizeof d.idnum);                                       /* no NUL at all */
    lp_sanitize(&d); assert(strlen(d.idnum) == LP_ID_CHARS);
}

int main(void) { test_geom(); test_c128(); test_avatar(); test_blob(); puts("ok"); return 0; }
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
                        str(src), str(N / 'lock_extra.c'), str(N / 'lock_plate.c'), str(N / 'notes_text.c'), str(qr), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: lock extra (note frame geometry, Code 128 B vs CoreImage vectors, avatar crop/scale/dither/file, lock_plate blob v1->v2)')

if __name__ == '__main__':
    run()
