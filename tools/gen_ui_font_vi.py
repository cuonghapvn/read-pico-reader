#!/usr/bin/env python3
"""Build main/assets/vi/ui.ttf (vi profile UI font only; the reading font stays builtin.ttf = Noto Sans):
Be Vietnam Pro Medium (SIL OFL-1.1, github.com/bettergui/BeVietnamPro, v1.002), subset to Latin + Vietnamese +
common punctuation (same ranges as gen_builtin_font_vi.py). Needs fontTools+brotli (use a venv, not the repo).
Usage: gen_ui_font_vi.py <BeVietnamPro-Medium.ttf>"""
import sys
from pathlib import Path
from fontTools.ttLib import TTFont
from fontTools import subset

OUT = Path(__file__).resolve().parents[1] / 'main/assets/vi/ui.ttf'
RANGES = [(0x20, 0x7E), (0xA0, 0x24F), (0x300, 0x36F), (0x1E00, 0x1EFF), (0x2000, 0x206F), (0x20AB, 0x20AC),
          (0x2190, 0x2199), (0x2212, 0x2212), (0x25A0, 0x25CF)]

def main(src):
    font = TTFont(src)
    opts = subset.Options()
    opts.hinting = False; opts.layout_features = ['kern', 'mark', 'mkmk', 'ccmp', 'locl']
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]; opts.notdef_outline = True; opts.glyph_names = False
    opts.drop_tables += ['DSIG', 'STAT', 'meta', 'gasp']
    sub = subset.Subsetter(opts)
    sub.populate(unicodes=[c for a, b in RANGES for c in range(a, b + 1)])
    sub.subset(font)
    font.save(OUT)
    print(OUT, OUT.stat().st_size)

if __name__ == '__main__':
    main(sys.argv[1])
