/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7a: notes and quotes store, see notes_store.h. */
#include "notes_store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAGIC_NOTE 0x544F4E46u   /* "FNOT" little endian */
#define MAGIC_QUOTE 0x554F5146u  /* "FQOU" */
#define VERSION 1u

size_t note_text_cap(notes_kind_t kind) { return kind == NOTES_KIND_QUOTE ? QUOTE_TEXT_MAX : NOTE_TEXT_MAX; }

void note_list_init(note_list_t *l, notes_kind_t kind) { memset(l, 0, sizeof(*l)); l->kind = kind; l->next_id = 1; }
static void item_free(note_item_t *it) {
    if (!it) return;
    free(it->text); free(it->title); free(it->author); free(it->chap); free(it->path); free(it);
}
void note_list_free(note_list_t *l) {
    for (int i = 0; i < l->count; ++i) item_free(l->items[i]);
    notes_kind_t k = l->kind;
    note_list_init(l, k);
}

/* trimmed copy, controls -> space (newline kept), cut at a UTF-8 boundary; NULL on no memory */
static char *clean_copy(const char *in, size_t cap) {
    in = in ? in : "";
    while ((unsigned char)*in <= ' ' && *in) ++in;
    size_t n = strlen(in);
    if (n > cap) { n = cap; while (n && ((unsigned char)in[n] & 0xC0) == 0x80) --n; }
    while (n && (unsigned char)in[n - 1] <= ' ') --n;
    char *out = malloc(n + 1);
    if (!out) return NULL;
    for (size_t i = 0; i < n; ++i) { unsigned char c = (unsigned char)in[i]; out[i] = (c < ' ' && c != '\n') || c == 0x7F ? ' ' : (char)c; }
    out[n] = 0;
    return out;
}

note_add_t note_list_add(note_list_t *l, const char *text, const char *title, const char *author, const char *chap,
                         const char *path, uint32_t chapter, uint32_t offset, int64_t time) {
    note_item_t *it = calloc(1, sizeof(*it));
    if (!it) return NOTE_ADD_NOMEM;
    it->text = clean_copy(text, note_text_cap(l->kind));
    it->title = clean_copy(title, NOTE_META_MAX);
    it->author = clean_copy(author, NOTE_META_MAX);
    it->chap = clean_copy(chap, NOTE_META_MAX);
    it->path = clean_copy(path, NOTE_PATH_MAX);
    note_add_t r = NOTE_ADD_OK;
    if (!it->text || !it->title || !it->author || !it->chap || !it->path) r = NOTE_ADD_NOMEM;
    else if (!it->text[0]) r = NOTE_ADD_EMPTY;
    else if (l->count >= NOTES_MAX) r = NOTE_ADD_FULL;
    else if (l->kind == NOTES_KIND_QUOTE)
        for (int i = 0; i < l->count; ++i) {
            const note_item_t *o = l->items[i];
            if (o->chapter == chapter && o->offset == offset && !strcmp(o->path, it->path) && !strcmp(o->text, it->text)) r = NOTE_ADD_DUP;
        }
    if (r != NOTE_ADD_OK) { item_free(it); return r; }
    it->id = l->next_id++;
    it->chapter = chapter; it->offset = offset; it->time = time;
    l->items[l->count++] = it;
    return NOTE_ADD_OK;
}

const note_item_t *note_list_newest(const note_list_t *l, int n) {
    return n >= 0 && n < l->count ? l->items[l->count - 1 - n] : NULL;
}
bool note_list_edit(note_list_t *l, int n, const char *text, int64_t time) {
    if (n < 0 || n >= l->count) return false;
    char *t = clean_copy(text, note_text_cap(l->kind));
    if (!t || !t[0]) { free(t); return false; }
    int at = l->count - 1 - n;
    note_item_t *it = l->items[at];
    free(it->text); it->text = t; it->time = time;
    memmove(&l->items[at], &l->items[at + 1], sizeof(l->items[0]) * (size_t)(l->count - 1 - at));
    l->items[l->count - 1] = it;
    return true;
}
bool note_list_remove(note_list_t *l, int n) {
    if (n < 0 || n >= l->count) return false;
    int at = l->count - 1 - n;
    item_free(l->items[at]);
    memmove(&l->items[at], &l->items[at + 1], sizeof(l->items[0]) * (size_t)(l->count - 1 - at));
    l->items[--l->count] = NULL;
    return true;
}

/* ---------- file format: little endian ---------- */
typedef struct { FILE *f; uint32_t h; bool ok; } io_t;
static void io_put(io_t *io, const void *p, size_t n) {
    if (!io->ok) return;
    const uint8_t *b = p;
    for (size_t i = 0; i < n; ++i) { io->h ^= b[i]; io->h *= 16777619u; }
    if (n && fwrite(p, 1, n, io->f) != n) io->ok = false;
}
static void io_u(io_t *io, uint64_t v, int bytes) { uint8_t b[8]; for (int i = 0; i < bytes; ++i) b[i] = (uint8_t)(v >> (8 * i)); io_put(io, b, (size_t)bytes); }
static void io_str(io_t *io, const char *s) { size_t n = strlen(s); io_u(io, n, 2); io_put(io, s, n); }
static bool io_get(io_t *io, void *p, size_t n) {
    if (!io->ok) return false;
    if (n && fread(p, 1, n, io->f) != n) { io->ok = false; return false; }
    const uint8_t *b = p;
    for (size_t i = 0; i < n; ++i) { io->h ^= b[i]; io->h *= 16777619u; }
    return true;
}
static uint64_t io_read_u(io_t *io, int bytes) {
    uint8_t b[8] = {0}; uint64_t v = 0;
    if (!io_get(io, b, (size_t)bytes)) return 0;
    for (int i = 0; i < bytes; ++i) v |= (uint64_t)b[i] << (8 * i);
    return v;
}
static char *io_read_str(io_t *io, size_t cap) {
    size_t n = (size_t)io_read_u(io, 2);
    if (!io->ok || n > cap) { io->ok = false; return NULL; }
    char *s = malloc(n + 1);
    if (!s) { io->ok = false; return NULL; }
    if (!io_get(io, s, n) || memchr(s, 0, n)) { io->ok = false; free(s); return NULL; }
    s[n] = 0;
    return s;
}
static void ensure_dir(const char *dir) {
    char tmp[160];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    for (char *p = tmp + 1; *p; ++p) if (*p == '/') { *p = 0; mkdir(tmp, 0775); *p = '/'; }
    mkdir(tmp, 0775);
}
bool note_list_save(const note_list_t *l, const char *dir, const char *name) {
    char path[192], tmp[192], bak[192];
    snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
    snprintf(tmp, sizeof(tmp), "%s/%s.tmp", dir, name);
    snprintf(bak, sizeof(bak), "%s/%s.bak", dir, name);
    ensure_dir(dir);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    io_t io = {f, 2166136261u, true};
    io_u(&io, l->kind == NOTES_KIND_QUOTE ? MAGIC_QUOTE : MAGIC_NOTE, 4);
    io_u(&io, VERSION, 2); io_u(&io, l->count, 2); io_u(&io, l->next_id, 4);
    for (int i = 0; i < l->count; ++i) {
        const note_item_t *it = l->items[i];
        io_u(&io, it->id, 4); io_u(&io, (uint64_t)it->time, 8); io_u(&io, it->chapter, 4); io_u(&io, it->offset, 4); io_u(&io, it->flags, 1);
        io_str(&io, it->text); io_str(&io, it->title); io_str(&io, it->author); io_str(&io, it->chap); io_str(&io, it->path);
    }
    uint32_t sum = io.h;
    io_u(&io, sum, 4);
    bool ok = io.ok && fflush(f) == 0;
    if (fclose(f) != 0) ok = false;
    if (!ok) { remove(tmp); return false; }
    remove(bak);
    rename(path, bak);                          /* may fail on the first save: nothing to keep yet */
    if (rename(tmp, path) != 0) { rename(bak, path); remove(tmp); return false; }
    return true;
}
static bool load_file(note_list_t *l, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    io_t io = {f, 2166136261u, true};
    notes_kind_t kind = l->kind;
    note_list_init(l, kind);
    uint32_t magic = (uint32_t)io_read_u(&io, 4);
    unsigned version = (unsigned)io_read_u(&io, 2), count = (unsigned)io_read_u(&io, 2);
    l->next_id = (uint32_t)io_read_u(&io, 4);
    if (io.ok && (magic != (kind == NOTES_KIND_QUOTE ? MAGIC_QUOTE : MAGIC_NOTE) || version != VERSION || count > NOTES_MAX)) io.ok = false;
    for (unsigned i = 0; io.ok && i < count; ++i) {
        note_item_t *it = calloc(1, sizeof(*it));
        if (!it) { io.ok = false; break; }
        it->id = (uint32_t)io_read_u(&io, 4); it->time = (int64_t)io_read_u(&io, 8);
        it->chapter = (uint32_t)io_read_u(&io, 4); it->offset = (uint32_t)io_read_u(&io, 4); it->flags = (uint8_t)io_read_u(&io, 1);
        it->text = io_read_str(&io, note_text_cap(kind)); it->title = io_read_str(&io, NOTE_META_MAX);
        it->author = io_read_str(&io, NOTE_META_MAX); it->chap = io_read_str(&io, NOTE_META_MAX); it->path = io_read_str(&io, NOTE_PATH_MAX);
        if (io.ok && !it->text[0]) io.ok = false;
        if (!io.ok) { item_free(it); break; }
        l->items[l->count++] = it;
    }
    uint32_t sum = io.h;
    uint8_t tail[5];
    bool ok = io.ok && fread(tail, 1, 4, f) == 4 && fread(tail + 4, 1, 1, f) == 0 &&
              (uint32_t)(tail[0] | tail[1] << 8 | tail[2] << 16 | (uint32_t)tail[3] << 24) == sum;
    fclose(f);
    if (!ok) note_list_free(l);
    return ok;
}
bool note_list_load(note_list_t *l, const char *dir, const char *name) {
    char path[192];
    snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
    if (load_file(l, path)) return true;
    snprintf(path, sizeof(path), "%s/%s.bak", dir, name);
    if (load_file(l, path)) return true;
    note_list_free(l);
    return false;
}

bool note_list_load_ex(note_list_t *l, const char *dir, const char *name, bool *damaged) {
    char path[192];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
    bool ok = note_list_load(l, dir, name);
    if (damaged) *damaged = !ok && stat(path, &st) == 0;
    return ok;
}
void note_list_set_aside(const char *dir, const char *name) {
    char path[192], bad[192];
    snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
    snprintf(bad, sizeof(bad), "%s/%s.bad", dir, name);
    rename(path, bad);
}

/* ---------- wave 7b: one item pinned to the lock screen ---------- */
const note_item_t *note_pin_find(const note_list_t *notes, const note_list_t *quotes) {
    const note_list_t *ls[2] = {notes, quotes};
    for (int k = 0; k < 2; ++k)
        for (int i = ls[k] ? ls[k]->count - 1 : -1; i >= 0; --i)
            if (ls[k]->items[i]->flags & NOTE_FLAG_PINNED) return ls[k]->items[i];
    return NULL;
}
bool note_pin_clear(note_list_t *notes, note_list_t *quotes) {
    note_list_t *ls[2] = {notes, quotes};
    bool any = false;
    for (int k = 0; k < 2; ++k)
        for (int i = 0; ls[k] && i < ls[k]->count; ++i)
            if (ls[k]->items[i]->flags & NOTE_FLAG_PINNED) { ls[k]->items[i]->flags &= (uint8_t)~NOTE_FLAG_PINNED; any = true; }
    return any;
}
bool note_pin_set(note_list_t *notes, note_list_t *quotes, notes_kind_t kind, int n) {
    note_list_t *l = kind == NOTES_KIND_QUOTE ? quotes : notes;
    if (!l || n < 0 || n >= l->count) return false;
    note_item_t *it = l->items[l->count - 1 - n];
    note_pin_clear(notes, quotes);
    it->flags |= NOTE_FLAG_PINNED;
    return true;
}
bool note_pin_sync(const note_list_t *notes, const note_list_t *quotes, const char *dir) {
    const note_item_t *it = note_pin_find(notes, quotes);
    if (!it) {
        char path[192];
        snprintf(path, sizeof(path), "%s/%s.bin", dir, NOTE_PINNED_NAME); remove(path);
        snprintf(path, sizeof(path), "%s/%s.bak", dir, NOTE_PINNED_NAME); remove(path);
        return true;
    }
    note_list_t one;
    note_list_init(&one, NOTES_KIND_NOTE);
    bool ok = note_list_add(&one, it->text, it->title, it->author, it->chap, NULL, 0, 0, it->time) == NOTE_ADD_OK &&
              note_list_save(&one, dir, NOTE_PINNED_NAME);
    note_list_free(&one);
    return ok;
}
