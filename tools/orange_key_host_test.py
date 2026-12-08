#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""vi profile wave 14: orange key. Runs upstream's real press classifier (components/metalio_hw/metalio_ai_key.c) and our
decision (main/app/orange_key.c) together: a long press yields exactly one LONG event and no SHORT on release, a short
press yields one SHORT, and the decision table (Home, ignore on Home, blocked navigation, editors) holds."""
from pathlib import Path
import re, subprocess, tempfile

R = Path(__file__).resolve().parents[1]
C = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
typedef int portMUX_TYPE;
enum {METALIO_AI_NONE, METALIO_AI_SHORT, METALIO_AI_LONG};
''' + re.sub(r'^#include.*\n', '', (R / 'components/metalio_hw/metalio_ai_key.c').read_text(), flags=re.M) + r'''
#include "orange_key.h"

/* Feed one 10 ms-sampled press of `hold_ms`, return the events it produced as a string (S/L). */
static void run(int start, int hold_ms, char *out) {
    int n = 0;
    for (int t = start; t <= start + hold_ms; t += 10) metalio_ai_sample(true, t);
    for (int t = start + hold_ms + 10; t <= start + hold_ms + 120; t += 10) metalio_ai_sample(false, t);
    int e; while ((e = metalio_take_ai())) out[n++] = e == METALIO_AI_LONG ? 'L' : 'S';
    out[n] = 0;
}

int main(void) {
    char ev[16];
    /* idle key released long enough to arm */
    for (int t = 0; t < 200; t += 10) metalio_ai_sample(false, t);
    run(1000, 150, ev);  assert(!strcmp(ev, "S"));                 /* short press: one short event */
    run(3000, 700, ev);  assert(!strcmp(ev, "L"));                 /* long press: one long event, no short on release */
    run(6000, 3000, ev); assert(!strcmp(ev, "L"));                 /* held very long: still a single long */
    run(11000, 150, ev); assert(!strcmp(ev, "S"));                 /* next short press works after a long one */

    orange_ctx_t c = {0};
    assert(orange_key_decide(ORANGE_EV_NONE, &c) == ORANGE_IGNORE);
    assert(orange_key_decide(ORANGE_EV_SHORT, &c) == ORANGE_PASS); /* short press stays upstream's action, everywhere */
    c = (orange_ctx_t){.at_home = true};
    assert(orange_key_decide(ORANGE_EV_SHORT, &c) == ORANGE_PASS);
    c = (orange_ctx_t){.keyboard_open = true, .fun_editing = true};
    assert(orange_key_decide(ORANGE_EV_SHORT, &c) == ORANGE_PASS);
    c = (orange_ctx_t){0};
    assert(orange_key_decide(ORANGE_EV_LONG, &c) == ORANGE_HOME);  /* reader, settings, files...: Home through on_exit */
    c = (orange_ctx_t){.at_home = true};
    assert(orange_key_decide(ORANGE_EV_LONG, &c) == ORANGE_MENU);  /* already Home: upstream action menu */
    c = (orange_ctx_t){.nav_blocked = true};
    assert(orange_key_decide(ORANGE_EV_LONG, &c) == ORANGE_IGNORE);/* OTA write etc. */
    c = (orange_ctx_t){.keyboard_open = true, .fun_editing = true};
    assert(orange_key_decide(ORANGE_EV_LONG, &c) == ORANGE_SAVE_HOME);
    c = (orange_ctx_t){.keyboard_open = true};
    assert(orange_key_decide(ORANGE_EV_LONG, &c) == ORANGE_IGNORE);/* other editor: Back would lose the text, stay */
    assert(orange_key_decide(ORANGE_EV_LONG, NULL) == ORANGE_IGNORE);
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(R / 'components/metalio_hw/include'),
                        '-I' + str(R / 'main/app'), str(src), str(R / 'main/app/orange_key.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=60, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: orange key (one short / one long event, no double fire, Home decision, ignore on Home / blocked / foreign editor, draft save in Tiện ích editor)')

if __name__ == '__main__':
    run()
