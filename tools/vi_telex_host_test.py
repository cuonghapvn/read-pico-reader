#!/usr/bin/env python3
"""vi profile wave 3: Telex engine (main/ui/vi_telex.c) table tests under ASan/UBSan: every vowel x every tone,
d-stroke, undo, z, upper case, tone placement, non-Vietnamese words, invalid input, plus the generated table."""
import subprocess, tempfile, unicodedata
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent

# the table is generated: keep it fresh
before = (ROOT / 'main/ui/vi_telex_table.inc').read_text()
import importlib.util
spec = importlib.util.spec_from_file_location('gen_vi_telex', ROOT / 'tools/gen_vi_telex.py')
gen = importlib.util.module_from_spec(spec); spec.loader.exec_module(gen)
assert before == gen.text(), 'vi_telex_table.inc is stale: run tools/gen_vi_telex.py'

N = lambda s: unicodedata.normalize('NFC', s)
TONE_KEYS = {'s': '́', 'f': '̀', 'r': '̉', 'x': '̃', 'j': '̣'}
# typed letters -> the vowel they make
VOWELS = {'a': 'a', 'aw': 'ă', 'aa': 'â', 'e': 'e', 'ee': 'ê', 'i': 'i', 'o': 'o', 'oo': 'ô', 'ow': 'ơ', 'u': 'u', 'uw': 'ư', 'y': 'y'}
CASES = []   # (typed keys, expected)
for keys, v in VOWELS.items():
    for tk, mark in TONE_KEYS.items():
        for pre, post in (('', ''), ('t', ''), ('t', 'n'), ('', 'n')):
            # tone typed after the vowel (and after the final consonant)
            CASES.append((pre + keys + post + tk, pre + N(v + mark) + post))
            CASES.append((pre + keys + tk + post, pre + N(v + mark) + post))
            CASES.append((pre.upper() + keys.upper() + post.upper() + tk.upper(), pre.upper() + N((v + mark).upper()) + post.upper()))
        CASES.append((keys + tk + 'z', N(v)))                    # z removes the tone
        CASES.append((keys + tk + tk, N(v) + tk))                # same tone key again: undo, key stays as a letter
    CASES.append((keys, v))
explicit = [
    ('as', 'á'), ('ass', 'as'), ('asss', 'ás'), ('aaa', 'aa'), ('aww', 'aw'), ('oww', 'ow'), ('uww', 'uw'),
    ('dd', 'đ'), ('DD', 'Đ'), ('Dd', 'Đ'), ('ddd', 'dd'), ('d', 'd'), ('dad', 'dad'),
    ('dduwowcj', 'được'), ('hoaf', 'hòa'), ('hoafn', 'hoàn'), ('thuyr', 'thủy'), ('quas', 'quá'), ('quys', 'quý'),
    ('gias', 'giá'), ('gif', 'gì'), ('gins', 'gín'), ('toans', 'toán'), ('ngoaif', 'ngoài'), ('maif', 'mài'),
    ('mias', 'mía'), ('tieesng', 'tiếng'), ('Vieetj', 'Việt'), ('nguwowif', 'người'), ('muwaf', 'mừa'),
    ('Nguyeenx', 'Nguyễn'), ('hoef', 'hòe'), ('khoer', 'khỏe'), ('tuaanf', 'tuần'), ('uow', 'ươ'), ('quow', 'quơ'),
    ('tasz', 'ta'), ('zz', 'zz'), ('xyz', 'xyz'), ('w', 'w'), ('b', 'b'), ('class', 'clas'), ('classs', 'clás'),
    ('mas', 'má'), ('masi', 'mái'), ('tos', 'tó'), ('ns', 'ns'), ('Hello', 'Hello'), ('toanj', 'toạn'),
    ('ooo', 'oo'), ('eee', 'ee'), ('toaa', 'toâ'), ('cuoocj', 'cuộc'), ('dduowngf', 'đường'),
]
CASES += [(k, N(v)) for k, v in explicit]

def c_str(b):
    return '"' + ''.join('\\x%02x' % x for x in b) + '"'

unit = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vi_telex.h"
/* Type `keys` one key at a time into a buffer, the way ui_keyboard.c does: the engine rewrites the current word,
 * a 0 return means the key is inserted as typed. */
static void type(const char *keys, char *buf, size_t cap) {
    buf[0] = 0;
    for (const char *k = keys; *k; ++k) {
        size_t len = strlen(buf), start = vi_telex_word_start(buf, len);
        char out[200]; size_t n = vi_telex_feed(buf + start, len - start, *k, out, sizeof(out));
        if (n) { assert(strlen(out) == n); memcpy(buf + start, out, n + 1); }
        else { assert(len + 2 <= cap); buf[len] = *k; buf[len + 1] = 0; }
    }
}
static const char *const keys[] = {%KEYS%};
static const char *const want[] = {%WANT%};
int main(void) {
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        char buf[256]; type(keys[i], buf, sizeof(buf));
        if (strcmp(buf, want[i])) { fprintf(stderr, "case %zu: keys=%s got=%s want=%s\n", i, keys[i], buf, want[i]); return 1; }
    }
    char out[16];
    /* invalid input: nothing written / 0 returned, no overrun */
    assert(vi_telex_feed("a", 1, '1', out, sizeof(out)) == 0);        /* key is not a letter */
    assert(vi_telex_feed("a", 1, ' ', out, sizeof(out)) == 0);
    assert(vi_telex_feed("a1", 2, 's', out, sizeof(out)) == 0);       /* digit inside the word */
    assert(vi_telex_feed("\xff", 1, 's', out, sizeof(out)) == 0);     /* invalid UTF-8 */
    assert(vi_telex_feed("\xe1\xba", 2, 's', out, sizeof(out)) == 0); /* truncated sequence */
    assert(vi_telex_feed("\xc3\xb1", 2, 's', out, sizeof(out)) == 0); /* foreign letter (n-tilde) */
    assert(vi_telex_feed("a", 1, 's', out, 2) == 0);                  /* out too small for 2-byte result + NUL */
    assert(vi_telex_feed("a", 1, 's', out, 3) == 2 && !strcmp(out, "\xc3\xa1"));
    assert(vi_telex_feed(NULL, 0, 's', out, sizeof(out)) == 0 && vi_telex_feed("a", 1, 's', NULL, 4) == 0 && vi_telex_feed("a", 1, 's', out, 0) == 0);
    {   char longword[200]; memset(longword, 'b', sizeof(longword));
        char big[400]; assert(vi_telex_feed(longword, 150, 'a', big, sizeof(big)) == 0); }  /* over 31 letters */
    /* an empty word + a letter is just the letter */
    assert(vi_telex_feed("", 0, 'b', out, sizeof(out)) == 1 && !strcmp(out, "b"));
    assert(vi_telex_feed("", 0, 's', out, sizeof(out)) == 1 && !strcmp(out, "s"));
    /* word start: stops at spaces, digits, punctuation, foreign letters; keeps Vietnamese letters */
    const char *t = "xin chao, ti\xe1\xba\xbfng";   /* "xin chao, tiếng" */
    assert(vi_telex_word_start(t, strlen(t)) == 10);
    assert(vi_telex_word_start(t, 3) == 0 && vi_telex_word_start(t, 4) == 4 && vi_telex_word_start(t, 0) == 0);
    assert(vi_telex_word_start("a1b", 3) == 2 && vi_telex_word_start("\xc3\xb1" "ab", 4) == 2);
    assert(vi_telex_word_start("\xc4\x91\xc6\xb0", 4) == 0);                       /* đư */
    assert(vi_telex_word_start("\xe1\xba", 2) == 2);                               /* broken tail is not a word */
    /* auto-capitalise (wave 9): start of text, after ". " "! " "? " with one or more spaces; never mid-sentence */
    assert(vi_autocap_wanted("", 0) && vi_autocap_wanted("abc", 0));              /* empty field / caret at the start */
    assert(!vi_autocap_wanted(" ", 1) && !vi_autocap_wanted("   ", 3));           /* only spaces so far */
    assert(vi_autocap_wanted("Xin chao. ", 10) && vi_autocap_wanted("Xin chao! ", 10) && vi_autocap_wanted("Sao? ", 5));
    assert(vi_autocap_wanted("Xin chao.   ", 12));                                /* several spaces */
    assert(!vi_autocap_wanted("Xin chao.", 9));                                   /* no space yet: 3.5, a.b, url */
    assert(!vi_autocap_wanted("Xin chao, ", 10) && !vi_autocap_wanted("Xin chao ", 9) && !vi_autocap_wanted("Xin chao", 8));
    assert(!vi_autocap_wanted("Xin. c", 6));                                      /* a letter already follows the space */
    assert(vi_autocap_wanted("Xin. Chao", 5) && !vi_autocap_wanted("Xin. Chao", 4)); /* caret inside the text uses the text before it */
    assert(!vi_autocap_wanted(NULL, 0));
    puts("PASS telex");
    return 0;
}
'''
unit = unit.replace('%KEYS%', ','.join(c_str(k.encode()) for k, _ in CASES)).replace('%WANT%', ','.join(c_str(w.encode()) for _, w in CASES))
with tempfile.TemporaryDirectory(prefix='vi-telex-') as d:
    d = Path(d); (d / 'unit.c').write_text(unit)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-DKIIKO_VI_PROFILE=1', '-I' + str(ROOT / 'main/ui'), str(d / 'unit.c'), str(ROOT / 'main/ui/vi_telex.c'), '-o', str(d / 'unit')], check=True)
    subprocess.run([str(d / 'unit')], check=True)
    # default build: the engine compiles to nothing
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'main/ui'), '-c', str(ROOT / 'main/ui/vi_telex.c'), '-o', str(d / 'x.o')], check=True)
print('PASS: Telex table (%d cases), undo/z/upper, tone placement, invalid input' % len(CASES))
