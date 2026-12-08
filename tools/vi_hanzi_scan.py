#!/usr/bin/env python3
"""Wave 25b: fail when a Hanzi string literal in vi-reachable source has no Vietnamese catalog entry.

Scope: the .c files listed in main/CMakeLists.txt (+ the board main dir, read_pico_transfer, ble_page_turner),
every .inc/.h next to them. A literal passes when its text is a key of locales/vi.json or locales/en.json (the
vi catalog is built from both), or it is allowlisted in tools/vi_hanzi_allowlist.json (whole file or exact literal,
each with a reason). Comments and the zh catalogs are not scanned.
Limit: a catalog key only proves a translation exists; the draw path must still call ui_tr (ui_kit does for ui_text).
Usage: python3 tools/vi_hanzi_scan.py [--list]
"""
import json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOC = ROOT / 'components/kiiko_locale/locales'
TOKEN = re.compile(r"//[^\n]*|/\*[\s\S]*?\*/|'(?:\\.|[^'\\])*'|\"(?:\\.|[^\"\\])*\"")
CJK = re.compile('[\u4e00-\u9fff]')
DIRS = ['main', 'boards/metalio47/src/main', 'components/read_pico_transfer', 'components/ble_page_turner']
SKIP = ('catalog', 'locales/', '/tests/', '/test_apps/')


def sources():
    cmake = (ROOT / 'main/CMakeLists.txt').read_text()
    built = {m for m in re.findall(r'"([\w/]+\.c)"', cmake)}
    out = []
    for d in DIRS:
        for p in sorted((ROOT / d).rglob('*')):
            s = str(p.relative_to(ROOT))
            if p.suffix not in ('.c', '.h', '.inc') or any(k in s for k in SKIP):
                continue
            if p.suffix == '.c' and d == 'main' and str(p.relative_to(ROOT / 'main')) not in built:
                continue  # not compiled into the S31 image
            out.append(p)
    return out


def hanzi_literals(text):
    return [m[0][1:-1] for m in TOKEN.finditer(text) if m[0][0] == '"' and CJK.search(m[0])]


def scan():
    keys = set(json.loads((LOC / 'en.json').read_text())) | set(json.loads((LOC / 'vi.json').read_text()))
    allow = json.loads((ROOT / 'tools/vi_hanzi_allowlist.json').read_text())
    files = {f['path'] for f in allow['files']}
    strings = {s['text'] for s in allow['strings']}
    bad = {}
    for p in sources():
        rel = str(p.relative_to(ROOT))
        if rel in files:
            continue
        for lit in hanzi_literals(p.read_text(errors='ignore')):
            if lit not in keys and lit not in strings:
                bad.setdefault(rel, [])
                if lit not in bad[rel]:
                    bad[rel].append(lit)
    return bad


def main():
    bad = scan()
    for rel, lits in bad.items():
        print(rel)
        for lit in lits:
            print('   ' + lit[:80])
    if bad:
        print('FAIL: %d Hanzi literal(s) without a vi translation (add to vi.json or tools/vi_hanzi_allowlist.json)'
              % sum(len(v) for v in bad.values()), file=sys.stderr)
        return 1
    print('vi hanzi scan ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
