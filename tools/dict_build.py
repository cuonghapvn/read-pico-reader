#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
"""vi profile wave 20: build an on-card dictionary from a StarDict dictionary (own code, stdlib only).

  python3 tools/dict_build.py --id vi-vi --src <vi-vi.tar.zst | extracted dir | file.tar> [--out build/dict]
                              [--name "Wiktionary Việt–Việt"] [--date 2026-12-07]

Source: the Wiktionary StarDict builds of xxyzz (https://xxyzz.github.io/wiktionary_stardict/, CC BY-SA 4.0 / GFDL,
`sametypesequence=h` = HTML). A .tar / .tar.zst is unpacked with the system `tar` (+ `zstd` for .zst) into a temporary
directory; if either tool is missing, unpack by hand and pass the directory. Output `<out>/<id>/` (copy the folder to the
TF card as `/.readpico/dict/<id>/`; main/dict/dict.c reads it):
  dict.idx   header (40 B little endian) | records (key_off, entry_off, entry_len: u32 each, sorted by folded key) |
             sparse index (every 256th folded key, 32 B each) | key blob (`fold\\0lc\\0` per record)
  dict.dat   entries, UTF-8 NFC plain text, uncompressed: headword line, then `#part of speech`, `1. sense`, `   › example`
  info.txt   name / id / date / entries / bytes / source;  ATTRIBUTION.txt  source + licence lines
Folded key (must match main/dict/dict.c `dict_fold`, checked by tools/dict_host_test.py): NFC, combining marks U+0300-036F
dropped, Latin letters with marks -> the plain letter through the table of tools/gen_vi_fold.py, đ -> d, ASCII lower case, runs
of space / hyphen / underscore / dash collapsed to one space, curly apostrophes -> ', trimmed, cut at 31 bytes.
The generated data is NOT part of the repository (build/ is ignored); the firmware ships no dictionary text.
"""
import argparse, gzip, html, os, re, shutil, struct, subprocess, sys, tempfile, unicodedata
from html.parser import HTMLParser
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_vi_fold

MAGIC = b'RPDX'
VERSION = 1
HEADER = 40
STEP = 256
SPARSE_W = 32
FOLD_MAX = 31          # bytes of a folded key kept in the index
LC_MAX = 63            # bytes of the lower-case accented headword kept for ranking
ENTRY_MAX = 4000       # bytes of one entry text on the card

_FOLD = {c: a for c, a in gen_vi_fold.table()}
_SEP = {0x20, 0x09, 0x0A, 0x0D, 0x2D, 0x5F, 0xA0, 0x2010, 0x2011, 0x2012, 0x2013, 0x2014, 0x2015}


def cut_utf8(b, n):
    """b[:n] without a broken UTF-8 sequence at the end."""
    if len(b) <= n:
        return b
    while n and (b[n] & 0xC0) == 0x80:
        n -= 1
    return b[:n]


def fold(s):
    """Folded index key (bytes, at most FOLD_MAX)."""
    out, pend = [], False
    for ch in unicodedata.normalize('NFC', s):
        c = ord(ch)
        if 0x300 <= c <= 0x36F:
            continue
        if c in _SEP:
            pend = True
            continue
        if c in (0x2018, 0x2019):
            ch = "'"
        elif c in _FOLD:
            ch = _FOLD[c]
        if pend and out:
            out.append(' ')
        pend = False
        out.append(ch.lower() if ch < '\x80' else ch)
    return cut_utf8(''.join(out).encode('utf-8'), FOLD_MAX)


def lower_nfc(s):
    """Lower-case NFC headword with collapsed spaces, for exact-accent ranking (bytes, at most LC_MAX)."""
    t = ' '.join(unicodedata.normalize('NFC', s).split()).lower()
    return cut_utf8(t.encode('utf-8'), LC_MAX)


# ---------------------------------------------------------------- HTML -> plain text
class _Text(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.lines, self.cur = [], []
        self.sec = self.tbl = self.ol = self.ul = 0
        self.in_h4 = self.in_p = False
        self.count = [0, 0, 0]
        self.dd = 0                       # open <dd> / usage-example boxes
        self.divs = []
        self.spans = []                   # open <span>: True when it carries IPA (the UI font has no phonetic letters)
        self.h4 = []
        self.skip = 0                     # inside a nested section (etymology, synonyms, translations ...)

    def _open_example(self):
        if not self.dd:
            self._flush()
            self.cur.append('   › ')
        self.dd += 1

    def _close_example(self):
        if self.dd:
            self.dd -= 1
            if not self.dd:
                self._flush()

    def _flush(self, prefix=''):
        t = ' '.join(''.join(self.cur).split())
        self.cur = []
        if t.startswith(('› ', '- ')):
            t = '   ' + t                       # examples and sub-senses are indented
        if t and t not in ('›', '-') and not re.fullmatch(r'\d+\.', t):
            self.lines.append(prefix + t)

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == 'section':
            self.sec += 1
            if self.sec >= 2:
                self.skip += 1
            return
        if tag == 'span':
            self.spans.append('IPA' in (a.get('class') or ''))
        if self.skip:
            return
        if tag == 'table':
            self.tbl += 1
        elif self.tbl:
            return
        elif tag == 'h4':
            self.in_h4 = True; self.h4 = []
        elif tag == 'ol':
            self._flush(); self.ol += 1
            if self.ol <= 2: self.count[self.ol] = 0
        elif tag == 'ul' and not self.ol:
            self.ul += 1
        elif tag == 'li' and self.ol and not self.ul:
            self._flush()
            lvl = min(self.ol, 2)
            self.count[lvl] += 1
            self.cur.append(('%d. ' % self.count[1]) if lvl == 1 else '   - ')
        elif tag == 'div':
            ex = 'usage-example' in (a.get('class') or '')
            self.divs.append(ex)
            if ex:
                self._open_example()
        elif tag == 'dd':
            self._open_example()
        elif tag == 'p' and not self.ol and not self.ul:
            self._flush(); self.in_p = True
        elif tag == 'br':
            self.cur.append(' ')

    def handle_endtag(self, tag):
        if tag == 'section':
            if self.sec >= 2:
                self.skip -= 1
            self.sec -= 1
            return
        if tag == 'span' and self.spans:
            self.spans.pop()
        if self.skip:
            return
        if tag == 'table':
            self.tbl = max(0, self.tbl - 1)
        elif self.tbl:
            return
        elif tag == 'h4':
            self.in_h4 = False
            t = ' '.join(''.join(self.h4).split())
            if t and self.sec == 1:
                self._flush(); self.lines.append('#' + t)
        elif tag == 'ol':
            self._flush(); self.ol = max(0, self.ol - 1)
        elif tag == 'ul' and self.ul:
            self.ul -= 1
        elif tag == 'li' and self.ol and not self.ul:
            self._flush()
        elif tag == 'div':
            if self.divs and self.divs.pop():
                self._close_example()
        elif tag == 'dd':
            self._close_example()
        elif tag == 'p' and self.in_p:
            self.in_p = False; self._flush()

    def handle_data(self, data):
        if self.skip or self.tbl or self.ul or any(self.spans):
            return
        if self.in_h4:
            self.h4.append(data)
        elif self.ol or self.in_p or self.dd:
            self.cur.append(data)


def html_to_text(src, headword=''):
    """Plain entry text for one StarDict `h` entry: part of speech, numbered senses, examples. Tables (dialect IPA),
    nested sections (etymology, synonyms, translations) and markup are dropped."""
    p = _Text()
    p.feed(src)
    p.close()
    p._flush()
    lines = [unicodedata.normalize('NFC', l) for l in p.lines]
    hw = ' '.join(headword.split()).lower()
    lines = [l for l in lines if l.lower() != hw]          # a line that only repeats the headword
    body, size = [], len(headword.encode('utf-8')) + 1
    for l in lines:
        n = len(l.encode('utf-8')) + 1
        if size + n > ENTRY_MAX:
            body.append('…')
            break
        body.append(l); size += n
    return '\n'.join(body)


# ---------------------------------------------------------------- StarDict reader
def read_ifo(p):
    info = {}
    for l in Path(p).read_text(encoding='utf-8').splitlines()[1:]:
        if '=' in l:
            k, v = l.split('=', 1); info[k.strip()] = v.strip()
    return info


def read_stardict(d):
    """-> (info, [(headword, html)], [(synonym, entry index)]) from an extracted StarDict directory."""
    d = Path(d)
    ifo = next(d.glob('*.ifo'))
    base = ifo.with_suffix('')
    info = read_ifo(ifo)
    if info.get('sametypesequence', 'h') not in ('h', 'm'):
        raise SystemExit('unsupported sametypesequence=%s (need h or m)' % info.get('sametypesequence'))
    dz = Path(str(base) + '.dict.dz')
    data = gzip.open(dz).read() if dz.exists() else Path(str(base) + '.dict').read_bytes()
    idx = Path(str(base) + '.idx').read_bytes()
    big = info.get('idxoffsetbits', '32') == '64'
    ents, i, w = [], 0, 9 if big else 8
    while i < len(idx):
        j = idx.index(b'\0', i)
        word = idx[i:j].decode('utf-8')
        off, size = struct.unpack('>QI' if big else '>II', idx[j + 1:j + w + 1])
        i = j + 1 + w
        ents.append((word, data[off:off + size].decode('utf-8', 'replace')))
    syns = []
    syn = Path(str(base) + '.syn')
    if syn.exists():
        b = syn.read_bytes(); i = 0
        while i < len(b):
            j = b.index(b'\0', i)
            n, = struct.unpack('>I', b[j + 1:j + 5])
            if n < len(ents):
                syns.append((b[i:j].decode('utf-8'), n))
            i = j + 5
    return info, ents, syns


def unpack(src, tmp):
    """Directory with the StarDict files: `src` itself, or its archive extracted into `tmp` with the system tar/zstd."""
    src = Path(src)
    if src.is_dir():
        return src
    if src.suffix == '.zst':
        if not shutil.which('zstd') or not shutil.which('tar'):
            raise SystemExit('need `zstd` and `tar` to unpack %s; unpack it by hand and pass the directory' % src)
        z = subprocess.Popen(['zstd', '-dc', str(src)], stdout=subprocess.PIPE)
        r = subprocess.run(['tar', '-x', '-C', str(tmp), '-f', '-'], stdin=z.stdout)
        z.stdout.close(); z.wait()
        if z.returncode or r.returncode:
            raise SystemExit('could not unpack %s' % src)
    elif src.suffix == '.tar':
        subprocess.run(['tar', '-x', '-C', str(tmp), '-f', str(src)], check=True)
    else:
        raise SystemExit('source must be a directory, .tar or .tar.zst')
    ifo = next(Path(tmp).rglob('*.ifo'), None)
    if not ifo:
        raise SystemExit('no .ifo file in %s' % src)
    return ifo.parent


# ---------------------------------------------------------------- writer
def build_dict(out_dir, entries, syns, info):
    """entries [(headword, text)], syns [(word, entry index)], info {'name','id','date','source'} -> stats dict."""
    out = Path(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    dat = bytearray()
    where = []
    for hw, text in entries:
        b = (hw.strip() + '\n' + text).encode('utf-8')
        where.append((len(dat), len(b)))
        dat += b
    recs = []                                   # (fold, lc, entry_off, entry_len)
    for n, (hw, _t) in enumerate(entries):
        recs.append((fold(hw), lower_nfc(hw), where[n][0], where[n][1], n))
    for w, n in syns:
        recs.append((fold(w), lower_nfc(w), where[n][0], where[n][1], len(entries) + n))
    recs = [r for r in recs if r[0]]
    recs.sort(key=lambda r: (r[0], r[4]))
    blob, keyoff = bytearray(), []
    for f, lc, _o, _l, _n in recs:
        keyoff.append(len(blob))
        blob += f + b'\0' + (lc if lc != f else b'') + b'\0'
    sparse = bytearray()
    sc = 0
    for i in range(0, len(recs), STEP):
        sparse += recs[i][0].ljust(SPARSE_W, b'\0'); sc += 1
    rec_off = HEADER
    sparse_off = rec_off + 12 * len(recs)
    key_off = sparse_off + len(sparse)
    idx = bytearray(struct.pack('<4sHHIIIIIIII', MAGIC, VERSION, 0, len(recs), rec_off, key_off, len(blob), sparse_off, sc, STEP, len(dat)))
    for (f, lc, o, l, _n), ko in zip(recs, keyoff):
        idx += struct.pack('<III', ko, o, l)
    idx += sparse + blob
    (out / 'dict.idx').write_bytes(bytes(idx))
    (out / 'dict.dat').write_bytes(bytes(dat))
    (out / 'info.txt').write_text('name=%s\nid=%s\ndate=%s\nentries=%d\nkeys=%d\nbytes=%d\nsource=%s\n' % (
        info.get('name', ''), info.get('id', ''), info.get('date', ''), len(entries), len(recs), len(idx) + len(dat), info.get('source', '')),
        encoding='utf-8')
    (out / 'ATTRIBUTION.txt').write_text(
        'Dictionary data: %s\n%s\nSource: %s\nLicence: Creative Commons Attribution-ShareAlike 4.0 (CC BY-SA 4.0) and GNU Free '
        'Documentation License (GFDL), as the Wiktionary text it was made from.\nEntries were converted to plain text; nothing '
        'else was changed. https://creativecommons.org/licenses/by-sa/4.0/\nFor personal use on the owner\'s own reader.\n'
        % (info.get('name', ''), info.get('description', ''), info.get('website', 'https://xxyzz.github.io/wiktionary_stardict/')),
        encoding='utf-8')
    return {'records': len(recs), 'entries': len(entries), 'idx': len(idx), 'dat': len(dat)}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--id', required=True, help='folder name on the card, e.g. vi-vi or en-vi')
    ap.add_argument('--src', required=True)
    ap.add_argument('--out', default=str(Path(__file__).resolve().parent.parent / 'build/dict'))
    ap.add_argument('--name')
    ap.add_argument('--date')
    a = ap.parse_args(argv)
    if not re.fullmatch(r'[a-z0-9][a-z0-9._-]{0,31}', a.id):
        raise SystemExit('bad --id')
    with tempfile.TemporaryDirectory(prefix='dict-src-') as tmp:
        sd = unpack(a.src, tmp)
        info, ents, syns = read_stardict(sd)
        out_ents, keep = [], {}
        for n, (w, h) in enumerate(ents):
            t = html_to_text(h, w)
            if t.strip():
                keep[n] = len(out_ents); out_ents.append((w, t))
        out_syns = [(w, keep[n]) for w, n in syns if n in keep]
        meta = {'name': a.name or info.get('bookname', a.id), 'id': a.id, 'date': a.date or info.get('date', ''),
                'source': info.get('website', ''), 'description': info.get('description', ''), 'website': info.get('website', '')}
        st = build_dict(Path(a.out) / a.id, out_ents, out_syns, meta)
    print('%s: %d of %d entries kept, %d keys; dict.idx %.1f MB, dict.dat %.1f MB -> %s' % (
        a.id, st['entries'], len(ents), st['records'], st['idx'] / 1e6, st['dat'] / 1e6, Path(a.out) / a.id))
    print('copy to the TF card: /.readpico/dict/%s/' % a.id)


if __name__ == '__main__':
    main()
