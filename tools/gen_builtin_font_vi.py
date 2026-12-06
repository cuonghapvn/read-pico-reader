#!/usr/bin/env python3
"""Build main/assets/vi/builtin.ttf (vi profile UI + default reading font): Noto Sans (OFL-1.1) at wght=500,
subset to Latin + Vietnamese + common punctuation. Needs fontTools+brotli (use a venv, not the repo).
Usage: gen_builtin_font_vi.py <NotoSans[wdth,wght].ttf from github.com/google/fonts/ofl/notosans>"""
import sys
from pathlib import Path
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools import subset

OUT = Path(__file__).resolve().parents[1] / 'main/assets/vi/builtin.ttf'
RANGES = [(0x20, 0x7E), (0xA0, 0x24F), (0x300, 0x36F), (0x1E00, 0x1EFF), (0x2000, 0x206F), (0x20AB, 0x20AC),
          (0x2190, 0x2199), (0x2212, 0x2212), (0x25A0, 0x25CF)]

def main(src):
    font = TTFont(src)
    font = instantiateVariableFont(font, {'wght': 500, 'wdth': 100})
    opts = subset.Options()
    opts.hinting = False; opts.layout_features = ['kern', 'mark', 'mkmk', 'ccmp', 'locl']
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]; opts.notdef_outline = True; opts.glyph_names = False
    opts.drop_tables += ['DSIG', 'STAT', 'meta']
    sub = subset.Subsetter(opts)
    sub.populate(unicodes=[c for a, b in RANGES for c in range(a, b + 1)])
    sub.subset(font)
    font.save(OUT)
    print(OUT, OUT.stat().st_size)

if __name__ == '__main__':
    main(sys.argv[1])
