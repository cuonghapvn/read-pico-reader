#!/usr/bin/env python3
"""vi profile wave 3: catalog coverage. Every Chinese UI literal in the source (tools/gen_ui_locale.py collect())
has a Vietnamese entry in vi.json, printf placeholders match, no Hanzi leaks into a translation (except the
preserved font/content names), and the generated vi catalog is current."""
import importlib.util, json, re
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('gen_ui_locale', ROOT / 'tools/gen_ui_locale.py')
g = importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
LOC = ROOT / 'components/kiiko_locale/locales'
vi = json.loads((LOC / 'vi.json').read_text()); en = json.loads((LOC / 'en.json').read_text())
preserved = set(json.loads((LOC / 'preserved-content.json').read_text()))
found = g.collect()
missing = sorted(set(found) - set(vi))
assert not missing, '%d UI strings without a vi translation, e.g. %r (%s)' % (len(missing), missing[0], found[missing[0]][0])
for zh, v in vi.items():
    assert g.signature(zh) == g.signature(v), ('placeholders differ', zh, v)
    assert v.strip() or zh in ('章',), ('empty translation', zh)
    if zh not in preserved:
        assert not g.CJK.search(v), ('Hanzi left in translation', zh, v)
assert set(en) <= set(vi)
inc = (ROOT / 'components/kiiko_locale/ui_locale_catalog_vi.inc').read_text()
assert inc.count('\n    {') == len(set(en) | set(vi)), 'ui_locale_catalog_vi.inc is stale: run python3 tools/gen_ui_locale.py --vi'
# the hard-coded English of onboarding/splash and the arrow glyphs have a profile branch
for f in ('main/apps/app_onboarding.c', 'boards/metalio47/src/main/app_main.c', 'main/apps/app_files.c'):
    text = (ROOT / f).read_text()
    assert 'KIIKO_VI_PROFILE' in text, f
print('PASS: vi catalog covers %d source strings (%d vi entries), placeholders match, no Hanzi leaks' % (len(found), len(vi)))
