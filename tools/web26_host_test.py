#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""vi profile wave 26: phone web page. Compiles the pure settings core (main/web_vi/web_settings.c) and checks the strict
JSON parse / per-key validation / JSON output; checks that every control of the embedded page sends only values the core
accepts, that the page has 5 tabs and no external resources, that the committed gzip is current and small, and that the
device glue never touches stored credentials."""
from pathlib import Path
import gzip, json, re, subprocess, tempfile

R = Path(__file__).resolve().parents[1]
HTML = R / 'components/read_pico_transfer/upload_vi.html'
GZ = R / 'components/read_pico_transfer/upload_vi.html.gz'

C = r'''
#include <stdio.h>
#include <string.h>
#include "web_settings.h"
/* Each stdin line is a request body; print "<code> <key-name> <value>" for it. */
int main(void) {
    char line[512];
    while (fgets(line, sizeof line, stdin)) {
        size_t n = strlen(line);
        if (n && line[n - 1] == '\n') line[--n] = 0;
        wvs_cmd_t c = {0};
        int rc = wvs_parse(line, n, &c);
        if (rc == WVS_OK) printf("0 %s %d\n", wvs_name(c.key), c.value); else printf("%d - 0\n", rc);
    }
    int vals[WVS_COUNT]; for (int i = 0; i < WVS_COUNT; ++i) vals[i] = i + 1;
    char out[320]; size_t k = wvs_format(out, sizeof out, vals, 87, 1, 1);
    printf("FMT %zu %s\n", k, out);
    char tiny[40]; printf("TINY %zu\n", wvs_format(tiny, sizeof tiny, vals, 87, 1, 1));
    return 0;
}
'''


def run_core(bodies):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        (d / 't.c').write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(R / 'main/web_vi'), str(d / 't.c'),
                        str(R / 'main/web_vi/web_settings.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], input='\n'.join(bodies) + '\n', capture_output=True, text=True, timeout=60)
        assert res.returncode == 0, res.stderr[-3000:]
    lines = res.stdout.splitlines()
    return lines[:len(bodies)], lines[len(bodies):]


def body(key, value):
    return '{"key":"%s","value":%s}' % (key, value)


def run():
    # ---- accepted ----
    good = [
        (body('home', 4), 'home', 4), (body('home', 12), 'home', 12), (body('home', 0), 'home', 0),
        (body('shelf', 1), 'shelf', 1), (body('shelf', 6), 'shelf', 6), (body('font', 150), 'font', 150),
        (body('lock', 6), 'lock', 6), (body('noteframe', 3), 'noteframe', 3), (body('turn', 2), 'turn', 2),
        (body('frame', 4), 'frame', 4), (body('bigtext', 1), 'bigtext', 1), (body('lunar', 0), 'lunar', 0),
        (body('batt', 1), 'batt', 1), (body('kosync', 1), 'kosync', 1),
        ('{"value":2,"key":"shelf"}', 'shelf', 2),                      # member order is free
        ('  { "key" : "turn" ,\t"value" : 1 }\r', 'turn', 1),          # whitespace is free
    ]
    # ---- rejected: (body, expected code) 1 syntax, 2 unknown key, 3 bad value ----
    bad = [
        (body('home', 3), 3), (body('home', 13), 3), (body('shelf', 3), 3), (body('shelf', 4), 3), (body('shelf', 0), 3),
        (body('font', 105), 3), (body('font', 90), 3), (body('font', 210), 3), (body('lock', 3), 3), (body('lock', 7), 3),
        (body('noteframe', 4), 3), (body('turn', 3), 3), (body('frame', 5), 3), (body('bigtext', 2), 3),
        (body('kosync', 2), 3), (body('lunar', 99999), 3),
        (body('password', 1), 2), (body('kosync_user', 1), 2), (body('', 1), 2), (body('Home', 1), 2),
        (body('home', -1), 1), (body('home', '"4"'), 1), (body('home', '4.5'), 1), (body('home', 'true'), 1),
        (body('home', '123456'), 1), (body('home', ''), 1), (body('home', '04x'), 1),
        ('{"key":"home","value":4,"extra":1}', 1), ('{"key":"home"}', 1), ('{"value":4}', 1),
        ('{"key":"home","key":"shelf"}', 1), ('{"value":4,"value":5}', 1), ('{"key":"home","value":4}x', 1),
        ('{"key":"home","value":4}{', 1), ('[{"key":"home","value":4}]', 1), ('{"key":"ho\\u006de","value":4}', 1),
        ('{"key":"ho\\me","value":4}', 1), ('{"key":"home","value":4', 1), ('{"key":"home" "value":4}', 1),
        ('{"key":"home","value":4,}', 1), ('{}', 1), ('null', 1), ('x' * 200, 1),
        ('{"key":"home","value":4,"v":' + '1' * 90 + '}', 1),
    ]
    out, tail = run_core([b for b, _, _ in good] + [b for b, _ in bad])
    for (b, k, v), line in zip(good, out):
        assert line == '0 %s %d' % (k, v), (b, line)
    for (b, code), line in zip(bad, out[len(good):]):
        assert line.split()[0] == str(code), (b, code, line)
    # every font step the page slider can send, and every id that is not allowed
    steps = [body('font', v) for v in range(0, 260, 5)]
    o2, _ = run_core(steps)
    assert [int(l.split()[0]) == 0 for l in o2] == [v in range(100, 201, 10) for v in range(0, 260, 5)]

    # ---- JSON output ----
    fmt = next(l for l in tail if l.startswith('FMT '))
    n, text = fmt[4:].split(' ', 1)
    j = json.loads(text)
    assert int(n) == len(text) and j['home'] == 1 and j['kosync'] == 11 and j['battery'] == 87 and j['charging'] == 1 and j['wallpaper'] == 1
    assert set(j) == {'home', 'shelf', 'font', 'lock', 'noteframe', 'turn', 'frame', 'bigtext', 'lunar', 'batt', 'kosync',
                      'battery', 'charging', 'wallpaper'}
    assert 'TINY 0' in tail      # too small a buffer is an error, never a truncated string

    # ---- page: every option the page can send is accepted by the core ----
    page = HTML.read_text(encoding='utf-8')
    g = page[page.index('const G={'):page.index('function build()')]
    sent = []
    for m in re.finditer(r"\['([a-z]+)','[^']*',(\[\[.*?\]\]|\[\d+,\d+,\d+\]|null)", g):
        key, opts = m.group(1), m.group(2)
        if opts == 'null':
            sent += [(key, 0), (key, 1)]
        elif opts.startswith('[['):
            sent += [(key, int(v)) for v in re.findall(r'\[(\d+),', opts)]
        else:
            lo, hi, st = map(int, re.findall(r'\d+', opts))
            sent += [(key, v) for v in range(lo, hi + 1, st)]
    keys = {k for k, _ in sent}
    assert keys == {'home', 'shelf', 'font', 'lock', 'noteframe', 'turn', 'frame', 'bigtext', 'lunar', 'batt', 'kosync'}, keys
    res, _ = run_core([body(k, v) for k, v in sent])
    assert all(l.startswith('0 ') for l in res), [s for s, l in zip(sent, res) if not l.startswith('0 ')]
    assert len(sent) >= 40

    # ---- page hygiene ----
    assert page.count('role="tab"') == 5 and page.count('role="tabpanel"') == 5
    for label in ('Máy', 'Sách', 'Giao diện', 'Màn chờ', 'Cài đặt'):
        assert '>%s</button>' % label in page, label
    assert not re.search(r'https?://|<script[^>]+src|@import|<link\b|innerHTML|eval\(|document\.write', page)
    assert '<meta name="viewport"' in page and 'prefers-color-scheme:dark' in page
    assert re.search(r'button\{min-height:44px;min-width:44px', page)               # 44 px touch targets
    assert 'aria-live' in page and 'role="status"' in page and 'aria-label' in page
    assert not re.search(r'[一-鿿]', page)                                  # no stray upstream (Chinese) text
    for endpoint in ("'/settings'", "'/info'", "'/books", "'/files'", "'/upload'", "'/font-upload'", "'/image-upload", "'/signature'"):
        assert endpoint in page, endpoint
    assert 'password' not in page.lower() and 'kosync_' not in page

    # ---- embedded gzip is current and small ----
    assert gzip.decompress(GZ.read_bytes()) == HTML.read_bytes(), 'run python3 tools/gen_web_vi.py'
    assert GZ.stat().st_size <= 16 * 1024, GZ.stat().st_size

    # ---- glue/handler safety ----
    glue = (R / 'main/web_vi/web_settings_apply.c').read_text()
    assert 'kosync_store_auto_get' in glue and 'kosync_store_auto_set' in glue
    assert not re.search(r'kosync_store_(load|get_|credentials|md5)|password|passwd', glue)
    assert glue.count('app_settings_set_') >= 4          # setters of the on-device settings, not raw NVS writes
    assert 'nvs_' not in glue
    tr = (R / 'components/read_pico_transfer/read_pico_transfer.c').read_text()
    assert tr.count('.uri = "/settings"') == 2 and 'management_request(req)' in tr[tr.index('static esp_err_t settings_handler'):]
    seg = tr[tr.index('static esp_err_t settings_handler'):][:1500]
    assert 'application/json' in seg and 'WVS_BODY_MAX' in seg and 'wvs_parse' in seg
    cm = (R / 'components/read_pico_transfer/CMakeLists.txt').read_text()
    assert 'EMBED_FILES "upload_vi.html.gz"' in cm and 'EMBED_TXTFILES "upload.html"' in cm
    print('PASS: web26 (strict parse + per-key allow-lists, %d page values accepted, 5 tabs, no external resources, '
          'gzip %d B from %d B, glue without credentials)' % (len(sent), GZ.stat().st_size, HTML.stat().st_size))


if __name__ == '__main__':
    run()
