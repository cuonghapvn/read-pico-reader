#!/usr/bin/env python3
"""vi profile wave 20: dictionary (tools/dict_build.py + main/dict/dict.c) under ASan/UBSan: the Python and C folding agree on
every Latin/Vietnamese code point and a word list, lookup by accent-less / upper-case / NFD / hyphenated queries, exact-accent
entries first, several entries per key (also across a 256-record block edge), synonyms, prefix suggestions, entry text equal
to what the builder wrote, short read buffers, English stems, and refusal of a missing, truncated, bit-flipped or
wrong-version file (a damaged key area must never crash a lookup). Also the StarDict HTML -> plain text conversion."""
import random, struct, subprocess, sys, tempfile, unicodedata
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
D = ROOT / 'main/dict'
sys.path.insert(0, str(ROOT / 'tools'))
import dict_build as db

HTML_NOUN = ('<section class="mw-parser-output" dir="ltr" lang="vi"><h4><span></span>Danh từ</h4><table class="wiktvi-vie-pron">'
             '<tbody><tr><td><span class="IPA">ɲaː</span></td></tr></tbody></table><p><span class="headword-line"><strong>nhà</strong>'
             '</span></p><ol><li>Công trình <a href="bword://x">xây dựng</a> để ở.\n<dl><dd><div class="h-usage-example"><i>Nhà kho bị đổ.'
             '</i></div></dd></dl></li><li>Gia đình.</li></ol><section><h4><span></span>Đồng nghĩa</h4><ul><li>nhà cửa</li></ul>'
             '</section></section>')

EDGE_AT = 253
WORDS = ['nhà', 'nha', 'Nhà ga', 'nhà', 'yêu', 'yếu', 'yeu', 'house', 'Hà Nội', 'ice-cream', 'đi', 'di', 'dì', 'dị', 'Đà Nẵng',
         'ơn', 'on', 'ôn', 'ốc', 'quả', 'Đạt', "don't", 'a', 'Ångström', 'ß', '漢字', 'x y z', 'tiếng Việt', 'TIẾNG VIỆT']


def fixture(out, n_filler=700):
    entries = []
    for i, w in enumerate(WORDS):
        entries.append((w, '#Loại %d\n1. nghĩa của %s\n   › ví dụ %d' % (i, w, i)))
    for i in range(n_filler):                                     # several 256-record blocks of plain keys
        entries.append(('zz%04d' % i, '#Danh từ\n1. đệm %d' % i))
    for i in range(70):                                           # more entries than the 64 a lookup scans
        entries.append(('Dup', '#Danh từ\n1. bản %d' % i))
    syns = [('houses', WORDS.index('house')), ('nhà cửa', 0)]
    keys = sorted(db.fold(w) for w, _t in entries) + sorted(db.fold(w) for w, _n in syns)
    before = sum(1 for k in keys if k < b'edge')                  # a group of 'edge' that straddles the 256-record block edge
    for i in range(EDGE_AT - before):
        entries.append(('c%04d' % i, '#Danh từ\n1. cạnh %d' % i))
    for i in range(6):
        entries.append(('Edge', '#Danh từ\n1. edge %d' % i))
    return db.build_dict(out, entries, syns, {'name': 'Test', 'id': 'test', 'date': '2026-12-09', 'source': 'fixture'}), entries


C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dict.h"


static dict_t *D;
static int find(const char *w, dict_hit_t *h, int max) { int n = dict_find(D, w, h, max); assert(n >= 0); return n; }
static char buf[DICT_ENTRY_MAX + 8];
static const char *text(const dict_hit_t *h) { assert(dict_read(D, h, buf, sizeof buf) > 0); return buf; }
static int has(const char *w, const char *needle, int idx) { dict_hit_t h[80]; int n = find(w, h, 80); if (idx >= n) return 0; return strstr(text(&h[idx]), needle) != NULL; }

static void lookups(void) {
    dict_hit_t h[80];
    int n = find("nhà", h, 10);
    assert(n == 3 && h[0].exact && h[1].exact && !h[2].exact);                       /* nhà, nhà, nha */
    assert(strstr(text(&h[0]), "nhà\n#Loại 0") && strstr(text(&h[2]), "nghĩa của nha"));
    n = find("nha", h, 10); assert(n == 3 && h[0].exact && !h[1].exact && !h[2].exact && has("nha", "của nha", 0));    /* accent-less first */
    assert(find("NHÀ", h, 10) == 3 && h[0].exact);                                    /* upper case */
    assert(find("nha\xCC\x80", h, 10) == 3);                                          /* NFD input: folded the same */
    assert(find("  nhà  ", h, 10) == 3);
    assert(find("Nhà ga", h, 10) == 1 && h[0].exact);
    assert(find("nha ga", h, 10) == 1 && !h[0].exact);
    assert(find("nha-ga", h, 10) == 1 && find("NHA__GA", h, 10) == 1);
    assert(find("ice cream", h, 10) == 1 && find("ICE-CREAM", h, 10) == 1 && find("ice--cream", h, 10) == 1);
    assert(find("Hà Nội", h, 10) == 1 && h[0].exact && find("ha noi", h, 10) == 1 && !h[0].exact);
    n = find("di", h, 10); assert(n == 4 && h[0].exact && has("di", "của di", 0));    /* di, dì, dị, đi share one key; exact first */
    n = find("đi", h, 10); assert(n == 4 && h[0].exact && has("đi", "của đi", 0));
    assert(find("yêu", h, 10) == 3 && h[0].exact && find("yếu", h, 10) == 3 && has("yếu", "của yếu", 0));
    assert(find("don\xE2\x80\x99t", h, 10) == 1);                                      /* curly apostrophe */
    assert(find("TIẾNG VIỆT", h, 10) == 2);
    assert(find("漢字", h, 10) == 1 && find("zzzz", h, 10) == 0 && find("", h, 10) == 0 && find("---", h, 10) == 0);
    assert(find("houses", h, 10) == 1 && strstr(text(&h[0]), "house"));              /* synonym -> the same entry */
    assert(find("nhà cửa", h, 10) == 1);
    n = find("dup", h, 80); assert(n == 64);                                          /* a lookup scans at most 64 entries of a key */
    n = find("dup", h, 3); assert(n == 3);
    n = find("edge", h, 10); assert(n == 6);                                          /* a key spread over two blocks */
    for (int i = 0; i < 6; ++i) { char k[16]; snprintf(k, sizeof k, "edge %d", i); assert(has("edge", k, i)); }
    n = find("zz0255", h, 5); assert(n == 1 && has("zz0255", "đệm 255", 0));          /* last key of block 1 area */
    n = find("zz0256", h, 5); assert(n == 1 && has("zz0256", "đệm 256", 0));
    for (int i = 0; i < 700; i += 7) { char k[16]; snprintf(k, sizeof k, "zz%04d", i); assert(find(k, h, 3) == 1); }
    assert(find("zz0700", h, 3) == 0 && find("zy", h, 3) == 0 && find("~", h, 3) == 0);   /* before / after every key */
    assert(find("a", h, 3) == 1 && find("Ångström", h, 3) == 1 && find("angstrom", h, 3) == 1);
}
static void suggest(void) {
    char s[10][DICT_LC_MAX + 1];
    int n = dict_suggest(D, "ha", s, 10);
    assert(n >= 1 && !strcmp(s[0], "hà nội"));
    n = dict_suggest(D, "nh", s, 10); assert(n == 3 && !strcmp(s[0], "nhà") && !strcmp(s[1], "nhà cửa") && !strcmp(s[2], "nhà ga"));   /* sorted by folded key */
    n = dict_suggest(D, "NHÀ", s, 10); assert(n == 3);
    n = dict_suggest(D, "zz00", s, 4); assert(n == 4 && !strcmp(s[0], "zz0000"));
    assert(dict_suggest(D, "q9", s, 5) == 0 && dict_suggest(D, "", s, 5) == 0);
    char (*big)[DICT_LC_MAX + 1] = malloc(800 * (DICT_LC_MAX + 1));                  /* walks across several blocks */
    n = dict_suggest(D, "zz", big, 800); assert(n == 700 && !strcmp(big[0], "zz0000") && !strcmp(big[699], "zz0699"));
    free(big);
}
static void read_short(void) {
    dict_hit_t h[4]; assert(find("yêu", h, 4) >= 1);
    char small[12]; int n = dict_read(D, &h[0], small, sizeof small);
    assert(n > 0 && n < 12 && (int)strlen(small) == n);
    for (int i = 0; i < n; ++i) assert(((unsigned char)small[i] & 0xC0) != 0x80 || i > 0);
    dict_hit_t bad = h[0]; bad.off = 0xFFFFFFF0u; assert(dict_read(D, &bad, buf, sizeof buf) < 0);
    bad = h[0]; bad.len = DICT_ENTRY_MAX + 1; assert(dict_read(D, &bad, buf, sizeof buf) < 0);
    char t[] = "a\r\n\n\n\n b\x01" "c \n"; size_t k = dict_clean(t); assert(!strcmp(t, "a\n\n bc") || !strcmp(t, "a\n\n b c")); (void)k;
}
static void stems(void) {
    char s[8][DICT_FOLD_MAX + 1];
    int n = dict_stems("running", s, 8); int run = 0; for (int i = 0; i < n; ++i) run += !strcmp(s[i], "run"); assert(run == 1);
    n = dict_stems("tried", s, 8); run = 0; for (int i = 0; i < n; ++i) run += !strcmp(s[i], "try"); assert(run == 1);
    n = dict_stems("houses", s, 8); run = 0; for (int i = 0; i < n; ++i) run += !strcmp(s[i], "house"); assert(run == 1);
    n = dict_stems("boxes", s, 8); run = 0; for (int i = 0; i < n; ++i) run += !strcmp(s[i], "box"); assert(run == 1);
    n = dict_stems("making", s, 8); run = 0; for (int i = 0; i < n; ++i) run += !strcmp(s[i], "make"); assert(run == 1);
    assert(dict_stems("glass", s, 8) == 0 && dict_stems("nhà", s, 8) == 0 && dict_stems("is", s, 8) == 0);
}
static void words(void) {
    assert(dict_word_len("nhà cửa", 10) == 4 && dict_word_len("Việt,", 7) == 6 && dict_word_len(",a", 2) == 0 && dict_word_len("123", 3) == 0);
    assert(dict_word_len("don't go", 8) == 5 && dict_word_len("don'", 4) == 3 && dict_word_len("'a", 2) == 0 && dict_word_len("a''b", 4) == 1);
    assert(dict_word_len("\xE2\x80\x9C" "abc", 6) == 0 && dict_word_len("abc\xE2\x80\x9D", 6) == 3 && dict_word_len("ab\xEF\xBF\xBC", 5) == 2);
    assert(dict_word_len("ab\xE1\xBB", 4) == 2 && dict_word_len("", 0) == 0 && dict_word_len("abc", 2) == 2);   /* cut sequence, short length */
}
static void fold_file(const char *in, const char *out) {                    /* one word per line: print fold|lower */
    FILE *f = fopen(in, "rb"), *o = fopen(out, "wb"); assert(f && o);
    char line[512];
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line); if (n && line[n - 1] == '\n') line[--n] = 0;
        char a[DICT_FOLD_MAX + 1], b[DICT_LC_MAX + 1];
        dict_fold(line, a, sizeof a); dict_lower(line, b, sizeof b);
        fprintf(o, "%s\x01%s\n", a, b);
    }
    fclose(f); fclose(o);
}
static void damaged(const char *dir, int expect) {
    dict_t *d = NULL; dict_err_t e = dict_open(dir, &d);
    if (expect == 1) assert(e == DICT_ERR_MISSING);
    else if (expect == 2) assert(e == DICT_ERR_CORRUPT);       /* 3 = bit flips deep in the file: refused or opened, never a crash */
    if (e == DICT_OK) {                                                      /* an open that passes must still survive any lookup */
        dict_hit_t h[8]; char s[4][DICT_LC_MAX + 1], b[DICT_ENTRY_MAX + 8];
        const char *w[] = {"nhà", "zz0100", "dup", "a", "zzzz", "house"};
        for (int i = 0; i < 6; ++i) { int n = dict_find(d, w[i], h, 8); for (int j = 0; j < n; ++j) (void)dict_read(d, &h[j], b, sizeof b); (void)dict_suggest(d, w[i], s, 4); }
        dict_close(d);
    } else assert(!d);
}
int main(int argc, char **argv) {
    (void)argc;
    const char *mode = argv[1];
    if (!strcmp(mode, "fold")) { fold_file(argv[2], argv[3]); puts("ok"); return 0; }
    if (!strcmp(mode, "damaged")) { damaged(argv[2], atoi(argv[3])); puts("ok"); return 0; }
    assert(dict_open(argv[2], &D) == DICT_OK);
    assert(dict_count(D) == (uint32_t)atoi(argv[3]));
    lookups(); suggest(); read_short(); stems(); words();
    dict_close(D);
    puts("ok");
    return 0;
}
'''


def sh(*a, **k):
    return subprocess.run(list(map(str, a)), capture_output=True, text=True, timeout=300, **k)


def test_html():
    t = db.html_to_text(HTML_NOUN, 'nhà')
    assert t == '#Danh từ\n1. Công trình xây dựng để ở.\n   › Nhà kho bị đổ.\n2. Gia đình.', repr(t)
    assert 'ɲaː' not in t and 'Đồng nghĩa' not in t and 'nhà cửa' not in t
    big = '<section><h4>Danh từ</h4><ol>' + ''.join('<li>%s</li>' % ('nghĩa dài ' * 30) for _ in range(40)) + '</ol></section>'
    t = db.html_to_text(big, 'x')
    assert len(t.encode()) <= db.ENTRY_MAX and t.endswith('…')
    t = db.html_to_text('<section><h4>Danh từ</h4><p><b>run</b> <span class="IPA">/ˈrən/<span class="IPA-tone">1</span></span> (x)</p><ol><li>Chạy.</li></ol></section>', 'zzz')
    assert t == '#Danh từ\nrun (x)\n1. Chạy.', repr(t)                       # IPA dropped
    assert db.html_to_text('<section><h4>Động từ</h4><p><b>chạy</b></p></section>', 'chạy') == '#Động từ'


def test_fold_py():
    f = lambda s: db.fold(s).decode()
    assert f('Hà Nội') == 'ha noi' and f('ĐẠT') == 'dat' and f('tiếng  Việt') == 'tieng viet' and f('ice-cream') == 'ice cream'
    assert f('  -a_ b– ') == 'a b' and f('Ơn') == 'on' and f('don’t') == "don't" and f('ế') == 'e' and f('漢字') == '漢字'
    assert len(db.fold('x' * 80)) == db.FOLD_MAX and db.fold('ế' * 40).decode() == 'e' * 31
    assert db.lower_nfc('  Hà   NỘI ').decode() == 'hà nội' and len(db.lower_nfc('ế' * 60)) <= db.LC_MAX


def lower_ok(c):
    """Code points whose lower case dict.c knows (the rest is not folded for ranking; the key match does not use it)."""
    return (c < 0x180 and c != 0x130 and not 0x300 <= c <= 0x36F) or 0x1EA0 <= c <= 0x1EF9 or c in (0x1A0, 0x1A1, 0x1AF, 0x1B0)


def run():
    test_html()
    test_fold_py()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        st, entries = fixture(tmp / 'dict')
        assert st['records'] == len(entries) + 2, st
        src = tmp / 't.c'; src.write_text(C)
        r = sh('cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
               '-g', '-I' + str(D), str(src), str(D / 'dict.c'), '-o', str(tmp / 't'))
        assert r.returncode == 0, r.stderr[-3000:]
        r = sh(tmp / 't', 'run', tmp / 'dict', st['records'], cwd=tmp)
        assert r.returncode == 0 and r.stdout.strip() == 'ok', r.stdout[-1500:] + r.stderr[-3000:]

        # builder text == what C reads (checked through the file layout)
        dat = (tmp / 'dict/dict.dat').read_bytes()
        assert dat.startswith('nhà\n#Loại 0'.encode()) and len(dat) == struct.unpack('<I', (tmp / 'dict/dict.idx').read_bytes()[36:40])[0]
        info = (tmp / 'dict/info.txt').read_text()
        assert 'entries=%d' % len(entries) in info and 'CC BY-SA 4.0' in (tmp / 'dict/ATTRIBUTION.txt').read_text()

        # folding: Python and C agree on every Latin / Vietnamese code point and the word list
        words = list(WORDS) + ['  Hà   Nội ', 'TIẾNG-VIỆT_x', 'a\tb', 'ế', 'Ơn Ưu', 'ǆ', 'ﬁ', 'İstanbul', 'x' * 80, 'ế' * 40]
        for c in list(range(0x20, 0x250)) + list(range(0x1E00, 0x1F00)) + [0x2018, 0x2019, 0x2013, 0x300, 0x301, 0x110, 0x111, 0x4E2D]:
            if c not in (0x7F,) and not (0x80 <= c < 0xA0) and not (0xD800 <= c < 0xE000):
                words += [chr(c), 'a' + chr(c) + 'b', 'x' + chr(c)]
        words = [w for w in words if '\n' not in w and '\r' not in w]
        (tmp / 'words.txt').write_text('\n'.join(words) + '\n', encoding='utf-8')
        r = sh(tmp / 't', 'fold', tmp / 'words.txt', tmp / 'folded.txt', cwd=tmp)
        assert r.returncode == 0, r.stderr[-2000:]
        got = (tmp / 'folded.txt').read_text(encoding='utf-8').split('\n')[:-1]
        assert len(got) == len(words)
        for w, g in zip(words, got):
            gf, gl = g.split("\x01", 1)
            assert gf == db.fold(w).decode('utf-8', 'replace'), ('fold', hex(ord(w[0])), w, gf, db.fold(w))
            if len(w) <= 3 and all(lower_ok(ord(ch)) for ch in w):
                assert gl == db.lower_nfc(w).decode(), ('lower', hex(ord(w[0])), gl, db.lower_nfc(w))

        # damaged files: refused, or at least never a crash
        good = (tmp / 'dict/dict.idx').read_bytes()
        gdat = (tmp / 'dict/dict.dat').read_bytes()
        def variant(name, idx=None, dat=None):
            d = tmp / name; d.mkdir()
            (d / 'dict.idx').write_bytes(idx if idx is not None else good)
            (d / 'dict.dat').write_bytes(dat if dat is not None else gdat)
            return d
        cases = [('bad_magic', b'XXXX' + good[4:], None, 2), ('trunc_idx', good[:len(good) - 7], None, 2), ('trunc_hdr', good[:20], None, 2),
                 ('short_dat', None, gdat[:-1], 2), ('long_dat', None, gdat + b'x', 2),
                 ('ver2', good[:4] + b'\x02\x00' + good[6:], None, 2), ('step', good[:32] + struct.pack('<I', 128) + good[36:], None, 2)]
        for name, idx, dat, want in cases:
            r = sh(tmp / 't', 'damaged', variant(name, idx, dat), want, cwd=tmp)
            assert r.returncode == 0 and r.stdout.strip() == 'ok', (name, r.stdout[-300:], r.stderr[-1500:])
        r = sh(tmp / 't', 'damaged', tmp / 'nothing', 1, cwd=tmp)
        assert r.returncode == 0, r.stderr[-1500:]
        rnd = random.Random(7)
        for i in range(60):                                          # flip bytes in the records and key area only
            b = bytearray(good)
            for _ in range(1 + i % 5):
                b[rnd.randrange(40, len(b))] ^= 1 << rnd.randrange(8)
            r = sh(tmp / 't', 'damaged', variant('flip%d' % i, bytes(b)), 3, cwd=tmp)
            assert r.returncode == 0 and r.stdout.strip() == 'ok', ('flip', i, r.stdout[-300:], r.stderr[-2500:])
    print('PASS: dictionary builder + core (HTML to text, folding Python = C over all Latin code points, lookups by accent-less/upper/NFD/hyphen, exact accent first, many entries per key and across a block edge, synonyms, suggestions, short buffers, stems, damaged files refused without a crash)')


if __name__ == '__main__':
    run()
