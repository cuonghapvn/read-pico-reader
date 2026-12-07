#!/usr/bin/env python3
"""vi profile wave 8: reading-habit log (main/fun/streak.c) under ASan/UBSan: local-day split at UTC+9 midnight, current
streak across month/year/leap-day boundaries, "today not read yet" keeps yesterday's run, minute thresholds 1/5/10/15/30,
gaps, record vs current, window shift/saturation/too-old days, merge with the NVS ring by max, week (Sunday first) and month
calendar, heat levels and the 24-week grid, totals, framing + TF round trip (.bak fallback), and the file written by
tools/simulator/seed_streak.py loads in C with the exact payload size."""
import subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FUN = ROOT / 'main/fun'
sys.path.insert(0, str(ROOT / 'tools/simulator'))
import seed_streak

C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fun_blob.h"
#include "fun_store.h"
#include "streak.h"

#define OFF (9 * 3600)
static int32_t D(int y, int m, int d) { return fun_days_from_civil(y, m, d); }
static streak_log_t *fresh(void) { static streak_log_t l; streak_init(&l); return &l; }
static void read_days(streak_log_t *l, int32_t first, int n, int minutes) { for (int i = 0; i < n; ++i) assert(streak_add(l, first + i, (uint32_t)minutes * 60)); }

static void test_day_split(void) {
    int64_t midnight_utc = (int64_t)D(2026, 12, 31) * 86400;
    assert(fun_local_day(midnight_utc + 14 * 3600 + 59 * 60 + 59, OFF) == D(2026, 12, 31));      /* 23:59:59 in Japan */
    assert(fun_local_day(midnight_utc + 15 * 3600, OFF) == D(2027, 1, 1));                        /* 00:00:00 next day in Japan */
    assert(fun_local_day(midnight_utc, OFF) == D(2026, 12, 31));                                  /* UTC midnight is 09:00 local, same day */
    assert(fun_local_day(midnight_utc - 1, OFF) == D(2026, 12, 31));
    assert(fun_local_day(midnight_utc - 9 * 3600 - 1, OFF) == D(2026, 12, 30));
    /* a reading that crosses local midnight is split by the caller into two days; the log keeps both */
    streak_log_t *l = fresh();
    assert(streak_add(l, D(2026, 12, 31), 120) && streak_add(l, D(2027, 1, 1), 180));
    assert(streak_seconds(l, D(2026, 12, 31)) == 120 && streak_seconds(l, D(2027, 1, 1)) == 180);
}

static void test_streak_boundaries(void) {
    streak_log_t *l = fresh();                                       /* Dec 29 2026 .. Jan 2 2027 = 5 days across the year */
    read_days(l, D(2026, 12, 29), 5, 6);
    assert(streak_current(l, D(2027, 1, 2)) == 5 && streak_record(l, D(2027, 1, 2)) == 5);
    l = fresh();                                                      /* Jan 30 .. Mar 2 2028: month ends, leap day, 33 days */
    read_days(l, D(2028, 1, 30), 33, 5);
    assert(streak_current(l, D(2028, 3, 1)) == 32 && streak_current(l, D(2028, 3, 2)) == 33);
    assert(D(2028, 3, 1) - D(2028, 2, 28) == 2);                      /* Feb 29 2028 exists */
    l = fresh();                                                      /* no leap day in 2027: Feb 28 -> Mar 1 are adjacent */
    read_days(l, D(2027, 2, 27), 3, 5);
    assert(streak_current(l, D(2027, 3, 1)) == 3);
}

static void test_today_rules(void) {
    streak_log_t *l = fresh();
    int32_t t = D(2026, 12, 8);
    read_days(l, t - 3, 3, 10);                                       /* yesterday and 2 days before; today not read yet */
    assert(streak_current(l, t) == 3);                                /* not broken until midnight */
    assert(streak_add(l, t, 4 * 60) && streak_current(l, t) == 3);    /* 4 minutes: below the 5-minute default, still 3 */
    assert(streak_add(l, t, 60) && streak_current(l, t) == 4);        /* now 5 minutes */
    assert(streak_current(l, t + 1) == 4 && streak_current(l, t + 2) == 0);   /* a whole missed day breaks it */
    assert(streak_current(fresh(), t) == 0 && streak_record(fresh(), t) == 0);
}

static void test_threshold(void) {
    streak_log_t *l = fresh();
    int32_t t = D(2026, 12, 8);
    const int mins[6] = {1, 4, 5, 9, 10, 29};
    for (int i = 0; i < 6; ++i) streak_add(l, t - 5 + i, (uint32_t)mins[i] * 60 + 59);
    const int want_count[5] = {6, 4, 2, 1, 0};                        /* thresholds 1 5 10 15 30; every day has 59 extra seconds */
    const int want_streak[5] = {6, 4, 2, 1, 0};                       /* ... and today read 29 min 59 s: below 30 */
    assert(streak_threshold_minutes(l) == 5);                         /* default */
    for (int i = 0; i < 5; ++i) {
        assert(streak_set_threshold_index(l, i) && streak_threshold_minutes(l) == streak_threshold_choices()[i]);
        int n = 0; for (int k = 0; k < 6; ++k) n += streak_day_counts(l, t - 5 + k);
        assert(n == want_count[i] && streak_current(l, t) == want_streak[i] && streak_record(l, t) == want_streak[i]);
    }
    assert(streak_set_threshold_index(l, 4) && streak_current(l, t) == 0);
    assert(!streak_set_threshold_index(l, 5) && !streak_set_threshold_index(l, -1) && l->threshold_idx == 4);
    assert(streak_goal_index(20) == 1 && streak_goal_index(45) == 3 && streak_goal_index(25) == -1);
}

static void test_record_and_gaps(void) {
    streak_log_t *l = fresh();
    int32_t t = D(2026, 12, 8);
    read_days(l, t - 100, 20, 6);                                     /* old record of 20 */
    read_days(l, t - 70, 5, 6);                                       /* a run of 5 */
    read_days(l, t - 3, 4, 6);                                        /* current 4 (t-3 .. t) */
    assert(streak_record(l, t) == 20 && streak_current(l, t) == 4);
    read_days(l, t - 80, 10, 6);                                      /* fills t-80..t-71: joins 20 + 10 + 5 */
    assert(streak_record(l, t) == 35 && streak_current(l, t) == 4);
    streak_log_t *g = fresh();
    streak_add(g, t - 2, 6 * 60); streak_add(g, t, 6 * 60);           /* gap day in the middle */
    assert(streak_current(g, t) == 1 && streak_record(g, t) == 1);
    streak_add(g, t + 3, 600);                                        /* a day after "today" must not count */
    assert(streak_record(g, t) == 1);
}

static void test_window(void) {
    streak_log_t *l = fresh();
    assert(!streak_add(l, 0, 5) && !streak_add(l, -3, 5) && l->last == 0);
    int32_t t = D(2026, 12, 8);
    assert(streak_add(l, t, 100) && streak_add(l, t, 70000) && streak_seconds(l, t) == 65535);   /* saturates, never wraps */
    assert(streak_add(l, t + 5, 60) && l->last == t + 5 && streak_seconds(l, t) == 65535 && streak_seconds(l, t + 5) == 60);
    assert(streak_seconds(l, t + 6) == 0 && streak_seconds(l, t - STREAK_DAYS) == 0);
    assert(!streak_add(l, t + 5 - STREAK_DAYS, 10));                  /* just outside the window */
    assert(streak_add(l, t + 5 - (STREAK_DAYS - 1), 10) && streak_seconds(l, t + 5 - (STREAK_DAYS - 1)) == 10);
    assert(streak_add(l, t + 5 + STREAK_DAYS + 7, 30) && streak_seconds(l, t) == 0 && streak_seconds(l, t + 5 + STREAK_DAYS + 7) == 30);   /* a jump of > 6 years clears */
    /* merge with the NVS ring: max, never lower, never add */
    l = fresh();
    streak_add(l, t, 100);
    assert(streak_raise(l, t, 60) && streak_seconds(l, t) == 100);
    assert(streak_raise(l, t, 250) && streak_seconds(l, t) == 250);
    assert(streak_raise(l, t - 3, 90) && streak_seconds(l, t - 3) == 90);
    assert(streak_raise(l, t, 100000) && streak_seconds(l, t) == 65535);
}

static void test_week_month(void) {
    uint16_t m[7]; bool f[7];
    streak_log_t *l = fresh();
    int32_t sun = D(2026, 12, 6);                                     /* a Sunday */
    assert(fun_weekday(sun) == 0 && fun_weekday(D(2026, 12, 12)) == 6);
    for (int i = 0; i < 7; ++i) streak_add(l, sun + i, (uint32_t)(i + 1) * 60 + 30);
    streak_week(l, sun + 3, m, f);                                    /* Wednesday: CN T2 T3 T4 shown, T5..T7 future */
    assert(m[0] == 1 && m[1] == 2 && m[2] == 3 && m[3] == 4 && !f[3] && f[4] && f[6] && m[4] == 0 && m[6] == 0);
    streak_week(l, sun, m, f); assert(!f[0] && f[1] && m[0] == 1);
    streak_week(l, sun + 6, m, f); assert(!f[6] && m[6] == 7);
    streak_week(l, D(2027, 1, 1), m, f);                              /* Fri Jan 1 2027: week starts Sun Dec 27 2026 */
    assert(fun_weekday(D(2027, 1, 1)) == 5 && !f[5] && f[6]);
    int first_wd, days; uint32_t marks;
    l = fresh();
    streak_add(l, D(2028, 2, 1), 600); streak_add(l, D(2028, 2, 29), 600); streak_add(l, D(2028, 2, 2), 120);
    streak_month(l, 2028, 2, D(2028, 3, 5), &first_wd, &days, &marks);
    assert(days == 29 && first_wd == 2 && marks == ((1u << 0) | (1u << 28)));               /* Feb 1 2028 was a Tuesday; the 2-minute day is not marked */
    streak_month(l, 2028, 2, D(2028, 2, 15), &first_wd, &days, &marks);
    assert(marks == 1u);                                              /* a day after today is never marked */
    assert(streak_days_in_month(2027, 2) == 28 && streak_days_in_month(2100, 2) == 28 && streak_days_in_month(2000, 2) == 29 && streak_days_in_month(2026, 12) == 31 && streak_days_in_month(2026, 13) == 0);
}

static void test_heat(void) {
    assert(streak_heat_level(0, 20) == 0 && streak_heat_level(59, 20) == 0 && streak_heat_level(60, 20) == 1);
    assert(streak_heat_level(9 * 60 + 59, 20) == 1 && streak_heat_level(10 * 60, 20) == 2 && streak_heat_level(19 * 60 + 59, 20) == 2);
    assert(streak_heat_level(20 * 60, 20) == 3 && streak_heat_level(600 * 60, 20) == 3 && streak_heat_level(60, 10) == 1);
    int32_t t = D(2026, 12, 8);                                       /* a Tuesday */
    assert(streak_heat_day(t, 23, fun_weekday(t)) == t);
    assert(streak_heat_day(t, 23, 0) == t - 2 && streak_heat_day(t, 0, 0) == t - 2 - 23 * 7);
    assert(fun_weekday(streak_heat_day(t, 5, 0)) == 0 && fun_weekday(streak_heat_day(t, 5, 6)) == 6);
    streak_log_t *l = fresh();
    streak_add(l, t, 12 * 60); streak_add(l, t - 1, 30 * 60); streak_add(l, t - 168, 99 * 60);   /* t-168 is outside the 24 columns */
    streak_add(l, streak_heat_day(t, 0, 0), 6 * 60);                  /* first visible cell */
    uint32_t total; int n;
    streak_heat_totals(l, t, &total, &n);
    assert(total == 12 + 30 + 6 && n == 3);
}

static void test_store(const char *dir, const char *seed) {
    streak_log_t *l = fresh();
    int32_t t = D(2026, 12, 8);
    read_days(l, t - 10, 11, 11); streak_set_threshold_index(l, 2);
    assert(sizeof(streak_log_t) == 8 + 2 * STREAK_DAYS);
    assert(fun_store_save_in(dir, "days", STREAK_MAGIC, STREAK_VERSION, l, sizeof *l));
    static streak_log_t r;
    assert(fun_store_load_in(dir, "days", STREAK_MAGIC, STREAK_VERSION, &r, sizeof r) && !memcmp(&r, l, sizeof r));
    assert(streak_threshold_minutes(&r) == 10 && streak_current(&r, t) == 11);
    streak_add(l, t, 60);                                             /* second save: the first becomes .bak */
    assert(fun_store_save_in(dir, "days", STREAK_MAGIC, STREAK_VERSION, l, sizeof *l));
    char path[400]; snprintf(path, sizeof path, "%s/days.bin", dir);
    FILE *f = fopen(path, "r+b"); assert(f); fseek(f, 100, SEEK_SET); int c = fgetc(f); fseek(f, 100, SEEK_SET); fputc(c ^ 1, f); fclose(f);   /* bit flip */
    memset(&r, 0, sizeof r);
    assert(fun_store_load_in(dir, "days", STREAK_MAGIC, STREAK_VERSION, &r, sizeof r) && streak_seconds(&r, t) == 11 * 60);   /* .bak = older save */
    assert(!fun_store_load_in(dir, "days", STREAK_MAGIC, STREAK_VERSION + 1, &r, sizeof r));                                 /* version bump ignores old files */
    assert(!fun_store_load_in(dir, "nope", STREAK_MAGIC, STREAK_VERSION, &r, sizeof r));
    /* the file written by tools/simulator/seed_streak.py */
    char sdir[400]; snprintf(sdir, sizeof sdir, "%s", seed);
    memset(&r, 0, sizeof r);
    assert(fun_store_load_in(sdir, "days", STREAK_MAGIC, STREAK_VERSION, &r, sizeof r));
    int32_t today = r.last;
    assert(streak_seconds(&r, today) == 12 * 60 && streak_current(&r, today) == 12 && streak_record(&r, today) == 31);
    assert(streak_set_threshold_index(&r, 4) && streak_current(&r, today) < 12);
}

int main(int argc, char **argv) {
    (void)argc;
    test_day_split(); test_streak_boundaries(); test_today_rules(); test_threshold(); test_record_and_gaps();
    test_window(); test_week_month(); test_heat(); test_store(argv[1], argv[2]);
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        seed = d / 'seed'; seed.mkdir()
        today = (seed_streak.datetime.date(2026, 12, 8) - seed_streak.datetime.date(1970, 1, 1)).days
        (seed / 'days.bin').write_bytes(seed_streak.pack(today, seed_streak.demo(today, 12), 1))
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(FUN), str(src), str(FUN / 'streak.c'), str(FUN / 'fun_blob.c'), str(FUN / 'fun_store.c'),
                        '-o', str(d / 't')], check=True)
        work = d / 'work'; work.mkdir()
        res = subprocess.run([str(d / 't'), str(work), str(seed)], capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: reading-habit log (UTC+9 day split, streak across month/year/leap day, today rule, thresholds, gaps/record, window + merge, week/month, heat grid, framing + .bak, Python seed file)')

if __name__ == '__main__':
    run()
