#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""vi profile wave 25b: pure logic of main/app/keymap25.c (versioned blob encode/decode/migration, per-slot choices,
action -> effect dispatch table) under ASan/UBSan."""
from pathlib import Path
import subprocess, tempfile

R = Path(__file__).resolve().parents[1]
C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "keymap25.h"

static void test_blob(void) {
    km_map_t m, d; uint8_t b[KM_BLOB_MAX + 4];
    km_defaults(&m);
    for (int i = 0; i < KM_SLOTS; ++i) assert(m.action[i] == KM_DEFAULT);
    m.action[KM_SLOT_PAGE_UP] = KM_HOME; m.action[KM_SLOT_PAGE_DOWN] = KM_LIGHT; m.action[KM_SLOT_ORANGE] = KM_SLEEP;
    size_t n = km_encode(&m, b);
    assert(n == KM_BLOB_MAX && b[0] == 1 && b[1] == KM_SLOTS);
    assert(km_decode(b, n, &d) && !memcmp(&m, &d, sizeof m));
    /* empty / short / wrong version / bad checksum / wrong length -> defaults, false */
    assert(!km_decode(NULL, 0, &d) && d.action[0] == KM_DEFAULT);
    assert(!km_decode(b, 2, &d));
    uint8_t bad[KM_BLOB_MAX + 4]; memcpy(bad, b, n);
    bad[0] = 2; assert(!km_decode(bad, n, &d) && d.action[KM_SLOT_ORANGE] == KM_DEFAULT);
    memcpy(bad, b, n); bad[2] ^= 1; assert(!km_decode(bad, n, &d) && d.action[KM_SLOT_PAGE_UP] == KM_DEFAULT);
    assert(!km_decode(b, n + 1, &d) && !km_decode(b, n - 1, &d));
    /* migration: an older blob with 2 slots keeps the new slot at default (checksum built by hand) */
    uint8_t old[5] = {1, 2, KM_REFRESH, KM_NONE, 0}; unsigned s = 0; for (int i = 0; i < 4; ++i) s += old[i]; old[4] = (uint8_t)(s ^ 0xA5);
    assert(km_decode(old, 5, &d) && d.action[0] == KM_REFRESH && d.action[1] == KM_NONE && d.action[KM_SLOT_ORANGE] == KM_DEFAULT);
    /* a newer blob with 5 slots: extra ignored */
    uint8_t nw[8] = {1, 5, KM_HOME, KM_HOME, KM_HOME, 7, 7, 0}; s = 0; for (int i = 0; i < 7; ++i) s += nw[i]; nw[7] = (uint8_t)(s ^ 0xA5);
    assert(km_decode(nw, 8, &d) && d.action[2] == KM_HOME);
    /* out-of-range action value -> that slot default, others kept */
    uint8_t oor6[6] = {1, 3, 99, KM_HOME, KM_BACK, 0}; s = 0; for (int i = 0; i < 5; ++i) s += oor6[i]; oor6[5] = (uint8_t)(s ^ 0xA5);
    assert(km_decode(oor6, 6, &d) && d.action[0] == KM_DEFAULT && d.action[1] == KM_HOME && d.action[2] == KM_BACK);
    m.action[0] = 200; km_encode(&m, b); assert(km_decode(b, KM_BLOB_MAX, &d) && d.action[0] == KM_DEFAULT);   /* encode sanitises */
}

static void test_choices(void) {
    km_action_t l[KM_ACTION_COUNT];
    size_t n = km_choices(KM_SLOT_PAGE_UP, l, KM_ACTION_COUNT);
    assert(n > 3 && l[0] == KM_DEFAULT);
    for (size_t i = 0; i < n; ++i) assert(l[i] != KM_BACK && km_action_valid(l[i]));   /* page keys never "back" */
    n = km_choices(KM_SLOT_ORANGE, l, KM_ACTION_COUNT);
    int back = 0; for (size_t i = 0; i < n; ++i) back += l[i] == KM_BACK;
    assert(back == 1 && l[0] == KM_DEFAULT);
    assert(km_choices(KM_SLOT_ORANGE, l, 2) == 2);
}

static void test_dispatch(void) {
    km_ctx_t root = {false, 1, false, false}, home = {true, 0, false, false}, sub = {false, -1, false, true}, blocked = {false, 2, true, true};
    assert(km_dispatch(KM_DEFAULT, &root).effect == KME_PASS);
    assert(km_dispatch(KM_NONE, &root).effect == KME_NOOP);
    assert(km_dispatch(KM_HOME, &root).effect == KME_HOME && km_dispatch(KM_HOME, &home).effect == KME_NOOP);
    assert(km_dispatch(KM_BACK, &sub).effect == KME_BACK && km_dispatch(KM_BACK, &root).effect == KME_NOOP);
    km_result_t r = km_dispatch(KM_TAB_NEXT, &root); assert(r.effect == KME_TAB && r.tab == 2);
    r = km_dispatch(KM_TAB_PREV, &home); assert(r.effect == KME_TAB && r.tab == 3);          /* wraps */
    r = km_dispatch(KM_TAB_NEXT, &(km_ctx_t){false, 3, false, false}); assert(r.tab == 0);
    assert(km_dispatch(KM_TAB_NEXT, &sub).effect == KME_NOOP);                              /* sub page has no tab */
    assert(km_dispatch(KM_REFRESH, &sub).effect == KME_REFRESH && km_dispatch(KM_LIGHT, &sub).effect == KME_LIGHT);
    assert(km_dispatch(KM_SLEEP, &blocked).effect == KME_SLEEP);                             /* sleep is not navigation */
    assert(km_dispatch(KM_HOME, &blocked).effect == KME_NOOP && km_dispatch(KM_BACK, &blocked).effect == KME_NOOP &&
           km_dispatch(KM_TAB_PREV, &blocked).effect == KME_NOOP);
    assert(km_dispatch(-1, &root).effect == KME_NOOP && km_dispatch(KM_ACTION_COUNT, &root).effect == KME_NOOP);
}

int main(void) { test_blob(); test_choices(); test_dispatch(); puts("ok"); return 0; }
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(R / 'main/app'), str(src),
                        str(R / 'main/app/keymap25.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: keymap25 (versioned blob + migration, choices per slot, action dispatch table)')

if __name__ == '__main__':
    run()
