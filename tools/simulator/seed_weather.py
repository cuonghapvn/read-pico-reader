#!/usr/bin/env python3
"""Simulator only (wave 19): write a fake weather cache so the "Thời tiết" app and the clock page can be screenshotted headless
without the network. Writes <data>/card/.readpico/weather/cache.bin (= the TF card path /sdcard/.readpico/weather/cache.bin) in the
record format of main/fun/fun_blob.c with the packed payload of main/weather/weather.h `wx_data_t` (also used by
tools/weather_host_test.py to prove the C loader reads what Python writes). The location is Tokyo (the default). An existing
file is kept as *.seed-bak. Numbers are invented demo values, not a real forecast.

Usage: python3 tools/simulator/seed_weather.py [--data tools/simulator/Data] [--age-min 25] [--now EPOCH]
"""
import argparse, shutil, struct, time
from pathlib import Path

MAGIC, VERSION = 0x57583139, 1
TOKYO = (356895, 1396917)
FMT = '<q4i3h24h7h7h7h5B24B7B40s4x'
SIZE = struct.calcsize(FMT)


def fnv1a(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def frame(magic, version, payload):
    return struct.pack('<IHHI', magic, version, len(payload), fnv1a(payload)) + payload


def demo(fetched, day0, hour0=14, name='Tokyo'):
    codes = [2, 2, 3, 3, 61, 61, 63, 80, 3, 3, 2, 1, 0, 0, 1, 2, 3, 45, 45, 3, 51, 53, 71, 73]
    temps = [118, 120, 119, 117, 115, 112, 110, 108, 105, 102, 98, 95, 92, 90, 88, 86, 85, 83, 80, 79, 78, 76, 74, 72]
    d_code = [61, 3, 0, 2, 95, 71, 1]
    d_max = [124, 131, 145, 139, 128, 66, 92]
    d_min = [72, 85, 90, 88, 79, -12, 20]
    d_uv = [28, 31, 45, 40, 22, 18, 35]
    vals = (fetched, TOKYO[0], TOKYO[1], day0, day0, 117, 36, 42, *temps, *d_max, *d_min, *d_uv,
            72, 61, hour0, 24, 7, *codes, *d_code, name.encode('utf-8'))
    return struct.pack(FMT, *vals)


def pack_cache(fetched, day0, hour0=14, name='Tokyo'):
    return frame(MAGIC, VERSION, demo(fetched, day0, hour0, name))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', default=str(Path(__file__).resolve().parent / 'Data'))
    ap.add_argument('--age-min', type=int, default=25)
    ap.add_argument('--now', type=int, default=int(time.time()))
    a = ap.parse_args()
    fetched = a.now - a.age_min * 60
    local = fetched + 9 * 3600
    path = Path(a.data) / 'card/.readpico/weather/cache.bin'
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        shutil.copy2(path, str(path) + '.seed-bak')
    path.write_bytes(pack_cache(fetched, local // 86400, hour0=(local % 86400) // 3600))
    print('wrote', path, SIZE + 12, 'bytes')


if __name__ == '__main__':
    main()
