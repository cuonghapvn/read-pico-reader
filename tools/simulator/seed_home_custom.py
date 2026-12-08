#!/usr/bin/env python3
"""Simulator only (wave 22): write the NVS entries of the home style "Tự chọn" so it can be screenshotted headless.
Writes <data>/nvs/metalio_s31/home_widget (u8 = 12) and home_custom_v1 (blob of main/apps/home_custom.h: 'HC', version 1, layout, frame,
6 block ids, msg, countdown text, rotate-xor checksum). Block ids = enum hc_block_t order (1 book ... 27 bookstats).

Usage: python3 tools/simulator/seed_home_custom.py --data DIR --layout 0 --frame 1 --blocks 1,8,9 [--msg T] [--cd "31/12/2027 Giao thừa"]
"""
import argparse, struct
from pathlib import Path

NS, NVS_BLOB, NVS_U8 = 'metalio_s31', 1, 2


def checksum(b):
    c = 0xA5
    for x in b:
        c = (((c << 1) | (c >> 7)) & 0xFF) ^ x
    return c


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', required=True)
    ap.add_argument('--layout', type=int, default=0)
    ap.add_argument('--frame', type=int, default=0)
    ap.add_argument('--blocks', default='1,8,9')
    ap.add_argument('--msg', default='')
    ap.add_argument('--cd', default='')
    o = ap.parse_args()
    ids = [int(x) for x in o.blocks.split(',')][:6]
    ids += [0] * (6 - len(ids))
    msg, cd = o.msg.encode()[:90], o.cd.encode()[:48]
    body = b'HC' + bytes([1, o.layout, o.frame]) + bytes(ids) + bytes([len(msg)]) + msg + bytes([len(cd)]) + cd
    blob = body + bytes([checksum(body)])
    root = Path(o.data) / 'nvs' / NS
    root.mkdir(parents=True, exist_ok=True)
    (root / 'home_custom_v1').write_bytes(struct.pack('<II', NVS_BLOB, len(blob)) + blob)
    (root / 'home_widget').write_bytes(struct.pack('<II', NVS_U8, 1) + bytes([12]))
    print('wrote', root)


if __name__ == '__main__':
    main()
