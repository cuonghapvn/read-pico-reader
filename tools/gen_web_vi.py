#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""vi profile wave 26: build the gzip that the vi firmware embeds as the device web page.
components/read_pico_transfer/upload_vi.html -> upload_vi.html.gz (deterministic: mtime 0, level 9).
Usage: python3 tools/gen_web_vi.py [--check]   (--check exits 1 when the committed .gz does not decompress to the html)"""
import gzip
import sys
from pathlib import Path

D = Path(__file__).resolve().parents[1] / 'components/read_pico_transfer'
SRC, OUT = D / 'upload_vi.html', D / 'upload_vi.html.gz'


def main(argv):
    html = SRC.read_bytes()
    if '--check' in argv:
        ok = OUT.is_file() and gzip.decompress(OUT.read_bytes()) == html
        print('upload_vi.html.gz is current' if ok else 'upload_vi.html.gz is stale: run python3 tools/gen_web_vi.py')
        return 0 if ok else 1
    OUT.write_bytes(gzip.compress(html, 9, mtime=0))
    print(f'{OUT.name}: {len(html)} -> {OUT.stat().st_size} bytes')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
