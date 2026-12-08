#!/usr/bin/env python3
"""Simulator only (wave 11): pre-populate the lock-screen name plate / ID card settings in the simulator NVS so the screens can
be screenshotted headless. Writes <data>/nvs/metalio_s31/lock_plate_v1 (blob layout of main/notes/lock_plate.h, FNV-1a trailer; wave 24 writes version 2,
`--v1` writes the wave 11 layout to check the migration) and the lock style byte `lock_ui`. All text is made up; never put real
personal data here.

Usage: python3 tools/simulator/seed_lock_plate.py --data DIR --style 5|6 [--sel 0..3] [--orient 0..2] [--frame 0..3]
       [--card-orient 0..2] [--back] [--custom T] [--line2 T] [--name T] [--phone T] [--email T] [--note T]
       [--note-frame 0..3] [--idnum T] [--avatar-rev 0..255] [--v1]   (style 4 = Ghi chú ghim: use --note-frame)
"""
import argparse, struct
from pathlib import Path

NS = 'metalio_s31'
NVS_BLOB, NVS_U8 = 1, 2          # shim/nvs.h enum order


def fnv(b):
    h = 2166136261
    for x in b:
        h = ((h ^ x) * 16777619) & 0xFFFFFFFF
    return h


def field(text, cap):
    raw = text.encode()
    assert len(raw) < cap
    return raw + b'\0' * (cap - len(raw))


def put(path, kind, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack('<II', kind, len(data)) + data)


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--data', required=True); a.add_argument('--style', type=int, default=5)
    a.add_argument('--sel', type=int, default=0); a.add_argument('--orient', type=int, default=0); a.add_argument('--frame', type=int, default=0)
    a.add_argument('--card-orient', type=int, default=0); a.add_argument('--back', action='store_true')
    a.add_argument('--custom', default=''); a.add_argument('--line2', default='')
    a.add_argument('--name', default='Nguyễn Văn A'); a.add_argument('--phone', default='0900000000')
    a.add_argument('--email', default='a@example.com'); a.add_argument('--note', default='')
    a.add_argument('--note-frame', type=int, default=0); a.add_argument('--idnum', default='')
    a.add_argument('--avatar-rev', type=int, default=0); a.add_argument('--v1', action='store_true')
    o = a.parse_args()
    body = bytes([o.sel, o.orient, o.frame, o.card_orient, 1 if o.back else 0, 0 if o.v1 else o.note_frame,
                  0 if o.v1 else o.avatar_rev, 0]) + field(o.custom, 124) + field(o.line2, 124) + \
        field(o.name, 124) + field(o.phone, 24) + field(o.email, 64) + field(o.note, 124)
    if not o.v1:
        body += field(o.idnum, 24)
    blob = struct.pack('<I', 0x4C504C31) + (b'\x01' if o.v1 else b'\x02') + body
    blob += struct.pack('<I', fnv(blob))
    root = Path(o.data) / 'nvs' / NS
    put(root / 'lock_plate_v1', NVS_BLOB, blob)
    put(root / 'lock_ui', NVS_U8, bytes([o.style]))


if __name__ == '__main__':
    main()
