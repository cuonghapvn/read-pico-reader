/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 20: on-card dictionary lookup (own code). Format written by tools/dict_build.py (see its docstring):
 * `<dir>/dict.idx` + `<dir>/dict.dat` (+ info.txt, ATTRIBUTION.txt). The records (12 B, sorted by folded key) stay on the card;
 * only the sparse index (one key per 256 records, <= 32 B each) lives in RAM, so a lookup reads one block of records and the
 * matching key bytes (two reads) and then the entry text. Pure C over stdio (host-tested by tools/dict_host_test.py).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DICT_FOLD_MAX 31          /* bytes of a folded key kept in the index */
#define DICT_LC_MAX 63            /* bytes of the lower-case accented headword kept for ranking */
#define DICT_ENTRY_MAX 4096       /* longest entry text the builder writes (4000) + slack */
#define DICT_STEP 256

typedef enum { DICT_OK = 0, DICT_ERR_MISSING, DICT_ERR_CORRUPT, DICT_ERR_NOMEM } dict_err_t;

typedef struct dict dict_t;

typedef struct {
    uint32_t off, len;            /* entry text in dict.dat */
    uint8_t exact;                /* 1 = the accented, lower-cased headword equals the query */
} dict_hit_t;

/// Folded key of `in` (UTF-8): NFC-ish, marks dropped, Latin letters with marks -> plain letter, đ -> d, ASCII lower case,
/// separators (space - _ dashes) collapsed to one space, trimmed, cut at DICT_FOLD_MAX bytes. Returns the length.
size_t dict_fold(const char *in, char *out, size_t cap);
/// Lower-case headword for exact-accent ranking (collapsed spaces, cut at DICT_LC_MAX bytes). Returns the length.
size_t dict_lower(const char *in, char *out, size_t cap);

/// Open `<dir>/dict.idx` + `<dir>/dict.dat`. Rejects a wrong magic/version, offsets outside the file, a dict.dat of another size.
dict_err_t dict_open(const char *dir, dict_t **out);
void dict_close(dict_t *d);
uint32_t dict_count(const dict_t *d);
/// Entries for `word`, exact-accent matches first, then file order; up to `max`. Returns the count (0 = none, < 0 on a read error).
int dict_find(dict_t *d, const char *word, dict_hit_t *out, int max);
/// Entry text (UTF-8, NUL-terminated, cleaned for display). Returns the length, < 0 on error.
int dict_read(dict_t *d, const dict_hit_t *hit, char *out, size_t cap);
/// Distinct headwords starting with the folded `prefix` (accented lower-case form when the file has one), up to `max`.
int dict_suggest(dict_t *d, const char *prefix, char (*out)[DICT_LC_MAX + 1], int max);
/// Display cleanup of an entry text in place: control characters -> space (newline kept), 3+ newlines -> 2, trimmed. Returns the length.
size_t dict_clean(char *text);
/// Plain-word candidates of an English word that is not in the dictionary (runs -> run, running -> run, tried -> try, ...),
/// excluding the word itself. Returns the count (<= max), each <= DICT_FOLD_MAX bytes.
int dict_stems(const char *word, char (*out)[DICT_FOLD_MAX + 1], int max);
/// Word tokens of a book text: number of bytes of the word that starts at s[0] (letters of any script, combining marks, an
/// apostrophe between letters), 0 when s[0] starts punctuation, a digit, a space or an inline image (U+FFFC). Never reads past len.
size_t dict_word_len(const char *s, size_t len);
