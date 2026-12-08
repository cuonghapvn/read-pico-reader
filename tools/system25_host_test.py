#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""vi profile wave 25: pure logic of main/app/system25.c (auto power-off tiers, recovery log line + rotation + tail,
battery time estimate) under ASan/UBSan, plus a file-level rotation run that mimics system25_store.c's append."""
from pathlib import Path
import subprocess, tempfile

R = Path(__file__).resolve().parents[1]
C = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "system25.h"

static void test_poweroff(void) {
    assert(!sys25_po_tier_valid(-1) && !sys25_po_tier_valid(6) && sys25_po_tier_valid(0) && sys25_po_tier_valid(5));
    assert(sys25_po_minutes(1) == 10 && sys25_po_minutes(2) == 30 && sys25_po_minutes(3) == 60 && sys25_po_minutes(4) == 120);
    assert(sys25_po_minutes(0) == 0 && sys25_po_minutes(5) == 0 && sys25_po_minutes(99) == 0);
    /* awake loop: default and "never" never fire; tiers fire exactly at the boundary, not before */
    assert(!sys25_po_due(10000000, 0, 0) && !sys25_po_due(10000000, 0, 5));
    assert(!sys25_po_due(599999, 0, 1) && sys25_po_due(600000, 0, 1));
    assert(!sys25_po_due(1799999, 0, 2) && sys25_po_due(1800000, 0, 2));
    assert(!sys25_po_due(3599999, 0, 3) && sys25_po_due(3600000, 0, 3));
    assert(!sys25_po_due(7199999, 0, 4) && sys25_po_due(7200000, 0, 4));
    assert(!sys25_po_due(100, 5000, 1));                       /* clock went backwards: no fire */
    assert(!sys25_po_due(600000, 0, 9) && !sys25_po_due(600000, 0, -1));
    /* sleep side: counted from the last interaction */
    assert(sys25_po_off_delay_us(0, 1000, 0) == -1);            /* default: keep upstream policy */
    assert(sys25_po_off_delay_us(5, 1000, 0) == 0);             /* never */
    assert(sys25_po_off_delay_us(1, 300000000, 0) == 600000000);                  /* unknown origin: from sleep start */
    assert(sys25_po_off_delay_us(1, 300000000, 100000000) == 600000000 - 200000000); /* 200 s awake already counted */
    assert(sys25_po_off_delay_us(1, 900000000, 100000000) == 1);                  /* already past: power off at once */
    assert(sys25_po_off_delay_us(4, 50, 100) == 7200000000LL);                    /* origin in the future: clamp */
    assert(sys25_po_off_delay_us(7, 50, 10) == -1);                               /* garbage tier: upstream */
}

static void test_log_format(void) {
    char b[300];
    /* 2026-12-09 05:03:07 UTC = 1796792587; local UTC+9 -> 14:03 */
    size_t n = sys25_log_format(b, sizeof b, 1796792587, 9 * 3600, SYS25_RST_PANIC, "panic pc=0x4201a2b4 exc=4 core=0 Instruction", 312, 41234, 1234567);
    assert(n == strlen(b) && b[n - 1] == '\n');
    assert(!strcmp(b, "2026-12-09 14:03 reset=panic up=312s heap_min=41234 psram_min=1234567 panic pc=0x4201a2b4 exc=4 core=0 Instruction\n"));
    n = sys25_log_format(b, sizeof b, 5, 9 * 3600, SYS25_RST_BROWNOUT, NULL, 0, 0, 0);
    assert(strstr(b, "chưa có giờ reset=brownout up=0s") == b && b[n - 1] == '\n');
    sys25_log_format(b, sizeof b, 1796792587, 0, SYS25_RST_TASK_WDT, "a\nb\r\tc\x01", 1, 2, 3);
    assert(strchr(b, '\n') == b + strlen(b) - 1);              /* the note cannot add a second line */
    assert(strstr(b, "a b  c ") != NULL);
    char longnote[500]; memset(longnote, 'x', sizeof longnote - 1); longnote[sizeof longnote - 1] = 0;
    n = sys25_log_format(b, sizeof b, 1796792587, 0, SYS25_RST_PANIC, longnote, 1, 2, 3);
    assert(n < SYS25_LOG_LINE_MAX && b[n - 1] == '\n' && strlen(b) == n);
    char small[16];
    n = sys25_log_format(small, sizeof small, 1796792587, 0, SYS25_RST_PANIC, "zzz", 1, 2, 3);
    assert(n <= sizeof small - 1 && small[n - 1] == '\n' && strlen(small) == n);  /* cap respected */
    assert(sys25_log_format(small, 1, 0, 0, SYS25_RST_PANIC, NULL, 0, 0, 0) == 0);
    assert(sys25_reset_abnormal(SYS25_RST_PANIC) && sys25_reset_abnormal(SYS25_RST_INT_WDT) && sys25_reset_abnormal(SYS25_RST_TASK_WDT) &&
           sys25_reset_abnormal(SYS25_RST_WDT) && sys25_reset_abnormal(SYS25_RST_BROWNOUT));
    assert(!sys25_reset_abnormal(SYS25_RST_NORMAL) && !sys25_reset_abnormal(SYS25_RST_OTHER));
}

static void test_rotation(const char *dir) {
    /* mimic system25_store.c log_append: plan, rotate to .old, append */
    char path[512], old[520];
    snprintf(path, sizeof path, "%s/recovery.log", dir); snprintf(old, sizeof old, "%s.old", path);
    size_t size = 0; int rotations = 0; char line[300];
    for (int i = 0; i < 2000; ++i) {
        size_t len = sys25_log_format(line, sizeof line, 1796792587 + i, 0, SYS25_RST_PANIC, "panic pc=0x42000000 exc=4 core=0 test", i, 40000, 1000000);
        if (sys25_log_plan(size, len) == SYS25_LOG_ROTATE) { remove(old); rename(path, old); size = 0; ++rotations; }
        FILE *f = fopen(path, "ab"); assert(f); assert(fwrite(line, 1, len, f) == len); fclose(f); size += len;
        assert(size <= SYS25_LOG_MAX_BYTES);
    }
    assert(rotations >= 2);
    FILE *f = fopen(path, "rb"); fseek(f, 0, SEEK_END); long real = ftell(f); fclose(f);
    assert((size_t)real == size);
    f = fopen(old, "rb"); assert(f); fseek(f, 0, SEEK_END); long oldsz = ftell(f); fclose(f);
    assert(oldsz > 60000 && oldsz <= 65536);                    /* the rotated file is nearly full, never over the cap */
    assert(sys25_log_plan(0, 100) == SYS25_LOG_APPEND && sys25_log_plan(65536, 1) == SYS25_LOG_ROTATE && sys25_log_plan(65535, 1) == SYS25_LOG_APPEND);
}

static void test_tail(void) {
    const char *t = "a\nbb\nccc\ndddd\n";
    size_t n = strlen(t);
    assert(sys25_log_tail_start(t, n, 1) == 9);                 /* "dddd\n" */
    assert(sys25_log_tail_start(t, n, 2) == 5 && sys25_log_tail_start(t, n, 3) == 2);
    assert(sys25_log_tail_start(t, n, 4) == 0 && sys25_log_tail_start(t, n, 99) == 0);
    const char *u = "a\nbb";                                    /* no trailing newline */
    assert(sys25_log_tail_start(u, 4, 1) == 2 && sys25_log_tail_start(u, 4, 2) == 0);
    assert(sys25_log_tail_start("", 0, 3) == 0 && sys25_log_tail_start(t, n, 0) == n && sys25_log_tail_start(NULL, 5, 3) == 5);
}

static void test_battery(void) {
    sys25_batt_sample_t d[3] = {{0, 80}, {1800, 79}, {3600, 77}};          /* 3 points in an hour */
    assert(sys25_batt_eta_min(d, 3, false) == 77 * 3600 / (3 * 60));      /* 1540 min */
    sys25_batt_sample_t c[2] = {{0, 50}, {1800, 60}};                      /* +10 in 30 min while charging */
    assert(sys25_batt_eta_min(c, 2, true) == 40 * 1800 / (10 * 60));       /* 120 min */
    assert(sys25_batt_eta_min(c, 2, false) == -1);                          /* going up while discharging: unknown */
    sys25_batt_sample_t shortspan[2] = {{0, 80}, {600, 78}};
    assert(sys25_batt_eta_min(shortspan, 2, false) == -1);                  /* under 15 minutes */
    sys25_batt_sample_t flat[2] = {{0, 80}, {7200, 79}};
    assert(sys25_batt_eta_min(flat, 2, false) == -1);                       /* under 2 points */
    assert(sys25_batt_eta_min(d, 1, false) == -1 && sys25_batt_eta_min(NULL, 5, false) == -1);
    sys25_batt_sample_t bad[2] = {{0, -1}, {3600, 50}};
    assert(sys25_batt_eta_min(bad, 2, true) == -1);
    sys25_batt_sample_t slow[2] = {{0, 100}, {1000000000LL, 98}};
    assert(sys25_batt_eta_min(slow, 2, false) == 99999);                    /* capped */
    char s[32];
    sys25_fmt_minutes(s, sizeof s, 200); assert(!strcmp(s, "3 giờ 20 phút"));
    sys25_fmt_minutes(s, sizeof s, 45); assert(!strcmp(s, "45 phút"));
    sys25_fmt_minutes(s, sizeof s, 60); assert(!strcmp(s, "1 giờ 00 phút"));
    sys25_fmt_minutes(s, sizeof s, -1); assert(!strcmp(s, "—"));
}

static void test_parse(void) {
    char b[300];
    size_t n = sys25_log_format(b, sizeof b, 1796792587, 9 * 3600, SYS25_RST_PANIC, "panic pc=0x4201a2b4 exc=4", 312, 41234, 1234567);
    sys25_log_entry_t e;
    assert(sys25_log_parse(b, n, &e));                          /* round trip, with the final newline */
    assert(!strcmp(e.when, "2026-12-09 14:03") && !strcmp(e.reset, "panic") && e.up_s == 312 && e.heap_min == 41234 &&
           e.psram_min == 1234567 && !strcmp(e.note, "panic pc=0x4201a2b4 exc=4"));
    n = sys25_log_format(b, sizeof b, 3, 0, SYS25_RST_BROWNOUT, NULL, 0, 0, 0);
    assert(sys25_log_parse(b, n - 1, &e) && !strcmp(e.when, "chưa có giờ") && !strcmp(e.reset, "brownout") && e.note[0] == 0);
    assert(!sys25_log_parse("garbage line", 12, &e) && !sys25_log_parse("", 0, &e) && !sys25_log_parse(NULL, 4, &e));
    assert(!sys25_log_parse(" reset=panic up=1s heap_min=1 psram_min=1", 41, &e));          /* empty date */
    assert(!sys25_log_parse("2026-12-09 reset=panic up=x", 27, &e));
    char big[400]; memset(big, 'a', sizeof big); assert(!sys25_log_parse(big, sizeof big, &e));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    test_poweroff(); test_log_format(); test_rotation(argv[1]); test_tail(); test_battery(); test_parse();
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        (d / 'logs').mkdir()
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', '-g', '-I' + str(R / 'main/app'), str(src),
                        str(R / 'main/app/system25.c'), '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't'), str(d / 'logs')], capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: system25 (power-off tiers + sleep delay from last input, recovery log line/rotation 64 KB/tail, battery estimate)')

if __name__ == '__main__':
    run()
