#!/usr/bin/env python3
"""vi font: every Vietnamese letter U+00C0..U+1EF9 has a glyph, and ttf_font.c's pack_glyph_tree keeps each
glyph of a composite closure readable. Regression: 'à' (agrave 160 = a 66 + grave 65) lost its 'a' because BFS
packing let grave's loca[66] end overwrite the start of 'a' (loca[gid+1] is shared by adjacent gids)."""
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
data = (ROOT / 'main/assets/vi/builtin.ttf').read_bytes()
tabs = {}
for i in range(struct.unpack('>H', data[4:6])[0]):
    tag, _, off, ln = struct.unpack('>4sIII', data[12 + 16 * i:28 + 16 * i])
    tabs[tag.decode()] = (off, ln)
t = lambda n: data[tabs[n][0]:tabs[n][0] + tabs[n][1]]
assert struct.unpack('>h', t('head')[50:52])[0] == 0, 'short loca expected'
ng = struct.unpack('>H', t('maxp')[4:6])[0]
loca = [v * 2 for v in struct.unpack('>%dH' % (ng + 1), t('loca'))]
glyf = t('glyf')
blob = lambda g: glyf[loca[g]:loca[g + 1]]

def cmap():
    c = t('cmap')
    out = {}
    for i in range(struct.unpack('>H', c[2:4])[0]):
        pid, eid, off = struct.unpack('>HHI', c[4 + 8 * i:12 + 8 * i])
        if (pid, eid) != (3, 1):
            continue
        s = c[off:]
        assert struct.unpack('>H', s[:2])[0] == 4
        sc = struct.unpack('>H', s[6:8])[0] // 2
        end = struct.unpack('>%dH' % sc, s[14:14 + 2 * sc])
        b = 16 + 2 * sc
        start = struct.unpack('>%dH' % sc, s[b:b + 2 * sc])
        delta = struct.unpack('>%dh' % sc, s[b + 2 * sc:b + 4 * sc])
        ro_base = b + 4 * sc
        ro = struct.unpack('>%dH' % sc, s[ro_base:ro_base + 2 * sc])
        for k in range(sc):
            for cp in range(start[k], end[k] + 1):
                if cp == 0xFFFF:
                    continue
                if ro[k] == 0:
                    g = (cp + delta[k]) & 0xFFFF
                else:
                    p = ro_base + 2 * k + ro[k] + 2 * (cp - start[k])
                    g = struct.unpack('>H', s[p:p + 2])[0]
                    g = (g + delta[k]) & 0xFFFF if g else 0
                out[cp] = g
    return out

def children(g):
    b = blob(g)
    if len(b) < 10 or struct.unpack('>h', b[:2])[0] >= 0:
        return []
    p, res = 10, []
    while True:
        fl, gi = struct.unpack('>HH', b[p:p + 4])
        p += 4 + (4 if fl & 1 else 2)
        p += 2 if fl & 8 else 4 if fl & 0x40 else 8 if fl & 0x80 else 0
        res.append(gi)
        if not fl & 0x20:
            return res

def closure(root):
    tree = [root]
    for g in tree:
        tree += [c for c in children(g) if c not in tree]
    return tree

def spans_ok(order):
    """Simulate pack_glyph_tree with the given packing order; True if every glyph's loca span = its blob."""
    work, packed = {}, 0
    for g in order:
        n = len(blob(g))
        work[g] = packed
        packed += (n + 3) & ~3
        work[g + 1] = packed
    return all((work[g + 1] - work[g]) >= len(blob(g)) and work[g + 1] - work[g] < len(blob(g)) + 4 for g in order)

cm = cmap()
by_cp = {}
for cp in list(range(0xC0, 0x180)) + list(range(0x1EA0, 0x1EFA)):
    g = cm.get(cp)
    if g is None:
        continue  # not in the subset's cmap (e.g. non-Vietnamese Latin Extended-A)
    assert g and len(blob(g)) > 0, hex(cp)
    by_cp[cp] = g
for cp in (0xC0, 0xE0, 0xE1, 0xE8, 0xF2, 0x1EA0, 0x1EA1, 0x1EB9, 0x1EEF, 0x1EF9):
    assert cp in by_cp, hex(cp)
assert len(set(by_cp.values())) == len(by_cp), 'two code points share a glyph'
for cp, g in by_cp.items():
    tree = closure(g)
    assert spans_ok(sorted(tree)), 'ascending pack broken for %s' % hex(cp)
    for c in children(g):
        assert len(blob(c)) > 0 or c == 3, '%s has empty component %d' % (hex(cp), c)
# the old BFS order really breaks agrave (documents the bug)
assert not spans_ok(closure(cm[0xE0])), 'fixture no longer exercises the adjacent-gid case'
src = (ROOT / 'main/font/ttf_font.c').read_text()
assert 'while (j >= 0 && tree[j] > v)' in src, 'pack_glyph_tree must pack in ascending gid order'
print('ok', len(by_cp), 'glyphs')
