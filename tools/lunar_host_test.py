#!/usr/bin/env python3
"""vi profile wave 9: Vietnamese lunar calendar (main/app/lunar_vi.c). The C code (Ho Ngoc Duc's offset method, timezone 7)
is compiled with ASan/UBSan and compared, for every day 1990..2110, with a second implementation written here in a
different way (list of new-moon days + major-term test, no a11/b11 offsets, date arithmetic from Python's calendar).
Also pins known facts: Tet dates 2020..2029, leap months (2020 = 4, 2023 = 2, 2025 = 6, 2028 = 5), month lengths 29/30,
12 or 13 months per lunar year with a leap month exactly in the 13-month years, the short/full text, and that the
status-bar date really uses timezone 7 (the same new moon is a different day in UTC+9)."""
import math, subprocess, sys, tempfile
from datetime import date, timedelta
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent

C = r'''
#include <stdio.h>
#include "lunar_vi.h"
int main(int argc, char **argv) {
    int d, m, y; char s[64];
    while (scanf("%d %d %d", &d, &m, &y) == 3) {
        lunar_date_t l = lunar_vi_from_solar(d, m, y);
        lunar_vi_short(&l, s, sizeof(s)); printf("%d %d %d %d|%s|", l.day, l.month, l.year, l.leap, s);
        lunar_vi_full(&l, s, sizeof(s)); printf("%s\n", s);
    }
    char tiny[4]; lunar_date_t l = lunar_vi_from_solar(1, 2, 2026); lunar_vi_short(&l, tiny, sizeof(tiny)); printf("tiny=%s\n", tiny);
    l = lunar_vi_from_solar(1, 1, 1800); printf("out %d\n", l.day);
    return 0;
}
'''

# ---- reference implementation (independent logic) ----
DR = math.pi / 180
def jdn(d): return d.toordinal() + 1721425
def new_moon(k):
    T = k / 1236.85; T2 = T * T; T3 = T2 * T
    j = 2415020.75933 + 29.53058868 * k + 0.0001178 * T2 - 0.000000155 * T3
    j += 0.00033 * math.sin((166.56 + 132.87 * T - 0.009173 * T2) * DR)
    M = 359.2242 + 29.10535608 * k - 0.0000333 * T2 - 0.00000347 * T3
    Mp = 306.0253 + 385.81691806 * k + 0.0107306 * T2 + 0.00001236 * T3
    F = 21.2964 + 390.67050646 * k - 0.0016528 * T2 - 0.00000239 * T3
    s = lambda a: math.sin(a * DR)
    c = (0.1734 - 0.000393 * T) * s(M) + 0.0021 * s(2 * M) - 0.4068 * s(Mp) + 0.0161 * s(2 * Mp) - 0.0004 * s(3 * Mp)
    c += 0.0104 * s(2 * F) - 0.0051 * s(M + Mp) - 0.0074 * s(M - Mp) + 0.0004 * s(2 * F + M)
    c -= 0.0004 * s(2 * F - M) + 0.0006 * s(2 * F + Mp)
    c += 0.0010 * s(2 * F - Mp) + 0.0005 * s(2 * Mp + M)
    dt = (0.001 + 0.000839 * T + 0.0002261 * T2 - 0.00000845 * T3 - 0.000000081 * T * T3) if T < -11 else (-0.000278 + 0.000265 * T + 0.000262 * T2)
    return j + c - dt
def start_day(k, tz=7): return math.floor(new_moon(k) + 0.5 + tz / 24)
def sector(day, tz=7):
    T = (day - 2451545.5 - tz / 24) / 36525; T2 = T * T
    M = 357.52910 + 35999.05030 * T - 0.0001559 * T2 - 0.00000048 * T * T2
    L0 = 280.46645 + 36000.76983 * T + 0.0003032 * T2
    L = L0 + (1.914600 - 0.004817 * T - 0.000014 * T2) * math.sin(DR * M) + (0.019993 - 0.000101 * T) * math.sin(DR * 2 * M) + 0.000290 * math.sin(DR * 3 * M)
    return int((L % 360) // 30)

_months = {}
def months_of(first_year, last_year):
    """[(start_jdn, next_start_jdn)] new-moon months covering Nov first_year .. Mar last_year+1."""
    key = (first_year, last_year)
    if key not in _months:
        k0 = int((jdn(date(first_year, 10, 1)) - 2415021.077) / 29.530588853) - 1
        k1 = int((jdn(date(last_year + 1, 4, 1)) - 2415021.077) / 29.530588853) + 1
        starts = [start_day(k) for k in range(k0, k1 + 1)]
        _months[key] = list(zip(starts, starts[1:]))
    return _months[key]
def has_major_term(m): return sector(m[0]) != sector(m[1])  # the sun changes 30-degree sector inside the month
def solstice_month(ms, year):
    """index of the month (in ms) that holds the winter solstice of `year` = the one starting before the sun enters sector 9."""
    for i, m in enumerate(ms):
        if sector(m[0]) < 9 <= sector(m[1]) and m[1] > jdn(date(year, 11, 1)) and m[0] <= jdn(date(year, 12, 31)):
            return i
    raise AssertionError(year)
def ref(d):
    """(day, month, year, leap) of solar date d."""
    jd = jdn(d)
    ms = months_of(d.year - 1, d.year + 1)
    for y in (d.year - 1, d.year):
        a, b = solstice_month(ms, y), solstice_month(ms, y + 1)
        if ms[a][0] <= jd < ms[b][0]:
            run = ms[a:b]
            leap_i = next((i for i, m in enumerate(run) if not has_major_term(m)), None) if len(run) == 13 else None
            nums, n = [], 11
            for i in range(len(run)):
                if i == leap_i: nums.append((nums[-1][0], True)); continue
                nums.append((n, False)); n = n % 12 + 1
            i = next(i for i, m in enumerate(run) if m[0] <= jd < m[1])
            first_new_year = next(j for j, (num, lp) in enumerate(nums) if num == 1 and not lp)
            return jd - run[i][0] + 1, nums[i][0], y if i < first_new_year else y + 1, nums[i][1]
    raise AssertionError(d)

CAN = ["Giáp", "Ất", "Bính", "Đinh", "Mậu", "Kỷ", "Canh", "Tân", "Nhâm", "Quý"]
CHI = ["Tý", "Sửu", "Dần", "Mão", "Thìn", "Tỵ", "Ngọ", "Mùi", "Thân", "Dậu", "Tuất", "Hợi"]

def main():
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / 'h.c'; exe = Path(tmp) / 'h'
        src.write_text(C)
        subprocess.run(['cc', '-O1', '-g', '-fsanitize=address,undefined', '-I', str(ROOT / 'main/app'), str(src),
                        str(ROOT / 'main/app/lunar_vi.c'), '-lm', '-o', str(exe)], check=True)
        days = [date(1990, 1, 1) + timedelta(n) for n in range((date(2110, 12, 31) - date(1990, 1, 1)).days + 1)]
        out = subprocess.run([str(exe)], input=''.join(f'{d.day} {d.month} {d.year}\n' for d in days),
                             capture_output=True, text=True, check=True).stdout.splitlines()
    assert out[-2] == 'tiny=14/' and out[-1] == 'out 0', out[-2:]
    got = {}
    for d, line in zip(days, out):
        nums, short, full = line.split('|')
        ld, lm, ly, lp = map(int, nums.split())
        got[d] = (ld, lm, ly, bool(lp))
        want = ref(d)
        assert got[d] == want, f'{d}: C {got[d]} ref {want}'
        assert short == f"{ld}/{lm}{'n' if lp else ''} ÂL", short
        assert full == f"ngày {ld} tháng {lm}{' nhuận' if lp else ''} năm {CAN[(ly + 6) % 10]} {CHI[(ly + 8) % 12]}", full
    # known facts (confirmed against the reference above, not only against memory)
    tet = {2020: (1, 25), 2021: (2, 12), 2022: (2, 1), 2023: (1, 22), 2024: (2, 10), 2025: (1, 29), 2026: (2, 17),
           2027: (2, 6), 2028: (1, 26), 2029: (2, 13)}  # 2030-02-03 is left out: the new moon is 9 minutes from the UTC+7 midnight, below the formula's accuracy
    for y, (m, d) in tet.items():
        assert got[date(y, m, d)] == (1, 1, y, False), (y, got[date(y, m, d)])
        assert got[date(y, m, d) - timedelta(1)][:2] != (1, 1) and got[date(y, m, d) - timedelta(1)][0] >= 29
    assert got[date(2025, 7, 25)] == (1, 6, 2025, True) and got[date(2025, 6, 25)] == (1, 6, 2025, False)
    for y, month in {2020: 4, 2023: 2, 2025: 6, 2028: 5}.items():
        leaps = {(v[1], v[2]) for v in got.values() if v[3] and v[2] == y}
        assert leaps == {(month, y)}, (y, leaps)
    assert got[date(2026, 12, 8)] == (30, 10, 2026, False), got[date(2026, 12, 8)]  # new moons 2026-11-09 07:02 UTC and 2026-12-09 00:52 UTC
    assert (CAN[(2025 + 6) % 10], CHI[(2025 + 8) % 12]) == ('Ất', 'Tỵ')
    # structure: the day number rises by one or restarts at 1 after day 29/30; a lunar year has 12 months, or 13 exactly
    # when it holds a leap month
    per_year = {}
    for d in days[400:-400]:
        if got[d][0] == 1: per_year.setdefault(got[d][2], []).append((got[d][1], got[d][3]))
        nxt = got[d + timedelta(1)]
        assert nxt[0] == got[d][0] + 1 or (nxt[0] == 1 and got[d][0] in (29, 30)), (d, got[d], nxt)
    for ly, ms in per_year.items():
        if 1992 < ly < 2108:
            assert len(ms) in (12, 13) and (len(ms) == 13) == any(lp for _, lp in ms), (ly, ms)
    # timezone 7: a new moon whose day differs between UTC+7 and UTC+9 is lunar day 1 in Vietnam, day 2 if UTC+9 were used
    k = next(k for k in range(-1000, 1500) if start_day(k, 7) != start_day(k, 9) and 1993 < 1900 + k / 12.3685 < 2100)
    d7 = date.fromordinal(start_day(k, 7) - 1721425)
    assert got[d7][0] == 1 and got[d7 + timedelta(1)][0] == 2 and start_day(k, 9) == jdn(d7) + 1
    print('lunar host test ok:', len(days), 'days')

if __name__ == '__main__':
    main()
