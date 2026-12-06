#!/usr/bin/env python3
"""vi profile wave 2 host test: NFC composer (vi_nfc.h) + its use in html_text.c / book_txt.c (profile only), the
Vietnamese embedded font coverage, and vi.json against en.json."""
import json, re, subprocess, struct, tempfile, unicodedata
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
LOCALES = ROOT / 'components/kiiko_locale/locales'

# --- the 134 accented/special Vietnamese letters: 12 vowels x 6 tones minus 6 plain ASCII, plus d-stroke, x2 cases
VOWELS = 'aăâeêioôơuưy'
TONES = ['', '̀', '̉', '̃', '́', '̣']
def vi_letters():
    out = []
    for v in VOWELS:
        for t in TONES:
            s = unicodedata.normalize('NFC', v + t)
            if len(s) == 1 and not (ord(s) < 0x80):
                out += [s, s.upper()]
    out += ['đ', 'Đ']
    return out
LETTERS = vi_letters()
assert len(LETTERS) == 134, len(LETTERS)

def cps(s):
    return ','.join(str(ord(c)) for c in s) or '0'

# --- 1. composer unit test (C, ASan/UBSan) ---
CASES = []  # (nfd cps, expected utf8 bytes as python bytes)
for ch in LETTERS:
    CASES.append((unicodedata.normalize('NFD', ch), ch))
for word in ['Tiếng Việt', 'Nguyễn Thị Thu Hà', 'Trường Đại học Bách khoa', 'ĐƯỢC ĐỌC ƯỚC MƠ', 'Hello, world 123 ñ é ü', '中文，不变']:
    nfc = unicodedata.normalize('NFC', word)
    CASES.append((unicodedata.normalize("NFD", word), nfc))
# second mark in either order: e+U+0302+U+0301 and e+U+0301+U+0302 both give ế; same for every two-mark letter
for ch in LETTERS:
    nfd = unicodedata.normalize('NFD', ch)
    if len(nfd) == 3:
        CASES.append((nfd[0] + nfd[2] + nfd[1], ch))
        CASES.append((unicodedata.normalize('NFC', nfd[0] + nfd[1]) + nfd[2], ch))
CASES.append(('e\u0301\u0302', 'ế'))
CASES.append(('e\u0302\u0301', 'ế'))
# NFD pass-through for text that is already NFC
CASES.append(('Tiếng Việt, đã là NFC', 'Tiếng Việt, đã là NFC'))

def c_array(b):
    return '{' + ','.join(str(x) for x in b) + ',0}'

unit = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vi_nfc.h"
/* Feed a UTF-8 string the way the book code does: copy every code point, merging combining marks into the last one. */
static size_t feed(const unsigned char *in, size_t n, unsigned char *out) {
    size_t used = 0;
    for (size_t i = 0; i < n;) {
        uint32_t cp; size_t k;
        unsigned char c = in[i];
        if (c < 0x80) { cp = c; k = 1; }
        else if (c < 0xe0) { cp = ((c & 0x1f) << 6) | (in[i + 1] & 63); k = 2; }
        else if (c < 0xf0) { cp = ((c & 0x0f) << 12) | ((in[i + 1] & 63) << 6) | (in[i + 2] & 63); k = 3; }
        else { cp = ((c & 7) << 18) | ((in[i + 1] & 63) << 12) | ((in[i + 2] & 63) << 6) | (in[i + 3] & 63); k = 4; }
        if (cp >= 0x300 && cp <= 0x36f) { size_t m = vi_nfc_merge(out, used, cp); if (m) { used = m; i += k; continue; } }
        memcpy(out + used, in + i, k); used += k; i += k;
    }
    return used;
}
static const unsigned char *const nfd[] = {%NFD%};
static const unsigned char *const want[] = {%WANT%};
int main(void) {
    for (size_t t = 0; t < sizeof(nfd) / sizeof(nfd[0]); ++t) {
        unsigned char buf[1024 + 8] = {0};
        size_t n = feed(nfd[t], strlen((const char *)nfd[t]), buf);
        if (!(n == strlen((const char *)want[t]) && !memcmp(buf, want[t], n))) { fprintf(stderr, "case %zu: nfd=%s got=%s want=%s\n", t, nfd[t], buf, want[t]); return 1; }
    }
    /* invalid / odd buffers never read out of bounds and are never merged */
    unsigned char junk[16] = {0x80, 0x80, 0x80, 0x80};
    assert(vi_nfc_merge(junk, 4, 0x301) == 0);          /* only continuation bytes */
    unsigned char trunc[8] = {0xe1, 0xba};
    assert(vi_nfc_merge(trunc, 2, 0x301) == 0);         /* truncated 3-byte sequence */
    unsigned char over[8] = {0xc0, 0x80};
    assert(vi_nfc_merge(over, 2, 0x301) == 0);          /* overlong NUL */
    unsigned char four[8] = {0xf0, 0x9f, 0x98, 0x80};
    assert(vi_nfc_merge(four, 4, 0x301) == 0);          /* non-BMP base */
    unsigned char a[8] = {'a'};
    assert(vi_nfc_merge(a, 0, 0x301) == 0);             /* empty buffer */
    assert(vi_nfc_merge(a, 1, 0x2fe) == 0 && vi_nfc_merge(a, 1, 0x370) == 0);  /* not in the mark range */
    assert(vi_nfc_merge(a, 1, 0x30a) != 0);             /* a + ring above = U+00E5 */
    unsigned char z[8] = {'z'};
    assert(vi_nfc_merge(z, 1, 0x323) != 0 && vi_nfc_merge(z, 1, 0x306) == 0); /* z + dot below exists, z + breve does not */
    puts("PASS composer");
    return 0;
}
'''
want_c = ','.join('(const unsigned char *)"' + ''.join('\\x%02x' % x for x in w.encode()) + '"' for _, w in CASES)
nfd_c = ','.join('(const unsigned char *)"' + ''.join('\\x%02x' % x for x in a.encode()) + '"' for a, _ in CASES)
unit = unit.replace('%NFD%', nfd_c).replace('%WANT%', want_c)

with tempfile.TemporaryDirectory(prefix='vi-nfc-') as d:
    d = Path(d)
    (d / 'unit.c').write_text(unit)
    common = ['cc', '-std=c11', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined']
    subprocess.run(common + ['-I' + str(ROOT / 'main/book'), str(d / 'unit.c'), '-o', str(d / 'unit')], check=True)
    subprocess.run([str(d / 'unit')], check=True)

    # --- 2. html_text.c: NFD in HTML becomes NFC with the profile, stays NFD without it
    html_test = r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "html_text.h"
int html_test_fail_after = -1;
int main(void) {
    const char *html = "<p>Ti\x65\xcc\x82\xcc\x81ng Vi\x65\xcc\xa3\xcc\x82t \xc4\x90\x6f\xcc\x9b\xcc\x81 <b>a</b>\xcc\x81 e&#769;</p><p>\xcc\x81x</p>";
    html_text_t out = {0};
    assert(html_to_blocks(html, strlen(html), &out) == ESP_OK);
#ifdef KIIKO_VI_PROFILE
    /* "e"+U+0302+U+0301 -> ế, "e"+U+0323+U+0302 -> ệ, o+U+031B+U+0301 -> ớ; a mark at a block start stays; one right after an inline tag still merges */
    const char *want = "Tiếng Việt Đớ á é\n\xcc\x81x";
#else
    const char *want = "Ti\x65\xcc\x82\xcc\x81ng Vi\x65\xcc\xa3\xcc\x82t \xc4\x90\x6f\xcc\x9b\xcc\x81 a\xcc\x81 e\xcc\x81\n\xcc\x81x";
#endif
    if (strcmp(out.utf8, want)) { fprintf(stderr, "got: %s\n", out.utf8); return 1; }
    html_text_free(&out);
    puts("PASS html");
    return 0;
}
'''
    (d / 'html.c').write_text(html_test)
    for define in ([], ['-DKIIKO_VI_PROFILE=1']):
        subprocess.run(common + define + ['-I' + str(ROOT / 'tools/html_text_stubs'), '-I' + str(ROOT / 'main/book'),
                                          str(d / 'html.c'), str(ROOT / 'main/book/html_text.c'), '-o', str(d / 'html')], check=True)
        subprocess.run([str(d / 'html')], check=True)

    # --- 3. book_txt.c: UTF-8 TXT chapter text
    (d / 'esp_heap_caps.h').write_text('#include <stddef.h>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\nvoid *heap_caps_malloc(size_t,int);\n')
    txt_test = r'''
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "book_index_cache.h"
void *heap_caps_malloc(size_t bytes,int caps){(void)caps;return malloc(bytes);}
#include "book_txt.c"
bool book_index_cache_prepare(const char *s,const char *t,uint32_t v,char *p,size_t c,book_index_cache_header_t *k){(void)s;(void)t;(void)v;(void)p;(void)c;(void)k;return false;}
bool book_index_cache_prepare_file(const char *s,const char *t,uint32_t v,uint64_t z,int64_t m,char *p,size_t c,book_index_cache_header_t *k){(void)s;(void)t;(void)v;(void)z;(void)m;(void)p;(void)c;(void)k;return false;}
FILE *book_index_cache_open_read(const char *p,const book_index_cache_header_t *k){(void)p;(void)k;return NULL;}
FILE *book_index_cache_open_write(const char *p,const book_index_cache_header_t *k,char *t,size_t c){(void)p;(void)k;(void)t;(void)c;return NULL;}
bool book_index_cache_finish_write(FILE *f,const char *t,const char *p,bool ok){(void)f;(void)t;(void)p;(void)ok;return false;}
int main(int argc,char **argv){
    assert(argc==3);
    book_txt_t b={0};assert(book_txt_open(&b,argv[1])==ESP_OK&&b.count==1);
    char *out=NULL;size_t len=0;assert(book_txt_load(&b,0,&out,&len)==ESP_OK&&out[len]==0);
    FILE *f=fopen(argv[2],"rb");assert(f);char want[256];size_t n=fread(want,1,sizeof(want)-1,f);fclose(f);want[n]=0;
    if(len!=n||memcmp(out,want,n)){fprintf(stderr,"got: %s\n",out);return 1;}
    free(out);book_txt_close(&b);puts("PASS txt");return 0;
}
'''
    (d / 'txt.c').write_text(txt_test)
    src = unicodedata.normalize('NFD', 'Tiếng Việt, Đớ, é ñ. ') + 'x́ ' + '\n'
    (d / 'in.txt').write_bytes(('Chapter\n' + src).encode('utf-8'))
    # expected: the profile composes every pair that exists; "x"+U+0301 has no precomposed form and stays
    comp = unicodedata.normalize('NFC', src.replace('x́', 'X')).replace('X', 'x́')
    (d / 'want_vi.txt').write_bytes(('Chapter\n' + comp).encode('utf-8'))
    (d / 'want_def.txt').write_bytes(('Chapter\n' + src).encode('utf-8'))
    for define, want in (([], 'want_def.txt'), (['-DKIIKO_VI_PROFILE=1'], 'want_vi.txt')):
        subprocess.run(common + define + ['-DKIIKO_BOARD_METALIO47=1', '-I' + str(d), '-I' + str(ROOT / 'main/book'), '-I' + str(ROOT / 'main'),
                                          '-I' + str(ROOT / 'tools/book_epub_stubs'), str(d / 'txt.c'), str(ROOT / 'main/book/gbk.c'), '-o', str(d / 'txt')], check=True)
        subprocess.run([str(d / 'txt'), str(d / 'in.txt'), str(d / want)], check=True)

# --- generated table is up to date
before = (ROOT / 'main/book/vi_nfc_table.inc').read_text()
subprocess.run(['python3', str(ROOT / 'tools/gen_vi_nfc.py')], check=True, stdout=subprocess.DEVNULL)
assert before == (ROOT / 'main/book/vi_nfc_table.inc').read_text(), 'vi_nfc_table.inc is stale: run tools/gen_vi_nfc.py'

# --- 2. Vietnamese font coverage (tiny cmap parser, formats 4 and 12)
def cmap(path):
    data = path.read_bytes()
    n = struct.unpack('>H', data[4:6])[0]
    off = next(struct.unpack('>I', data[12 + 16 * i + 8:12 + 16 * i + 12])[0] for i in range(n) if data[12 + 16 * i:16 + 16 * i] == b'cmap')
    found = set()
    for i in range(struct.unpack('>H', data[off + 2:off + 4])[0]):
        s = off + struct.unpack('>I', data[off + 8 + 8 * i:off + 12 + 8 * i])[0]
        fmt = struct.unpack('>H', data[s:s + 2])[0]
        if fmt == 4:
            sc = struct.unpack('>H', data[s + 6:s + 8])[0] // 2
            ends = struct.unpack('>%dH' % sc, data[s + 14:s + 14 + 2 * sc])
            st = s + 16 + 2 * sc
            starts = struct.unpack('>%dH' % sc, data[st:st + 2 * sc])
            dl = st + 2 * sc
            deltas = struct.unpack('>%dh' % sc, data[dl:dl + 2 * sc])
            ro = dl + 2 * sc
            offs = struct.unpack('>%dH' % sc, data[ro:ro + 2 * sc])
            for j in range(sc):
                for c in range(starts[j], ends[j] + 1):
                    if c == 0xFFFF:
                        continue
                    if offs[j] == 0:
                        g = (c + deltas[j]) & 0xFFFF
                    else:
                        p = ro + 2 * j + offs[j] + 2 * (c - starts[j])
                        g = struct.unpack('>H', data[p:p + 2])[0]
                    if g:
                        found.add(c)
        elif fmt == 12:
            for k in range(struct.unpack('>I', data[s + 12:s + 16])[0]):
                a, b, _ = struct.unpack('>III', data[s + 16 + 12 * k:s + 28 + 12 * k])
                found.update(range(a, b + 1))
    return found

need = set(range(0x20, 0x7F)) | set(range(0xC0, 0x180)) | set(range(0x1EA0, 0x1EFA)) | {0x1A0, 0x1A1, 0x1AF, 0x1B0, 0x111, 0x110, 0x20AB, 0x2026, 0x2014, 0x2019}
need |= {ord(c) for c in LETTERS}  # combining marks are composed before layout, so they need no glyphs
font = ROOT / 'main/assets/vi/builtin.ttf'
have = cmap(font)
missing = sorted(need - have)
assert not missing, 'vi font lacks: ' + ' '.join('U+%04X' % c for c in missing[:20])
assert font.stat().st_size < 250 * 1024, font.stat().st_size
assert (ROOT / 'main/assets/vi/OFL-NotoSans.txt').read_text().count('SIL OPEN FONT LICENSE')

# --- 3. vi.json: same key set as en.json, same printf signature, ASCII-only placeholder safety
PRINTF = re.compile(r"%(?:\d+\$)?[-+#0 ']*(?:\d+|\*(?:\d+\$)?)?(?:\.(?:\d+|\*(?:\d+\$)?))?(?:hh|ll|[hljztL])?[diouxXfFeEgGaAcspn%]")
en = json.loads((LOCALES / 'en.json').read_text())
vi = json.loads((LOCALES / 'vi.json').read_text())
assert set(en) <= set(vi), sorted(set(en) - set(vi))[:5]  # vi also carries keys en.json lacks (wave 3)
for zh, v in vi.items():
    assert PRINTF.findall(zh) == PRINTF.findall(v), (zh, v)
    assert isinstance(v, str) and (v or zh in ('章',)), zh
    assert unicodedata.normalize('NFC', v) == v, zh      # stored precomposed
    if zh.startswith('{') or '"error"' in en.get(zh, v):
        json.loads(v) if v.startswith('{') else None     # JSON replies stay valid JSON
preserved = set(json.loads((LOCALES / 'preserved-content.json').read_text()))
vi_text = ''.join(v for k, v in vi.items() if k not in preserved)
glyphs = {ord(c) for c in vi_text if ord(c) > 0x7e and not (0x4e00 <= ord(c) <= 0x9fff)}
# every non-CJK character of the Vietnamese UI strings is drawable (preserved Chinese font names are excluded above)
assert not (glyphs - have - {0xa0}), 'vi.json uses glyphs missing from the font: ' + ' '.join('U+%04X' % c for c in sorted(glyphs - have)[:20])
inc = (ROOT / 'components/kiiko_locale/ui_locale_catalog_vi.inc').read_text()
assert inc.count('\n    {') == len(set(en) | set(vi)), 'ui_locale_catalog_vi.inc is stale: run python3 tools/gen_ui_locale.py --vi'
print('PASS: NFC composer (134 Vietnamese letters, invalid UTF-8), html/TXT integration (profile only), vi font coverage, vi.json covers en.json keys')
