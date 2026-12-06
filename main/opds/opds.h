/* SPDX-License-Identifier: Apache-2.0
 * OPDS 1.2 (Atom) catalog support for the vi profile: pure parsing and URL helpers (no IO, host-testable).
 * Own implementation for lab-eink-reader; streaming, bounded memory: feed bytes in chunks of any size.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OPDS_URL_MAX 512
#define OPDS_TITLE_MAX 160
#define OPDS_AUTHOR_MAX 96
#define OPDS_SUMMARY_MAX 480
/// Entries kept per fetched page; the rest are counted in `skipped` (the feed's next page still works).
#define OPDS_PAGE_ENTRIES 60
#define OPDS_TAG_MAX 2048
#define OPDS_TEXT_MAX 1024

typedef enum { OPDS_ACQ_NONE, OPDS_ACQ_TXT, OPDS_ACQ_EPUB } opds_acq_t;

typedef struct {
    char title[OPDS_TITLE_MAX];
    char author[OPDS_AUTHOR_MAX];
    char summary[OPDS_SUMMARY_MAX];
    char nav[OPDS_URL_MAX];   ///< subsection/navigation feed href, as written in the feed (unresolved)
    char acq[OPDS_URL_MAX];   ///< acquisition href: first EPUB, else first text/plain
    opds_acq_t acq_type;
    uint32_t acq_length;      ///< `length` attribute in bytes, 0 = unknown
} opds_entry_t;

typedef struct {
    char title[OPDS_TITLE_MAX];
    char next[OPDS_URL_MAX], prev[OPDS_URL_MAX];
    char search[OPDS_URL_MAX]; ///< rel=search href (OpenSearch description, or a direct template)
    bool search_template;      ///< search is already an Atom URL template with {searchTerms}
    char osd_template[OPDS_URL_MAX]; ///< from an OpenSearch description document
    opds_entry_t *entries;     ///< caller-owned array of `capacity`
    unsigned count, capacity, skipped;
} opds_feed_t;

typedef struct {
    opds_feed_t *feed;
    uint8_t state;
    uint8_t quote;
    bool overflow;
    int depth, entry_depth, author_depth, capture_depth;
    char *capture; size_t capture_cap; ///< destination of the current text capture
    bool capture_append;               ///< author: append ", name"
    size_t tag_len, text_len, match;
    char tag[OPDS_TAG_MAX];
    char text[OPDS_TEXT_MAX];
} opds_parser_t;

/// Start parsing into `feed` (entries array and capacity set by the caller; other fields are cleared).
void opds_parser_init(opds_parser_t *p, opds_feed_t *feed);
/// Feed the next chunk of the document. Never fails: malformed input yields fewer fields.
void opds_parser_feed(opds_parser_t *p, const char *data, size_t len);

/// RFC 3986 reference resolution (scheme/authority/absolute path/query/relative + dot segments).
bool opds_url_resolve(const char *base, const char *ref, char *out, size_t cap);
/// Fill an OpenSearch template: {searchTerms} gets the UTF-8 percent-encoded query, optional {x?} params
/// become empty, {startPage}/{startIndex} 1, {count} 20, {language} *, encodings UTF-8.
bool opds_search_fill(const char *tmpl, const char *terms, char *out, size_t cap);
/// Safe FAT file name `<title>.<ext>`: no path separators/reserved characters/control bytes, no leading
/// dots, trimmed, at most ~100 bytes on a UTF-8 boundary; empty title becomes "book".
void opds_safe_filename(const char *title, const char *ext, char *out, size_t cap);
/// Credentials go only over https:// (case-insensitive scheme).
bool opds_credentials_allowed(const char *url);
/// Host part of an absolute URL (lower-case compare helper): copies "host[:port]" into out.
bool opds_url_host(const char *url, char *out, size_t cap);
/// Standard Base64 for "user:pass" (Basic auth). Returns false when out is too small.
bool opds_base64(const char *in, char *out, size_t cap);
