#!/usr/bin/env python3
"""vi profile wave 13: "Chữ to" switch. Under ASan/UBSan (a) the pure scaling/row math of main/ui/big_text.h: text sizes
grow by 25 % and stay capped, layout lengths scale only when on, the row list keeps pitch > card height, never has more
rows than the base layout, always at least one row, and rows*pitch fits the area for every base layout used by the
screens (notes 6x96/88 in 602 px, to-do 7x92/84 in 646, OPDS catalogs 5x120/104 in 640, OPDS feed 6x106/96 in 646,
vi-prefs cards 5x116/100 in 725); off is the base layout unchanged; (b) the saved byte in main/app/vi_prefs.c: the new
bit is bit 4, defaults stay (battery %, auto-capitalise) with big text OFF, an old stored value (bits 0..3 + 0x80) stays
valid and reads big text off, a stored value with the new bit reads on, and one bit never changes another."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent

MATH = r'''
#include <assert.h>
#include <stdio.h>
#include "big_text.h"

static void layout(int avail, int rows, int pitch, int h, int fewer) {
    big_rows_t off = big_rows(false, avail, rows, pitch, h);
    assert(off.rows == rows && off.pitch == pitch && off.h == h);
    big_rows_t on = big_rows(true, avail, rows, pitch, h);
    assert(on.pitch > pitch && on.h > h && on.h < on.pitch);
    assert(on.pitch - on.h == pitch - h);                 /* same gap between cards */
    assert(on.rows >= 1 && on.rows <= rows);
    assert(fewer ? on.rows < rows : on.rows == rows);   /* lists reflow to fewer rows */
    assert(on.rows * on.pitch <= avail || on.rows == 1);
    assert((on.rows + 1) * on.pitch > avail || on.rows == rows);  /* no row that would still fit is dropped */
}
int main(void) {
    assert(big_text_px(40) == 50 && big_text_px(28) == 35 && big_text_px(33) == 41 && big_text_px(1) == 1 && big_text_px(0) == 0);
    assert(big_text_px(52) == BIG_TEXT_MAX_PX && big_text_px(60) == BIG_TEXT_MAX_PX && big_text_px(100) == 125);   /* cap only for ordinary UI sizes */
    for (int px = 1; px < 46; ++px) assert(big_text_px(px) > px - 1 && big_text_px(px) <= BIG_TEXT_MAX_PX);
    assert(big_len(false, 92) == 92 && big_len(true, 92) == 115 && big_len(true, 0) == 0);
    layout(602, 6, 96, 88, 1);     /* Ghi chú list */
    layout(646, 7, 92, 84, 1);     /* Việc cần làm */
    layout(640, 5, 120, 104, 1);   /* OPDS catalogs */
    layout(646, 6, 106, 96, 1);    /* OPDS feed */
    layout(5 * 145, 5, 116, 100, 0);  /* vi prefs cards: all five must still be there */
    layout(6 * 125, 6, 100, 88, 0);   /* vi prefs cards since wave 23: six, pitch 125 big */
    layout(4 * 145, 4, 116, 100, 0);  /* OPDS add/edit form (wave 17): four fields still all there, pitch 145 */
    assert(big_rows(true, 4 * 145, 4, 116, 100).h == 129);
    assert(big_rows(true, 2 * 145, 2, 116, 100).rows == 2);  /* login form: two fields */
    big_rows_t tiny = big_rows(true, 10, 6, 96, 88);       /* absurdly small area: still one row */
    assert(tiny.rows == 1);
    big_rows_t prefs = big_rows(true, 5 * 145, 5, 116, 100);
    assert(prefs.rows == 5 && prefs.pitch == 145);
    puts("math ok");
    return 0;
}
'''

PREFS = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "vi_prefs.h"
#include "nvs.h"
static int g_have; static uint8_t g_raw, g_written;
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h) { (void)ns; (void)mode; *h = 1; return ESP_OK; }
esp_err_t nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *out) { (void)h; (void)k; if (!g_have) return 1; *out = g_raw; return ESP_OK; }
esp_err_t nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v) { (void)h; (void)k; g_written = v; return ESP_OK; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k) { (void)h; (void)k; return ESP_OK; }
int main(int argc, char **argv) {
    int mode = atoi(argv[1]);
    if (mode == 0) {                      /* nothing stored: defaults, big text off */
        assert(!vi_pref_get(VI_PREF_BIG_TEXT) && vi_pref_get(VI_PREF_BATTERY_PCT) && vi_pref_get(VI_PREF_AUTOCAP));
        assert(!vi_pref_get(VI_PREF_LUNAR) && !vi_pref_get(VI_PREF_PAGE_FRAME));
        assert(vi_pref_set(VI_PREF_BIG_TEXT, true) && vi_pref_get(VI_PREF_BIG_TEXT));
        assert(g_written == (0x80 | (1u << 1) | (1u << 2) | (1u << 4)));          /* only the new bit added, valid flag set */
        assert(vi_pref_set(VI_PREF_BIG_TEXT, false) && g_written == (0x80 | (1u << 1) | (1u << 2)));
    } else if (mode == 1) {               /* a wave 9/9b byte (bits 0..3, e.g. lunar + frame) stays valid, big text off */
        g_have = 1; g_raw = 0x80 | 0x01 | 0x08;
        assert(vi_pref_get(VI_PREF_LUNAR) && vi_pref_get(VI_PREF_PAGE_FRAME) && !vi_pref_get(VI_PREF_BATTERY_PCT) && !vi_pref_get(VI_PREF_BIG_TEXT));
        assert(vi_pref_set(VI_PREF_BIG_TEXT, true) && g_written == (0x80 | 0x01 | 0x08 | 0x10));
    } else if (mode == 2) {               /* the new bit stored: on, and the others unchanged by toggling it */
        g_have = 1; g_raw = 0x80 | 0x10 | 0x02;
        assert(vi_pref_get(VI_PREF_BIG_TEXT) && vi_pref_get(VI_PREF_BATTERY_PCT) && !vi_pref_get(VI_PREF_AUTOCAP));
        assert(vi_pref_set(VI_PREF_AUTOCAP, true) && g_written == (0x80 | 0x10 | 0x02 | 0x04));
    } else if (mode == 3) {               /* no valid flag (corrupt/other use of the key): defaults, big text off */
        g_have = 1; g_raw = 0x1f;
        assert(!vi_pref_get(VI_PREF_BIG_TEXT) && vi_pref_get(VI_PREF_AUTOCAP));
    }
    puts("prefs ok");
    return 0;
}
'''

NVS_H = '''#pragma once
#include <stdint.h>
typedef int esp_err_t; typedef int nvs_handle_t;
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND 0x1102
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k);
#define NVS_READONLY 0
#define NVS_READWRITE 1
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h);
esp_err_t nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *out);
esp_err_t nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v);
esp_err_t nvs_commit(nvs_handle_t h);
void nvs_close(nvs_handle_t h);
'''
CFG_H = '#pragma once\n#define KIIKO_BOARD_SETTINGS_NAMESPACE "metalio_s31"\n'


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f'FAIL {" ".join(map(str, cmd))}\n{r.stdout}{r.stderr}')


with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    (t / 'math.c').write_text(MATH)
    (t / 'prefs.c').write_text(PREFS)
    (t / 'nvs.h').write_text(NVS_H)
    (t / 'kiiko_board_config.h').write_text(CFG_H)
    flags = ['-std=c11', '-Wall', '-Werror', '-fsanitize=address,undefined', '-g']
    run(['cc', *flags, f'-I{ROOT}/main/ui', str(t / 'math.c'), '-o', str(t / 'math')])
    run([str(t / 'math')])
    run(['cc', *flags, f'-I{t}', f'-I{ROOT}/main/app', str(t / 'prefs.c'), str(ROOT / 'main/app/vi_prefs.c'), str(ROOT / 'main/app/reader_rotate.c'), '-o', str(t / 'prefs')])
    for mode in range(4):
        run([str(t / 'prefs'), str(mode)])
print('big_text host test ok')
