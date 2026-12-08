#!/usr/bin/env python3
"""vi profile: embedded Hanzi font/display-test are not embedded, pinyin dictionary is not linked, CJK degrades safely; default stays OFF."""
import re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
main = (ROOT / 'main/CMakeLists.txt').read_text()
# the S31 branch embeds the resource files only when the profile is off
s31 = main
assert 'EMBED_FILES ${kiiko_embed_files}' in s31
assert re.search(r'else\(\)\s*set\(kiiko_embed_files "assets/builtin.ttf" "assets/ui-hanzi.bin" "assets/display-test.png"\)', s31)
assert 'set(kiiko_embed_files "assets/vi/builtin.ttf" "assets/vi/ui.ttf")' in s31  # vi: Noto Sans reading subset + Be Vietnam Pro UI subset (wave 18)
assert 'option(METALIO_VI_PROFILE' in (ROOT / 'CMakeLists.txt').read_text() and 'METALIO_VI_PROFILE "' in (ROOT / 'CMakeLists.txt').read_text()
build = (ROOT / 'tools/build_firmware.py').read_text()
assert "'--vi-profile', action='store_true'" in build  # store_true: default OFF
assert "'-DMETALIO_VI_PROFILE=' + ('ON' if board == 'metalio47' and getattr(args, 'vi_profile', False) else 'OFF')" in build
assert '--vi-profile' in (ROOT / 'hq/build.sh').read_text()

test = r'''
#include "read_pico_search.h"
#include <assert.h>
#include <string.h>
int main(void) {
    assert(read_pico_search_match("Truyen Kieu.epub", "kieu"));
    assert(read_pico_search_match("我的书.txt", "我的"));        /* literal CJK still works */
    assert(!read_pico_search_match("我的书.txt", "wode"));       /* pinyin is gone, no crash */
    assert(!read_pico_search_match("\xff\xfe", "a"));            /* invalid UTF-8 still rejected */
    assert(read_pico_search_syllable(0) == NULL);
    uint32_t cp[4]; assert(read_pico_search_candidates("shi", cp, 4, 0) == 0);
    assert(read_pico_name_compare("book2", "book10") < 0);       /* natural order kept */
    assert(read_pico_name_compare("a", "我") < 0 && read_pico_name_compare("我", "我") == 0);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    c = Path(d) / 't.c'; c.write_text(test)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-DKIIKO_VI_PROFILE=1', '-DKIIKO_BOARD_METALIO47=1',
                    '-I' + str(ROOT / 'components/read_pico_search/include'), str(c),
                    str(ROOT / 'components/read_pico_search/read_pico_search.c'), '-o', str(Path(d) / 't')], check=True)
    subprocess.run([str(Path(d) / 't')], check=True)
print('PASS: vi profile drops Hanzi font/display-test/pinyin dictionary, CJK degrades to literal search; default OFF')
