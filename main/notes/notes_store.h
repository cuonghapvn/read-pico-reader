/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7a: notes and quotes store (own code for lab-eink-reader). Two lists, `notes` and `quotes`, each up
 * to 200 items. A note holds at most 2047 text bytes, a quote 1023 (title/author/chapter 95, book path 191).
 * Persistence: `/sdcard/.readpico/notes/<name>.bin` (temp file, then the old file becomes `.bak`, then rename; load
 * falls back to `.bak`), like the fun saves but variable length: header (magic, version, count, next id), items, and a
 * trailing FNV-1a over everything before it, so a half-written or edited file is refused as a whole.
 * Items are heap strings (RAM follows real use). Index 0 of the "newest" view is the most recently added/edited item.
 * Pure C + stdio, host-tested by tools/notes_host_test.py. Not thread safe (UI thread only).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NOTES_MAX 200
#define NOTE_TEXT_MAX 2047
#define QUOTE_TEXT_MAX 1023
#define NOTE_META_MAX 95
#define NOTE_PATH_MAX 191
#define NOTE_FLAG_PINNED 1u     /* wave 7b: pinned to the lock screen */

typedef enum { NOTES_KIND_NOTE = 0, NOTES_KIND_QUOTE = 1 } notes_kind_t;
typedef enum { NOTE_ADD_OK, NOTE_ADD_EMPTY, NOTE_ADD_FULL, NOTE_ADD_DUP, NOTE_ADD_NOMEM } note_add_t;

typedef struct {
    uint32_t id, chapter, offset;      /* chapter + byte offset inside the chapter text (quotes) */
    int64_t time;                      /* UTC seconds, 0 when the clock was not set */
    uint8_t flags;
    char *text, *title, *author, *chap, *path;
} note_item_t;

typedef struct {
    notes_kind_t kind;
    uint16_t count;
    uint32_t next_id;
    note_item_t *items[NOTES_MAX];     /* oldest first */
} note_list_t;

void note_list_init(note_list_t *l, notes_kind_t kind);
void note_list_free(note_list_t *l);
size_t note_text_cap(notes_kind_t kind);
/// Text is trimmed, control characters become spaces (a newline stays), cut at a UTF-8 boundary. Meta may be NULL.
/// A quote with the same path + chapter + offset + text is NOTE_ADD_DUP; a full list is NOTE_ADD_FULL (nothing is dropped).
note_add_t note_list_add(note_list_t *l, const char *text, const char *title, const char *author, const char *chap,
                         const char *path, uint32_t chapter, uint32_t offset, int64_t time);
/// n = 0 is the newest item; NULL when out of range.
const note_item_t *note_list_newest(const note_list_t *l, int n);
/// Replace the text of the n-th newest item; it becomes the newest. False when empty text, bad index or no memory.
bool note_list_edit(note_list_t *l, int n, const char *text, int64_t time);
bool note_list_remove(note_list_t *l, int n);
/// dir without a trailing slash (created with its parents), name without extension.
bool note_list_save(const note_list_t *l, const char *dir, const char *name);
/// A corrupt or missing file yields an empty list and false (tries `.bak` first).
bool note_list_load(note_list_t *l, const char *dir, const char *name);
/// Same, and *damaged says that a .bin exists but neither it nor the .bak could be read.
bool note_list_load_ex(note_list_t *l, const char *dir, const char *name, bool *damaged);
/// Rename an unreadable .bin to .bad so that the next save cannot destroy it (callers do this before saving over a damaged file).
void note_list_set_aside(const char *dir, const char *name);

/// Where the firmware keeps the two files on the TF card: notes.bin and quotes.bin (+ .bak).
#define NOTES_DIR "/sdcard/.readpico/notes"

/* Wave 7b: at most ONE item over both lists is pinned to the lock screen (NOTE_FLAG_PINNED). The sleep path must not scan the
 * card or load 200-item lists, so note_pin_sync() keeps a one-item copy in `<dir>/pinned.bin` (+ .bak); the lock screen loads
 * only that file (kind note, text + title + author + chapter). The copy is rewritten after every change of a list. */
#define NOTE_PINNED_NAME "pinned"
const note_item_t *note_pin_find(const note_list_t *notes, const note_list_t *quotes);
/// Pin the n-th newest item of that kind and unpin every other item. False on a bad index (nothing changes).
bool note_pin_set(note_list_t *notes, note_list_t *quotes, notes_kind_t kind, int n);
/// Unpin everything; true when something was pinned.
bool note_pin_clear(note_list_t *notes, note_list_t *quotes);
/// Rewrite (or remove, when nothing is pinned) pinned.bin from the lists. False when the copy could not be written.
bool note_pin_sync(const note_list_t *notes, const note_list_t *quotes, const char *dir);
