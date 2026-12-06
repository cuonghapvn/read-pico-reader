#!/usr/bin/env python3
"""Simulator only (wave 5b-2): pre-populate the "Tiện ích & Trò chơi" habit and to-do saves so screenshots can be
taken headless without typing on the keyboard. Writes Data/card/.readpico/fun/habits.bin and todo.bin (= the TF card
paths /sdcard/.readpico/fun/*.bin) in the record format of main/fun/fun_blob.c, using the vi profile's local day
(UTC+9, main/app/local_time.h). Overwrites only those two files; existing saves are kept as *.seed-bak.

Usage: python3 tools/simulator/seed_fun.py [--data tools/simulator/Data]
"""
import argparse, shutil, struct, time
from pathlib import Path

UTC_OFFSET = 9 * 3600                 # KIIKO_LOCAL_UTC_OFFSET under KIIKO_VI_PROFILE
HABIT_MAGIC, TODO_MAGIC, VERSION = 0x48414231, 0x544F4431, 1


def fnv1a(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def record(magic, payload):
    return struct.pack('<IHHI', magic, VERSION, len(payload), fnv1a(payload)) + payload


def habits(today):
    # habit_list_t: count u8, reserved[3], last_day i32, 8 x habit_t {name[40], uint64 bits (bit 0 = last_day)}
    items = [('Đọc sách 20 phút', 'x.xxx.xxxxx.xx.xxxxxxxx.xxxxx.xxxxxx..xxxx'),
             ('Đi bộ', '.x.xx..x.x.xx.x..xx.x.xxx..x'),
             ('Học tiếng Anh', 'xxxxxxxxxx.xxxxxxx')]
    out = struct.pack('<B3xi', len(items), today)
    for name, pattern in items:
        bits = sum(1 << k for k, c in enumerate(pattern) if c == 'x')
        raw = name.encode('utf-8')
        assert len(raw) < 40
        out += raw.ljust(40, b'\0') + struct.pack('<Q', bits)
    out += b'\0' * 48 * (8 - len(items))
    assert len(out) == 392
    return out


def todo():
    # todo_list_t: count u8, 30 x {text[64], done u8}
    items = [('Trả sách thư viện', 1), ('Mua quà sinh nhật mẹ', 0), ('Sạc máy đọc sách', 1),
             ('Đặt lịch khám răng', 0), ('Viết nhật ký', 0)]
    out = struct.pack('<B', len(items))
    for text, done in items:
        out += text.encode('utf-8').ljust(64, b'\0') + bytes([done])
    out += b'\0' * 65 * (30 - len(items))
    assert len(out) == 1951
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', default=str(Path(__file__).resolve().parent / 'Data'))
    a = ap.parse_args()
    d = Path(a.data) / 'card/.readpico/fun'
    d.mkdir(parents=True, exist_ok=True)
    today = (int(time.time()) + UTC_OFFSET) // 86400
    for name, magic, payload in (('habits', HABIT_MAGIC, habits(today)), ('todo', TODO_MAGIC, todo())):
        f = d / (name + '.bin')
        if f.exists():
            shutil.copyfile(f, f.with_name(name + '.bin.seed-bak'))
        f.write_bytes(record(magic, payload))
        print('wrote', f)


if __name__ == '__main__':
    main()
