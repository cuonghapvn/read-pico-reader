#!/usr/bin/env python3
"""Simulator only (wave 6c): write the KOSync account into a simulator data directory so headless screenshots can
skip typing on the on-screen keyboard. Writes <data>/nvs/metalio_s31/kosync_v1 in the simulator's NVS file format
(u32 type=blob, u32 size, bytes) with the layout of main/kosync/kosync_store.c (magic, kosync_cfg_t). Only the md5 of
the password is stored, as on the device. Use a throw-away data directory (PICO_SIM_DATA), never the owner's.

Usage: python3 tools/simulator/seed_kosync.py --data DIR [--server http://127.0.0.1:18080] [--user demo] [--password demo]
"""
import argparse, hashlib, struct
from pathlib import Path

MAGIC = 0x4B4F5331


def blob(server, user, password, device_id):
    # kosync_blob_t { u32 magic; kosync_cfg_t { char server[160], user[64], key[33], device_id[33]; u8 match; } }, 4-byte aligned
    cfg = server.encode().ljust(160, b'\0') + user.encode().ljust(64, b'\0') + hashlib.md5(password.encode()).hexdigest().encode().ljust(33, b'\0') \
        + device_id.encode().ljust(33, b'\0') + bytes([0])
    raw = struct.pack('<I', MAGIC) + cfg
    return raw.ljust((len(raw) + 3) // 4 * 4, b'\0')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', required=True)
    ap.add_argument('--server', default='http://127.0.0.1:18080')
    ap.add_argument('--user', default='demo')
    ap.add_argument('--password', default='demo')
    a = ap.parse_args()
    d = Path(a.data) / 'nvs/metalio_s31'
    d.mkdir(parents=True, exist_ok=True)
    raw = blob(a.server, a.user, a.password, '00112233445566778899aabbccddeeff')
    (d / 'kosync_v1').write_bytes(struct.pack('<II', 1, len(raw)) + raw)
    print('wrote', d / 'kosync_v1', len(raw), 'bytes')


if __name__ == '__main__':
    main()
