/* SPDX-License-Identifier: Apache-2.0
 * KOSync (KOReader progress sync) core, vi profile wave 6a. Pure C, no IO except reading the book file for the
 * document id; host-tested by tools/kosync_host_test.py.
 *
 * Portions are ported from CrossPoint Reader (lib/KOReaderSync: KOReaderDocumentId, ProgressMapper,
 * ProgressComparison), MIT, Copyright (c) 2025 CrossPoint Reader organization. See LICENSE-CrossPoint.txt.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---------- MD5 (RFC 1321; the same code runs on the device and in host tests) ---------- */
typedef struct { uint32_t s[4]; uint64_t bytes; uint8_t buf[64]; } kosync_md5_t;
void kosync_md5_init(kosync_md5_t *c);
void kosync_md5_update(kosync_md5_t *c, const void *data, size_t len);
/// Lowercase hex, NUL terminated (33 bytes).
void kosync_md5_hex(kosync_md5_t *c, char out[33]);
void kosync_md5_string(const char *s, char out[33]);

/* ---------- document id ---------- */
/// KOReader partial MD5: 1024 bytes at offsets 0, 1024, 4096, ... 1 MiB (1024 << 2i, i = 0..10) that lie inside the file.
bool kosync_doc_id_content(const char *path, char out[33]);
/// MD5 of the file name (text after the last '/').
bool kosync_doc_id_filename(const char *path, char out[33]);
bool kosync_doc_id_valid(const char *id);

/* ---------- account ---------- */
#define KOSYNC_DEFAULT_SERVER "https://sync.koreader.rocks"
#define KOSYNC_SERVER_MAX 160
#define KOSYNC_USER_MAX 64
enum { KOSYNC_MATCH_CONTENT = 0, KOSYNC_MATCH_FILENAME = 1 };
typedef struct {
    char server[KOSYNC_SERVER_MAX]; ///< base URL, no trailing '/'
    char user[KOSYNC_USER_MAX];
    char key[33];                   ///< md5 hex of the password; the password itself is never stored
    char device_id[33];             ///< random, made on first save
    uint8_t match;                  ///< KOSYNC_MATCH_*
} kosync_cfg_t;
void kosync_cfg_defaults(kosync_cfg_t *c);
bool kosync_cfg_has_account(const kosync_cfg_t *c);
/// http:// or https:// with a host (no user-info, spaces or control bytes), shorter than `cap`.
bool kosync_url_valid(const char *url, size_t cap);
/// The key may travel only over https://, or over http:// to a literal private IPv4 address (10/8, 172.16/12,
/// 192.168/16, 127/8). Public hosts and names over http:// are refused.
bool kosync_url_key_allowed(const char *url);
/// Strip spaces and trailing '/' in place.
void kosync_url_normalize(char *url);
/// NULL = ok, else a Vietnamese message (server URL, user without control bytes, key is 32 hex).
const char *kosync_cfg_check(const kosync_cfg_t *c);

/// Doc id for the account's match mode (KOSYNC_MATCH_*); false when the file cannot be read.
bool kosync_doc_id(const kosync_cfg_t *c, const char *path, char out[33]);

/* ---------- progress JSON ---------- */
typedef struct {
    char progress[160];   ///< KOReader locator, e.g. /body/DocFragment[3]/body
    float percentage;     ///< 0..1
    char device[48];
    char device_id[48];
    int64_t timestamp;    ///< server clock, seconds (0 when absent)
} kosync_progress_t;
/// PUT body. Returns its length, 0 when `cap` is too small.
size_t kosync_json_build_progress(char *out, size_t cap, const char *doc, const kosync_progress_t *p);
/// Reads the top-level keys progress, percentage, device, device_id, timestamp; false when not an object or
/// neither progress nor percentage is present. Unknown keys and nested values are skipped.
bool kosync_json_parse_progress(const char *json, size_t len, kosync_progress_t *out);

/* ---------- position mapping (chapter + percentage; fine xpath resolution is wave 6b) ---------- */
typedef struct {
    uint32_t chapters;                                  ///< spine items, >= 1 (a TXT book is one chapter)
    uint32_t total;                                     ///< source bytes of the whole book, > 0
    uint32_t (*start)(void *ctx, uint32_t chapter);     ///< source bytes before `chapter`
    void *ctx;
} kosync_layout_t;
/// Our position (chapter, byte offset inside it) -> "/body/DocFragment[N]/body" + whole-book fraction.
bool kosync_to_remote(const kosync_layout_t *l, uint32_t chapter, uint32_t byte_off, char *xpath, size_t cap, float *pct);
/// KOReader position -> chapter + byte offset. A DocFragment[N] in range picks the chapter (offset from the
/// percentage when it falls inside that chapter, else 0); otherwise the chapter comes from the percentage.
/// `chapter_from_xpath` (optional) tells which one happened.
bool kosync_from_remote(const kosync_layout_t *l, const char *xpath, float pct, uint32_t *chapter, uint32_t *byte_off,
                        bool *chapter_from_xpath);
typedef enum { KOSYNC_SAME, KOSYNC_LOCAL_AHEAD, KOSYNC_REMOTE_AHEAD } kosync_cmp_t;
/// Differences up to 0.001 (0.1 %) count as the same place.
kosync_cmp_t kosync_compare(float local_pct, float remote_pct);

/* ---------- wave 6b: sync decision + book position helpers ---------- */
typedef enum { KOSYNC_PLAN_SAME, KOSYNC_PLAN_PUSH, KOSYNC_PLAN_ASK } kosync_plan_t;
/// What a pull result means: no remote progress yet -> PUSH; same place -> SAME; ours ahead -> PUSH; remote ahead
/// -> ASK (offer the jump), except when the remote entry was written by this very device (`remote_is_self`): then
/// the user simply went back, so ours wins -> PUSH.
kosync_plan_t kosync_plan(bool have_remote, float local_pct, float remote_pct, bool remote_is_self);
/// Short Vietnamese place text: "chương 3/12 · 25%" (chapters == 1: "25%"). `pct` 0..1.
void kosync_describe(uint32_t chapters, uint32_t chapter, float pct, char *out, size_t cap);
/// Source offset from the book start -> chapter + offset inside it (the last chapter whose start <= `abs`).
bool kosync_split_abs(const kosync_layout_t *l, uint32_t abs, uint32_t *chapter, uint32_t *byte_off);
