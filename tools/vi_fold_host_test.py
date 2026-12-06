#!/usr/bin/env python3
"""vi profile wave 3: accent-insensitive search (read_pico_search.c, KIIKO_VI_PROFILE) under ASan/UBSan: every
Vietnamese letter, NFC and NFD, both on the name and on the query, d-stroke, case, bounds, default build untouched."""
import importlib.util, subprocess, tempfile, unicodedata
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('gen_vi_fold', ROOT / 'tools/gen_vi_fold.py')
gen = importlib.util.module_from_spec(spec); spec.loader.exec_module(gen)
assert (ROOT / 'components/read_pico_search/vi_fold_table.inc').read_text() == gen.text(), 'vi_fold_table.inc is stale: run tools/gen_vi_fold.py'

VOWELS = 'aăâeêioôơuưy'
TONES = ['', '̀', '̉', '̃', '́', '̣']
letters = []
for v in VOWELS:
    for t in TONES:
        letters += [unicodedata.normalize('NFC', v + t), unicodedata.normalize('NFC', v.upper() + t)]
letters += ['đ', 'Đ']
def base(ch):
    return 'd' if ch in 'đĐ' else unicodedata.normalize('NFD', ch)[0]
CASES = []   # (name, query, expected)
for ch in letters:
    b = base(ch)
    for form in ('NFC', 'NFD'):
        name = unicodedata.normalize(form, 'x' + ch + 'z.epub')
        for q in (b + 'z', b.upper() + 'Z', unicodedata.normalize(form, ch + 'z'), unicodedata.normalize('NFC', ch) + 'z'):
            CASES.append((name, q, True))
        CASES.append((name, 'q' + b, False)); CASES.append((name, b + 'y', False))
for name, q, ok in [
    ('Tiếng Việt.epub', 'tieng viet', True), ('Tiếng Việt.txt', 'TIENG VIET', True), ('Tieng Viet.txt', 'tiếng việt', True),
    (unicodedata.normalize('NFD', 'Tiếng Việt.txt'), 'tieng viet', True), ('Tiếng Việt.txt', unicodedata.normalize('NFD', 'tiếng việt'), True),
    ('Đường về nhà.txt', 'duong ve', True), ('DUONG.txt', 'đường', True), ('Nguyễn Du.epub', 'nguyen du', True),
    ('Nguyễn Du.epub', 'nguyen dd', False), ('Tiếng Việt.epub', 'epub', False), ('Tiếng Việt.epub', 'tieng  viet', True),
    ('Tiếng Việt.epub', '', True), ('我的书.txt', '我的', True), ('我的书.txt', 'wode', False), ('Café ñandú.txt', 'cafe nandu', True),
    ('Truyen Kieu.epub', 'kieu', True), ('a' * 200 + 'ế.txt', 'e', True), ('́́.txt', 'a', False),
]:
    CASES.append((name, q, ok))

def c_str(s):
    return '"' + ''.join('\\x%02x' % x for x in s.encode()) + '"'
test = r'''
#include "read_pico_search.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char *const names[] = {%NAMES%}, *const queries[] = {%QUERIES%};
static const unsigned char want[] = {%WANT%};
int main(void) {
    for (size_t i = 0; i < sizeof(want); ++i)
        if (read_pico_search_match(names[i], queries[i]) != (bool)want[i]) { fprintf(stderr, "case %zu: name=%s query=%s want=%d\n", i, names[i], queries[i], want[i]); return 1; }
    assert(!read_pico_search_match("\xff\xfe", "a") && !read_pico_search_match("a", "\xe1\xba"));   /* invalid UTF-8 still rejected */
    assert(!read_pico_search_match(NULL, "a") && !read_pico_search_match("a", NULL));
    char longname[300]; memset(longname, 'a', sizeof(longname) - 1); longname[sizeof(longname) - 1] = 0;
    assert(!read_pico_search_match(longname, "a"));                                                /* over the 255-byte bound */
    char longquery[80]; memset(longquery, 'a', sizeof(longquery) - 1); longquery[sizeof(longquery) - 1] = 0;
    assert(!read_pico_search_match("aaa", longquery));                                             /* over the 64-byte bound */
    char edge[256]; memset(edge, 'a', 255); edge[255] = 0;
    assert(read_pico_search_match(edge, "aa"));                                                    /* exactly 255 bytes */
    char accents[256]; for (int i = 0; i < 85; ++i) memcpy(accents + 3 * i, "\xe1\xba\xbf", 3); accents[255] = 0;  /* 85 x e-acute-circumflex */
    assert(read_pico_search_match(accents, "eee"));
    puts("PASS fold");
    return 0;
}
'''
test = (test.replace('%NAMES%', ','.join(c_str(n) for n, _, _ in CASES)).replace('%QUERIES%', ','.join(c_str(q) for _, q, _ in CASES))
        .replace('%WANT%', ','.join('1' if ok else '0' for _, _, ok in CASES)))
with tempfile.TemporaryDirectory(prefix='vi-fold-') as d:
    d = Path(d); (d / 't.c').write_text(test)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-DKIIKO_VI_PROFILE=1', '-DKIIKO_BOARD_METALIO47=1', '-I' + str(ROOT / 'components/read_pico_search/include'),
                    str(d / 't.c'), str(ROOT / 'components/read_pico_search/read_pico_search.c'), '-o', str(d / 't')], check=True)
    subprocess.run([str(d / 't')], check=True)
print('PASS: accent-insensitive search (%d cases, NFC + NFD)' % len(CASES))
