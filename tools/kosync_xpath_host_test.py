#!/usr/bin/env python3
"""vi profile wave 6c: KOSync finer position inside a chapter (main/kosync/kosync_xpath.c).

An independent Python reference (xml.etree, comments kept as text-node boundaries) walks the well-formed fixtures in
tools/fixtures/kosync/ and says, for every base character (not whitespace, not a combining mark) of the visible body
text, the KOReader xpointer it must have. The C streaming tokenizer must give the same xpointer for every index,
when fed 1, 7 or 4096 bytes at a time, and resolve each xpointer back to the same index. Also: element-level
xpointers, offsets past a node, entities, CDATA, NFC versus NFD Vietnamese, malformed input (must fail, so the app
falls back to chapter + percent), too-deep nesting, and the helpers on our own extracted text."""
import subprocess, sys, tempfile, unicodedata, xml.etree.ElementTree as ET
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FIX = ROOT / 'tools/fixtures/kosync'
INVISIBLE = {'head', 'style', 'script', 'title', 'rp'}
SPACE = set(' \t\n\r   　﻿') | {chr(c) for c in range(0x2000, 0x200c)}

def is_base(ch):
    return ch not in SPACE and not (0x300 <= ord(ch) <= 0x36F)

DRIVER = r'''
#include "kosync_xpath.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { FILE *f; size_t chunk; } src_t;
static bool rd(void *c, void *buf, size_t cap, size_t *got) {
    src_t *s = c; size_t n = cap < s->chunk ? cap : s->chunk;
    *got = fread(buf, 1, n, s->f); return !ferror(s->f);
}
int main(int argc, char **argv) {          /* kx_driver <file> <chunk>; queries on stdin */
    if (argc != 3) return 2;
    char line[1024];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = 0;
        char out[300]; uint32_t v; size_t off;
        if (line[0] == 'L' || line[0] == 'R') {
            src_t s = {fopen(argv[1], "rb"), (size_t)atoi(argv[2])}; if (!s.f) return 3;
            if (line[0] == 'L') printf("%s\n", kosync_xp_locate(rd, &s, 3, (uint32_t)atoi(line + 2), out, sizeof out) ? out : "-");
            else if (kosync_xp_resolve(rd, &s, line + 2, &v)) printf("%u\n", v); else puts("-");
            fclose(s.f);
        } else if (line[0] == 'S') {      /* S <cap> <index>: tiny output buffer */
            src_t s = {fopen(argv[1], "rb"), 64}; size_t cap = (size_t)atoi(line + 2); char small[64];
            printf("%s\n", kosync_xp_locate(rd, &s, 3, (uint32_t)atoi(strchr(line + 2, ' ')), small, cap < sizeof small ? cap : sizeof small) ? small : "-");
            fclose(s.f);
        } else if (line[0] == 'C') printf("%u\n", kosync_xp_base_count(line + 2, strlen(line + 2)));
        else if (line[0] == 'O') {       /* O <index> <text> */
            char *t = strchr(line + 2, ' ') + 1;
            if (kosync_xp_text_offset(t, strlen(t), (uint32_t)atoi(line + 2), &off)) printf("%zu\n", off); else puts("-");
        } else if (line[0] == 'F') printf("%u\n", kosync_xp_fragment(line + 2));
        fflush(stdout);
    }
    return 0;
}
'''

def reference(path):
    """[(xpath, base_index_of_first_char_of_node_offset...)] -> (per-base-char xpaths, per-element base counts)."""
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    root = ET.parse(str(path), parser=parser).getroot()
    body = next(e for e in root.iter() if e.tag.split('}')[-1] == 'body')
    chars, elems = [], []                     # chars[i] = xpath of base char i ; elems = [(xpath, base_before)]
    def node_text(path_s, k, text):
        for off, ch in enumerate(text):
            if is_base(ch):
                chars.append(f'{path_s}/text()' + (f'[{k}]' if k > 1 else '') + f'.{off}')
    def walk(el, path_s, hidden):
        k = 0
        def take(text):
            nonlocal k
            if text:
                k += 1
                if not hidden: node_text(path_s, k, text)
        take(el.text)
        counts = {}
        for ch in list(el):
            if not isinstance(ch.tag, str):                  # comment: boundary only, its tail is a new node
                take(ch.tail); continue
            name = ch.tag.split('}')[-1].lower()
            counts[name] = counts.get(name, 0) + 1
            child = f'{path_s}/{name}[{counts[name]}]'
            if not hidden and name not in INVISIBLE: elems.append((child, len(chars)))
            walk(ch, child, hidden or name in INVISIBLE)
            take(ch.tail)
    walk(body, '/body/DocFragment[3]/body', False)
    return chars, elems

def drive(path, chunk, queries):
    p = subprocess.run([str(BIN), str(path), str(chunk)], input='\n'.join(queries) + '\n', capture_output=True, text=True, timeout=120)
    assert p.returncode == 0, p.stderr
    return p.stdout.splitlines()

def main():
    global BIN
    tmp = Path(tempfile.mkdtemp(prefix='kx-'))
    (tmp / 'driver.c').write_text(DRIVER)
    BIN = tmp / 'driver'
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-g', f'-I{ROOT}/main/kosync',
                    str(tmp / 'driver.c'), str(ROOT / 'main/kosync/kosync_xpath.c'), '-o', str(BIN)], check=True)

    for name in ('chapter-basic.xhtml', 'chapter-vi-nfc.xhtml'):
        path = FIX / name
        chars, elems = reference(path)
        assert len(chars) > 40, name
        for chunk in (1, 7, 4096):
            got = drive(path, chunk, [f'L {i}' for i in range(len(chars) + 3)])
            bad = [(i, got[i], chars[i]) for i in range(len(chars)) if got[i] != chars[i]]
            assert not bad, (name, chunk, bad[:3])
            assert got[len(chars):] == ['-'] * 3, (name, chunk, 'index past the end must fail')
            back = drive(path, chunk, [f'R {x}' for x in chars])
            assert back == [str(i) for i in range(len(chars))], (name, chunk, 'resolve round trip')
        el = drive(path, 7, [f'R {x}' for x, _ in elems])
        assert el == [str(b) for _, b in elems], (name, 'element-level xpointers', list(zip(el, elems))[:4])

    # spot checks of the shape KOReader produces (hand-written, not derived from the reference)
    basic = FIX / 'chapter-basic.xhtml'
    q = drive(basic, 4096, ['L 0', 'L 7', 'R /body/DocFragment[3]/body', 'R /body/DocFragment[3]/body/h1/text().0',
                            'R /body/DocFragment[3]/body/h1[1]/text()[1].4', 'R /body/DocFragment[3]/body/h1[1]/text().99',
                            'R /body/DocFragment[3]/body/h1[1]/i/text().0', 'R /body/DocFragment[3]/body/div[2]/p[2]/a/text().2'])
    assert q[0] == '/body/DocFragment[3]/body/h1[1]/text().0', q[0]
    assert q[1] == '/body/DocFragment[3]/body/h1[1]/i[1]/text().0', q[1]       # "Chapter " = 7 base chars -> <i>One
    assert q[2] == '0' and q[3] == '0' and q[4] == '4'
    assert q[5] == '7', q[5]                          # offset past the node: clamps to its end (after "Chapter")
    assert q[6] == '7' and q[7].isdigit()
    # a node after <br/> and after a comment is text()[2] / text()[3] of the paragraph
    chars, _ = reference(basic)
    assert any(x.endswith('/p[2]/text()[3].0') for x in chars) and any(x.endswith('/p[2]/text()[2].0') for x in chars)
    # entities: &amp; &lt; &gt; &#233; &#x1F600; each one character (whitespace entity not counted as base)
    k = chars.index(next(x for x in chars if x.endswith('/p[2]/text().7')))
    assert drive(basic, 5, [f'L {k}'])[0].endswith('/p[2]/text().7')

    # not found / malformed / unparsable: all fail (the app keeps chapter + percent)
    no = ['R /body/DocFragment[3]/body/div[9]/p/text().0', 'R /body/DocFragment[3]/body/h1[2]', 'R /body/DocFragment[3]/body/p[3]/text()[4].0',
          'R /body/DocFragment[3]/body/h1[1]/text()[2].0', 'R /body/DocFragment[3]/body/h1[0]', 'R /body/DocFragment[3]/body/h1[x]/text().0',
          'R /body/DocFragment[3]/body/h1/text().x', 'R /body/DocFragment[3]/body/h1/text()junk', 'R /body/DocFragment[3]/body/h1/text()/b',
          'R /body/DocFragment[3]/body/h1[1', 'R /body/DocFragment[3]/body//p', 'R /body/DocFragment[3]/body/', 'R /body/DocFragment[3]/bodyx',
          'R /nonsense', 'R ', 'R /body/DocFragment[3]/body/h1/text()[99999999999].0', 'R /body/DocFragment[3]/body/h$/text().0']
    assert drive(basic, 64, no) == ['-'] * len(no), drive(basic, 64, no)
    # malformed: a place before the error may still resolve, everything after it (and a body that never closes) fails
    r = drive(FIX / "chapter-malformed-mismatch.xhtml", 3, ["L 0", "L 4", "L 9", "R /body/DocFragment[3]/body/p[2]/text().0"])
    assert r[0].endswith("/div[1]/p[1]/text().0") and r[1:] == ["-"] * 3, r
    r = drive(FIX / "chapter-malformed-open.xhtml", 3, ["L 0", "L 99", "R /body/DocFragment[3]/body/div/p/text().9"])
    assert r[0].endswith("/div[1]/p[1]/text().0") and r[1] == "-", r
    assert drive(FIX / "chapter-nobody.xhtml", 3, ["L 0", "L 5", "R /body/DocFragment[3]/body/div/text().0"]) == ["-"] * 3

    assert drive(tmp / 'missing.xhtml', 4, []) == []
    # output buffer too small: fails cleanly, never overruns
    r = drive(basic, 64, [f'S {c} 10' for c in (1, 10, 40, 64)])
    assert r[:2] == ['-', '-'] and r[3].startswith('/body/DocFragment[3]'), r

    # CDATA is text and a boundary (new text node), a comment splits a node, deep nesting and sibling table limits fail safely
    (tmp / 'cdata.xhtml').write_text('<html><body><p>ab<![CDATA[c]]d]]]>ef<!--x-->gh</p><p>z</p></body></html>')
    r = drive(tmp / 'cdata.xhtml', 1, [f'L {i}' for i in range(12)])
    assert r[0] == '/body/DocFragment[3]/body/p[1]/text().0' and r[1] == '/body/DocFragment[3]/body/p[1]/text().1'
    assert r[2] == '/body/DocFragment[3]/body/p[1]/text()[2].0', r[2]                 # c: CDATA node
    assert r[4] == '/body/DocFragment[3]/body/p[1]/text()[2].2' and r[5] == '/body/DocFragment[3]/body/p[1]/text()[2].3', r   # "c]]d]" keeps the ]]
    assert r[7] == '/body/DocFragment[3]/body/p[1]/text()[3].0' and r[9] == '/body/DocFragment[3]/body/p[1]/text()[4].0' and r[11].endswith('/p[2]/text().0'), r
    (tmp / 'deep.xhtml').write_text('<html><body>' + '<div>' * 60 + 'deep text' + '</div>' * 60 + '</body></html>')
    assert drive(tmp / 'deep.xhtml', 64, ['L 0', 'R /body/DocFragment[3]/body/div/div']) == ['-', '0']
    (tmp / 'wide.xhtml').write_text('<html><body>' + ''.join(f'<t{i}>x</t{i}>' for i in range(30)) + '</body></html>')
    assert drive(tmp / 'wide.xhtml', 64, ['L 0', 'L 20']) == ['/body/DocFragment[3]/body/t0[1]/text().0', '-']   # 17th distinct name: fail, not corrupt
    (tmp / 'mixed.xhtml').write_text('<HTML><BODY><DIV class=x>no quotes ok</DIV><p>a &bogus; b &#xZZ; c &amp</p><br><P>x</P></BODY></HTML>')
    r = drive(tmp / 'mixed.xhtml', 2, ['L 0', 'L 14', 'L 99'])
    assert r[0] == '/body/DocFragment[3]/body/div[1]/text().0' and r[1].startswith('/body/DocFragment[3]/body/p[1]/text()'), r
    (tmp / 'script.xhtml').write_text('<html><body><p>a</p><script>b c</script><style>d</style><p>e</p></body></html>')
    assert drive(tmp / 'script.xhtml', 3, ['L 1', 'R /body/DocFragment[3]/body/p[2]']) == ['/body/DocFragment[3]/body/p[2]/text().0', '1']

    # NFC versus NFD: same base indexes, same elements (only the codepoint offset differs)
    nfc = (FIX / 'chapter-vi-nfc.xhtml').read_text(encoding='utf-8')
    (tmp / 'nfd.xhtml').write_text(unicodedata.normalize('NFD', nfc), encoding='utf-8')
    n = len(reference(FIX / 'chapter-vi-nfc.xhtml')[0])
    a = drive(FIX / 'chapter-vi-nfc.xhtml', 16, [f'L {i}' for i in range(n)])
    b = drive(tmp / 'nfd.xhtml', 16, [f'L {i}' for i in range(n)])
    assert [x.rsplit('.', 1)[0] for x in a] == [x.rsplit('.', 1)[0] for x in b] and a != b
    assert drive(tmp / 'nfd.xhtml', 16, [f'R {x}' for x in b]) == [str(i) for i in range(n)]

    # our own extracted text: base count / byte offset, NFC = NFD, whitespace and combining marks skipped
    vi = 'Việt \t Nam  có'
    nvi = unicodedata.normalize('NFD', vi)
    assert drive(basic, 4, [f'C {vi}', f'C {nvi}', 'C ', 'C   a b  '])[:2] == ['9', '9'] and drive(basic, 4, ['C ', 'C   a b  ']) == ['0', '2']
    r = drive(basic, 4, [f'O 0 {vi}', f'O 4 {vi}', f'O 8 {vi}', f'O 9 {vi}'])
    assert r[0] == '0' and r[1] == str(len('Việt \t '.encode())) and r[2] == str(len(vi.encode()) - len('ó'.encode())) and r[3] == '-', r
    assert drive(basic, 4, ['F /body/DocFragment[7]/body/p', 'F /body/DocFragment[x]', 'F ', 'F /body/DocFragment[0]/body']) == ['7', '0', '0', '0']
    print('ok')

if __name__ == '__main__':
    sys.exit(main())
