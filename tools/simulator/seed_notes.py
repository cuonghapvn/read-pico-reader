#!/usr/bin/env python3
"""Simulator only (wave 7a): pre-populate the Notes app so screenshots can be taken headless. Writes
<data>/card/.readpico/notes/notes.bin and quotes.bin (= the TF card paths /sdcard/.readpico/notes/*.bin) in the format of
main/notes/notes_store.c (also used by tools/notes_host_test.py to prove the C loader reads what Python writes).
Existing files are kept as *.seed-bak.

Usage: python3 tools/simulator/seed_notes.py [--data tools/simulator/Data] [--book /sdcard/books/<file>]
"""
import argparse, shutil, struct, time
from pathlib import Path

MAGIC = {0: 0x544F4E46, 1: 0x554F5146}   # notes, quotes
VERSION = 1


def fnv1a(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def pack(kind, items, next_id=None):
    """items oldest first: dict(id, time, chapter, offset, flags, text, title, author, chap, path)."""
    out = struct.pack('<IHHI', MAGIC[kind], VERSION, len(items), next_id or (max([i['id'] for i in items] + [0]) + 1))
    for it in items:
        out += struct.pack('<IqIIB', it['id'], it.get('time', 0), it.get('chapter', 0), it.get('offset', 0), it.get('flags', 0))
        for key in ('text', 'title', 'author', 'chap', 'path'):
            raw = it.get(key, '').encode()
            out += struct.pack('<H', len(raw)) + raw
    return out + struct.pack('<I', fnv1a(out))


def demo(book):
    now = int(time.time())
    notes = [
        ('Mua pin dự phòng cho máy đọc sách', 3600 * 70), ('Gõ Telex thử: Tieengs Vieetj có dấu đủ chưa?', 3600 * 50),
        ('Ý tưởng: ghim một câu trích lên màn hình khóa mỗi sáng thứ Hai', 3600 * 26),
        ('Cuối tuần đọc tiếp Truyện Kiều, ghi lại các câu hay để chép vào sổ tay', 3600 * 5),
    ]
    quotes = [
        ('Trăm năm trong cõi người ta, chữ tài chữ mệnh khéo là ghét nhau.', 'Truyện Kiều', 'Nguyễn Du', 'Phần 1', 0, 40, 3600 * 90),
        ('Đau đớn thay phận đàn bà! Lời rằng bạc mệnh cũng là lời chung.', 'Truyện Kiều', 'Nguyễn Du', 'Phần 1', 0, 380, 3600 * 30),
        ('Ngày xuân con én đưa thoi, thiều quang chín chục đã ngoài sáu mươi.', 'Truyện Kiều', 'Nguyễn Du', 'Phần 2', 0, 900, 3600 * 8),
    ]
    n = [dict(id=i + 1, time=now - age, text=t) for i, (t, age) in enumerate(notes)]
    q = [dict(id=i + 1, time=now - age, text=t, title=ti, author=au, chap=ch, chapter=c, offset=o, path=book)
         for i, (t, ti, au, ch, c, o, age) in enumerate(quotes)]
    return n, q


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', default=str(Path(__file__).resolve().parent / 'Data'))
    ap.add_argument('--book', default='/sdcard/books/truyen-kieu-nfc.txt')
    a = ap.parse_args()
    d = Path(a.data) / 'card/.readpico/notes'
    d.mkdir(parents=True, exist_ok=True)
    n, q = demo(a.book)
    for name, kind, items in (('notes', 0, n), ('quotes', 1, q)):
        f = d / f'{name}.bin'
        if f.exists():
            shutil.copy(f, str(f) + '.seed-bak')
        f.write_bytes(pack(kind, items))
        print('wrote', f)


if __name__ == '__main__':
    main()
