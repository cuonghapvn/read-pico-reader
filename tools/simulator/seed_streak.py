#!/usr/bin/env python3
"""Simulator only (wave 8): pre-populate the reading-habit log so the "Chuỗi đọc" screens can be screenshotted headless.
Writes <data>/card/.readpico/stats/days.bin (= the TF card path /sdcard/.readpico/stats/days.bin) in the record format of
main/fun/fun_blob.c with the payload of main/fun/streak.h (also used by tools/streak_host_test.py to prove the C loader
reads what Python writes). The vi profile's local day is UTC+9 (main/app/local_time.h). An existing file is kept as
*.seed-bak. The simulator's NVS reading ring is not touched, so the log is the only source of the demo history.

Usage: python3 tools/simulator/seed_streak.py [--data tools/simulator/Data] [--today YYYY-MM-DD] [--threshold-index 1] [--today-minutes 12]
"""
import argparse, datetime, shutil, struct, time
from pathlib import Path

UTC_OFFSET = 9 * 3600
MAGIC, VERSION, DAYS = 0x53545231, 1, 2190
THRESHOLDS = [1, 5, 10, 15, 30]


def fnv1a(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def local_day(epoch):
    return (epoch + UTC_OFFSET) // 86400


def pack(last, minutes_by_day, threshold_index=1):
    """minutes_by_day: {day number: seconds}. Returns the whole record."""
    sec = [0] * DAYS
    for day, s in minutes_by_day.items():
        if 0 <= last - day < DAYS:
            sec[last - day] = min(s, 65535)
    payload = struct.pack('<iB3x', last, threshold_index) + struct.pack('<%dH' % DAYS, *sec)
    return struct.pack('<IHHI', MAGIC, VERSION, len(payload), fnv1a(payload)) + payload


def demo(today, today_minutes=12):
    """~7 months of habit: an old 31-day streak (the record), gaps, a 9-day streak that broke 3 days ago... and a live 12-day run."""
    days = {}
    state = 12345

    def rnd():
        nonlocal state
        state = (state * 1103515245 + 12345) & 0x7FFFFFFF
        return state >> 8

    for back in range(1, 200):
        d = today - back
        if back <= 11:                                   # live run: yesterday back to 11 days ago (+ today = 12)
            m = 8 + rnd() % 40
        elif back == 12:                                 # the miss that ended the previous run
            m = 0
        elif 13 <= back <= 21:                           # 9-day run
            m = 6 + rnd() % 35
        elif 22 <= back <= 25:
            m = 0 if back % 2 else 3                     # below the 5-minute threshold or nothing
        elif back == 57:                                 # gap right before the record run
            m = 0
        elif 26 <= back <= 56:                           # the 31-day record
            m = 5 + rnd() % 60
        else:                                            # older: about two reading days in three
            m = (2 + rnd() % 50) if rnd() % 3 else 0
        if m:
            days[d] = m * 60 + rnd() % 60 if m >= 5 else m * 60
    days[today] = today_minutes * 60
    return days


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', default=str(Path(__file__).resolve().parent / 'Data'))
    ap.add_argument('--today', help='local date YYYY-MM-DD (default: now in UTC+9)')
    ap.add_argument('--threshold-index', type=int, default=1)
    ap.add_argument('--today-minutes', type=int, default=12)
    a = ap.parse_args()
    today = (datetime.date.fromisoformat(a.today) - datetime.date(1970, 1, 1)).days if a.today else local_day(int(time.time()))
    out = Path(a.data) / 'card/.readpico/stats'
    out.mkdir(parents=True, exist_ok=True)
    f = out / 'days.bin'
    if f.exists():
        shutil.copy2(f, str(f) + '.seed-bak')
    f.write_bytes(pack(today, demo(today, a.today_minutes), a.threshold_index))
    print('wrote', f)


if __name__ == '__main__':
    main()
