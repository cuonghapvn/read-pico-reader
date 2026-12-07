#!/usr/bin/env python3
"""vi profile wave 7a: notes + quotes store and text helpers (main/notes/) under ASan/UBSan: caps and UTF-8 cut,
control characters, empty/duplicate/full refusals, newest-first order, edit moves an item to the front, remove, save/load
round trip, `.bak` fallback, refusal of a bit-flipped / truncated / over-long / wrong-kind file, a file written by
tools/simulator/seed_notes.py loads in C, sentence splitting (Vietnamese, CJK, decimals, soft cap, U+FFFC) and
pixel-width line wrapping."""
import subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
N = ROOT / 'main/notes'
sys.path.insert(0, str(ROOT / 'tools/simulator'))
import seed_notes

C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "notes_store.h"
#include "notes_text.h"

static const char *DIR, *SEED;
static note_add_t add(note_list_t *l, const char *t, uint32_t off) { return note_list_add(l, t, "Sách", "Tác giả", "Chương 1", "/sdcard/books/a.epub", 2, off, 1000 + off); }

static void test_store(void) {
    note_list_t q; note_list_init(&q, NOTES_KIND_QUOTE);
    assert(add(&q, "   \n ", 1) == NOTE_ADD_EMPTY && q.count == 0);
    assert(add(&q, "  Trăm năm\ttrong cõi người ta  ", 10) == NOTE_ADD_OK);
    assert(!strcmp(note_list_newest(&q, 0)->text, "Trăm năm trong cõi người ta"));        /* trimmed, tab -> space */
    assert(add(&q, "Trăm năm\ttrong cõi người ta", 10) == NOTE_ADD_DUP);                    /* same place + text */
    assert(add(&q, "Trăm năm trong cõi người ta", 11) == NOTE_ADD_OK);                      /* another offset is a new quote */
    char big[3000]; memset(big, 'a', sizeof big - 1); big[sizeof big - 1] = 0;
    assert(add(&q, big, 20) == NOTE_ADD_OK && strlen(note_list_newest(&q, 0)->text) == QUOTE_TEXT_MAX);
    char u[2200] = ""; for (int i = 0; i < 700; ++i) strcat(u, "\xE1\xBB\x87");
    assert(add(&q, u, 21) == NOTE_ADD_OK);
    const char *t = note_list_newest(&q, 0)->text; size_t n = strlen(t);
    assert(n <= QUOTE_TEXT_MAX && n % 3 == 0);
    note_list_t l; note_list_init(&l, NOTES_KIND_NOTE);
    assert(note_list_add(&l, big, NULL, NULL, NULL, NULL, 0, 0, 0) == NOTE_ADD_OK && strlen(note_list_newest(&l, 0)->text) == NOTE_TEXT_MAX);
    char txt[3000]; memset(txt, 'b', 2500); txt[2500] = 0;
    assert(note_list_add(&l, txt, NULL, NULL, NULL, NULL, 0, 0, 0) == NOTE_ADD_OK && strlen(note_list_newest(&l, 0)->text) == NOTE_TEXT_MAX);
    note_list_free(&l); note_list_init(&l, NOTES_KIND_NOTE);
    for (int i = 0; i < NOTES_MAX; ++i) { char s[16]; snprintf(s, sizeof s, "ghi chú %d", i); assert(note_list_add(&l, s, NULL, NULL, NULL, NULL, 0, 0, i) == NOTE_ADD_OK); }
    assert(note_list_add(&l, "thêm", NULL, NULL, NULL, NULL, 0, 0, 0) == NOTE_ADD_FULL && l.count == NOTES_MAX);   /* nothing dropped */
    assert(!strcmp(note_list_newest(&l, 0)->text, "ghi chú 199") && !strcmp(note_list_newest(&l, 199)->text, "ghi chú 0"));
    assert(!note_list_newest(&l, 200) && !note_list_newest(&l, -1));
    assert(note_list_edit(&l, 5, "đã sửa", 777) && !strcmp(note_list_newest(&l, 0)->text, "đã sửa") && note_list_newest(&l, 0)->time == 777);
    assert(!strcmp(note_list_newest(&l, 1)->text, "ghi chú 199") && !strcmp(note_list_newest(&l, 5)->text, "ghi chú 195"));
    assert(!note_list_edit(&l, 0, "  ", 1) && !note_list_edit(&l, 300, "x", 1) && !strcmp(note_list_newest(&l, 0)->text, "đã sửa"));
    assert(note_list_remove(&l, 0) && l.count == 199 && !strcmp(note_list_newest(&l, 0)->text, "ghi chú 199"));
    assert(!note_list_remove(&l, 199));
    assert(add(&q, "Câu mới", 99) == NOTE_ADD_OK && note_list_newest(&q, 0)->id > note_list_newest(&q, 1)->id);
    note_list_free(&l); note_list_free(&q); assert(q.count == 0);
}

static void file_flip(const char *path, long at, int xor) { FILE *f = fopen(path, "r+b"); assert(f); fseek(f, at, SEEK_SET); int c = fgetc(f); fseek(f, at, SEEK_SET); fputc(c ^ xor, f); fclose(f); }
static long file_size(const char *path) { FILE *f = fopen(path, "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f); return n; }
static void file_cut(const char *path, long n) { char *b = malloc((size_t)n); FILE *f = fopen(path, "rb"); assert(fread(b, 1, (size_t)n, f) == (size_t)n); fclose(f); f = fopen(path, "wb"); fwrite(b, 1, (size_t)n, f); fclose(f); free(b); }

static void test_files(void) {
    char sub[300]; snprintf(sub, sizeof sub, "%s/a/b", DIR);                                 /* parents are created */
    note_list_t q; note_list_init(&q, NOTES_KIND_QUOTE);
    assert(add(&q, "Một", 1) == NOTE_ADD_OK && add(&q, "Hai", 2) == NOTE_ADD_OK);
    ((note_item_t *)note_list_newest(&q, 0))->flags = NOTE_FLAG_PINNED;
    assert(note_list_save(&q, sub, "quotes"));
    note_list_t r; note_list_init(&r, NOTES_KIND_QUOTE);
    assert(note_list_load(&r, sub, "quotes") && r.count == 2 && !strcmp(note_list_newest(&r, 0)->text, "Hai"));
    const note_item_t *it = note_list_newest(&r, 0);
    assert(it->flags == NOTE_FLAG_PINNED && it->chapter == 2 && it->offset == 2 && it->time == 1002 && !strcmp(it->path, "/sdcard/books/a.epub") &&
           !strcmp(it->title, "Sách") && !strcmp(it->author, "Tác giả") && !strcmp(it->chap, "Chương 1") && r.next_id == q.next_id);
    note_list_free(&r);
    assert(add(&q, "Ba", 3) == NOTE_ADD_OK && note_list_save(&q, sub, "quotes"));            /* second save keeps the first as .bak */
    char path[400]; snprintf(path, sizeof path, "%s/quotes.bin", sub);
    long size = file_size(path);
    file_flip(path, size / 2, 0x01);                                                         /* bit flip -> .bak (two items) */
    note_list_init(&r, NOTES_KIND_QUOTE); assert(note_list_load(&r, sub, "quotes") && r.count == 2); note_list_free(&r);
    snprintf(path, sizeof path, "%s/quotes.bak", sub); file_flip(path, 20, 0x40);            /* both broken -> empty + false */
    note_list_init(&r, NOTES_KIND_QUOTE); assert(!note_list_load(&r, sub, "quotes") && r.count == 0);
    assert(note_list_save(&q, sub, "quotes"));                                               /* recover by saving again */
    snprintf(path, sizeof path, "%s/quotes.bin", sub); size = file_size(path);
    for (long cut = 0; cut < size; cut += size / 17 + 1) {                                   /* any truncation is refused */
        note_list_save(&q, sub, "quotes"); file_cut(path, cut);
        snprintf(path, sizeof path, "%s/quotes.bak", sub); remove(path); snprintf(path, sizeof path, "%s/quotes.bin", sub);
        note_list_init(&r, NOTES_KIND_QUOTE); assert(!note_list_load(&r, sub, "quotes") && r.count == 0);
    }
    note_list_save(&q, sub, "quotes");
    note_list_init(&r, NOTES_KIND_NOTE);                                                     /* a quote file is not a notes file */
    char other[400]; snprintf(other, sizeof other, "%s/notes.bin", sub);
    FILE *a = fopen(path, "rb"), *b = fopen(other, "wb"); int c; while ((c = fgetc(a)) != EOF) fputc(c, b); fclose(a); fclose(b);
    assert(!note_list_load(&r, sub, "notes"));
    note_list_free(&q);
    note_list_init(&r, NOTES_KIND_QUOTE);                                                    /* Python seed_notes.py writes it, C reads it */
    snprintf(path, sizeof path, "%s", SEED);
    assert(note_list_load(&r, path, "quotes") && r.count == 3 && !strcmp(note_list_newest(&r, 2)->title, "Truyện Kiều") && note_list_newest(&r, 1)->offset == 380);
    note_list_free(&r);
    note_list_init(&r, NOTES_KIND_NOTE); assert(note_list_load(&r, path, "notes") && r.count == 4); note_list_free(&r);
}

static void test_split(void) {
    text_span_t sp[16];
    const char *s = "Trăm năm trong cõi người ta. Chữ tài chữ mệnh khéo là ghét nhau! Giá 3.14 đồng? Hết";
    int n = quote_split(s, strlen(s), sp, 16);
    assert(n == 4);
    assert(!strncmp(s + sp[0].start, "Trăm năm trong cõi người ta.", sp[0].end - sp[0].start) && sp[0].end - sp[0].start == strlen("Trăm năm trong cõi người ta."));
    assert(sp[2].end - sp[2].start == strlen("Giá 3.14 đồng?"));                              /* decimal point does not end it */
    assert(!strncmp(s + sp[3].start, "Hết", 3) && sp[3].end == strlen(s));
    const char *c = "\xE5\xBA\x8A\xE5\x89\x8D\xE6\x98\x8E\xE6\x9C\x88\xE5\x85\x89\xE3\x80\x82\xE7\x96\x91\xE6\x98\xAF\xE5\x9C\xB0\xE4\xB8\x8A\xE9\x9C\x9C\xEF\xBC\x81";
    n = quote_split(c, strlen(c), sp, 16); assert(n == 2);
    const char *d = "\"Xin chào.\" Nó nói.\n\n  \xEF\xBF\xBC  \nDòng hai";
    n = quote_split(d, strlen(d), sp, 16);
    assert(n == 3 && !strncmp(d + sp[0].start, "\"Xin chào.\"", sp[0].end - sp[0].start) && sp[0].end - sp[0].start == 12);   /* closing quote stays */
    assert(!strncmp(d + sp[2].start, "Dòng hai", 8));                                         /* blank + image-only lines dropped */
    char longs[1200]; longs[0] = 0; for (int i = 0; i < 150; ++i) strcat(longs, "chữ ");
    n = quote_split(longs, strlen(longs), sp, 16);
    assert(n >= 2); for (int i = 0; i < n; ++i) assert(sp[i].end - sp[i].start <= QUOTE_SENTENCE_SOFT + 8);
    char cjk[1500] = ""; for (int i = 0; i < 400; ++i) strcat(cjk, "\xE4\xB8\xAD");
    n = quote_split(cjk, strlen(cjk), sp, 16); assert(n >= 4 && sp[0].end % 3 == 0);
    assert(quote_split("", 0, sp, 16) == 0 && quote_split("a", 1, sp, 16) == 0 && quote_split(s, strlen(s), sp, 2) == 2);
}

static int fake_w(const char *s, size_t len, void *ctx) { (void)ctx; int w = 0; for (size_t i = 0; i < len; ++i) if (((unsigned char)s[i] & 0xC0) != 0x80) w += 10; return w; }
static void test_wrap(void) {
    text_span_t sp[32];
    const char *s = "một hai ba bốn năm sáu";                                                 /* 10 px per character */
    int n = text_wrap(s, strlen(s), 100, fake_w, NULL, sp, 32);
    assert(n == 3 && !strncmp(s + sp[0].start, "một hai ba", sp[0].end - sp[0].start) && sp[0].end - sp[0].start == strlen("một hai ba"));
    assert(!strncmp(s + sp[2].start, "sáu", 4));
    for (int i = 0; i < n; ++i) assert(fake_w(s + sp[i].start, sp[i].end - sp[i].start, NULL) <= 100);
    const char *w = "abcdefghijklmnopqrstuvwxyz";                                              /* too-long word breaks by character */
    n = text_wrap(w, strlen(w), 100, fake_w, NULL, sp, 32); assert(n == 3 && sp[0].end == 10 && sp[1].end == 20 && sp[2].end == 26);
    const char *nl = "ab\ncd\n\nef"; n = text_wrap(nl, strlen(nl), 100, fake_w, NULL, sp, 32);
    assert(n == 4 && sp[0].end == 2 && sp[1].start == 3 && sp[2].start == sp[2].end && sp[3].start == 7);
    assert(text_wrap("", 0, 100, fake_w, NULL, sp, 32) == 0);
    assert(text_wrap(s, strlen(s), 100, fake_w, NULL, sp, 2) == 2);
    assert(text_wrap("aaaa", 4, 5, fake_w, NULL, sp, 32) == 4);                              /* narrower than one character: still progresses */
}

static int pinned_count(const note_list_t *l) { int n = 0; for (int i = 0; i < l->count; ++i) n += (l->items[i]->flags & NOTE_FLAG_PINNED) != 0; return n; }
static void test_pin(void) {
    char dir[300]; snprintf(dir, sizeof dir, "%s/pin", DIR);
    note_list_t n, q; note_list_init(&n, NOTES_KIND_NOTE); note_list_init(&q, NOTES_KIND_QUOTE);
    assert(note_list_add(&n, "Ghi chú một", NULL, NULL, NULL, NULL, 0, 0, 5) == NOTE_ADD_OK && note_list_add(&n, "Ghi chú hai", NULL, NULL, NULL, NULL, 0, 0, 6) == NOTE_ADD_OK);
    assert(add(&q, "Trăm năm trong cõi người ta", 1) == NOTE_ADD_OK && add(&q, "Chữ tài chữ mệnh khéo là ghét nhau", 2) == NOTE_ADD_OK);
    assert(!note_pin_find(&n, &q) && !note_pin_clear(&n, &q));
    assert(!note_pin_set(&n, &q, NOTES_KIND_NOTE, 2) && !note_pin_set(&n, &q, NOTES_KIND_QUOTE, -1) && !note_pin_find(&n, &q));   /* bad index changes nothing */
    assert(note_pin_set(&n, &q, NOTES_KIND_NOTE, 1) && pinned_count(&n) == 1 && !strcmp(note_pin_find(&n, &q)->text, "Ghi chú một"));
    assert(note_pin_set(&n, &q, NOTES_KIND_NOTE, 0) && pinned_count(&n) == 1 && !strcmp(note_pin_find(&n, &q)->text, "Ghi chú hai"));   /* pinning another unpins the old one */
    assert(note_pin_set(&n, &q, NOTES_KIND_QUOTE, 1) && pinned_count(&n) == 0 && pinned_count(&q) == 1);                                /* ... also across the two lists */
    assert(!strcmp(note_pin_find(&n, &q)->text, "Trăm năm trong cõi người ta"));
    assert(note_pin_set(&n, &q, NOTES_KIND_QUOTE, 1) && pinned_count(&q) == 1);                                                         /* re-pin is idempotent */
    assert(note_list_edit(&q, 1, "Câu đã sửa", 9) == true);                                                                              /* an edit keeps the flag of a pinned item */
    assert(note_list_newest(&q, 0)->flags & NOTE_FLAG_PINNED);
    /* persistence: flag round trip + the one-item copy used by the lock screen */
    assert(note_list_save(&n, dir, "notes") && note_list_save(&q, dir, "quotes") && note_pin_sync(&n, &q, dir));
    note_list_t r; note_list_init(&r, NOTES_KIND_NOTE);
    assert(note_list_load(&r, dir, NOTE_PINNED_NAME) && r.count == 1);
    assert(!strcmp(r.items[0]->text, "Câu đã sửa") && !strcmp(r.items[0]->title, "Sách") && !strcmp(r.items[0]->author, "Tác giả") && !(r.items[0]->flags & NOTE_FLAG_PINNED));
    note_list_free(&r);
    note_list_t n2, q2; note_list_init(&n2, NOTES_KIND_NOTE); note_list_init(&q2, NOTES_KIND_QUOTE);
    assert(note_list_load(&n2, dir, "notes") && note_list_load(&q2, dir, "quotes") && pinned_count(&n2) == 0 && pinned_count(&q2) == 1);
    assert(!strcmp(note_pin_find(&n2, &q2)->text, "Câu đã sửa"));
    note_list_free(&n2); note_list_free(&q2);
    /* a note pinned: copy has no book meta; deleting the pinned item removes the copy */
    assert(note_pin_set(&n, &q, NOTES_KIND_NOTE, 0) && note_pin_sync(&n, &q, dir));
    note_list_init(&r, NOTES_KIND_NOTE); assert(note_list_load(&r, dir, NOTE_PINNED_NAME) && !strcmp(r.items[0]->text, "Ghi chú hai") && !r.items[0]->title[0]); note_list_free(&r);
    assert(note_list_remove(&n, 0) && !note_pin_find(&n, &q) && note_pin_sync(&n, &q, dir));
    note_list_init(&r, NOTES_KIND_NOTE); assert(!note_list_load(&r, dir, NOTE_PINNED_NAME) && r.count == 0);
    assert(note_pin_set(&n, &q, NOTES_KIND_QUOTE, 0) && note_pin_clear(&n, &q) && !note_pin_find(&n, &q) && !note_pin_clear(&n, &q));
    note_list_free(&n); note_list_free(&q);
}

int main(int argc, char **argv) { (void)argc; DIR = argv[1]; SEED = argv[2]; test_store(); test_files(); test_pin(); test_split(); test_wrap(); puts("ok"); return 0; }
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        seed = d / 'seed'; seed.mkdir()
        n, q = seed_notes.demo('/sdcard/books/truyen-kieu-nfc.txt')
        (seed / 'notes.bin').write_bytes(seed_notes.pack(0, n))
        (seed / 'quotes.bin').write_bytes(seed_notes.pack(1, q))
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(N), str(src), str(N / 'notes_store.c'), str(N / 'notes_text.c'), '-o', str(d / 't')], check=True)
        work = d / 'work'; work.mkdir()
        res = subprocess.run([str(d / "t"), str(work), str(seed)], capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: notes + quotes store (caps, UTF-8 cut, dup/full/empty, newest first, edit/remove, round trip, .bak, corrupt/truncated/wrong kind refused, Python seed file), sentence split, pixel wrap')

if __name__ == '__main__':
    run()
