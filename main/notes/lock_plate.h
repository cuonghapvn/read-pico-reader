/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 11: lock-screen style 5 "Bảng tên" (name plate) and style 6 "Thẻ ID" (contact card, QR on the back).
 * Own code. Pure part (no UI, no NVS): the settings struct and its cleaning/versioned blob, plate text choice, auto text
 * fit, frame/layout bounds, vCard 3.0 text and the QR encoder call (Nayuki qrcodegen, shipped by the espressif/qrcode
 * component, ECC level M, byte mode UTF-8). Personal data lives only in this struct (NVS), never in source.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "notes_text.h"

#define LP_STYLE_PLATE 5
#define LP_STYLE_CARD 6
#define LP_CHARS 40            /* custom text, second line, name, note: characters (code points) */
#define LP_PHONE_CHARS 20
#define LP_EMAIL_CHARS 60
#define LP_FRAMES 4            /* 0 thin, 1 double, 2 rounded, 3 bold block */
#define LP_ORIENTS 3           /* 0 portrait, 1 landscape, 2 landscape flipped */
#define LP_TEXT_CUSTOM 3       /* text_sel: 0..2 presets, 3 = custom */
#define LP_BUF 124             /* 40 x 3 bytes + NUL (UTF-8 of Vietnamese is 2-3 bytes) */
#define LP_VCARD_MAX 768
#define LP_QR_BUF 1180         /* qrcodegen_BUFFER_LEN_FOR_VERSION(20) */
#define LP_QR_MAX_VERSION 20
#define LP_ID_CHARS 20         /* wave 24: ID number printed as a Code 128 barcode on the card front */
#define LP_ID_BUF 24

typedef struct {
    uint8_t text_sel, orient, frame, card_orient, card_back;
    uint8_t note_frame;     /* wave 24: pinned-note frame 0..3 (lock_extra.h); v1 blobs read it as 0 */
    uint8_t avatar_rev;     /* wave 24: 0 = no photo on the card, 1..255 = photo cached on TF; bumped by every "Chọn ảnh" so a cached lock frame goes stale */
    uint8_t reserved;       /* wave 24: always 0 (the barcode shows whenever idnum is not empty) */
    char custom[LP_BUF], line2[LP_BUF];
    char name[LP_BUF], phone[24], email[64], note[LP_BUF];
    char idnum[LP_ID_BUF];  /* wave 24, v2 blob only; printable ASCII, empty = none */
} lock_plate_t;

void lp_defaults(lock_plate_t *p);
/// Cleans one text field into dst: control characters dropped (newline/tab -> space), invalid UTF-8 cut, trimmed, at most
/// max_chars code points and cap-1 bytes. Returns the new length.
size_t lp_clean(char *dst, size_t cap, size_t max_chars, const char *src);
/// Clamps every enum and cleans every string (used after load and before save).
void lp_sanitize(lock_plate_t *p);
/// Versioned blob (magic, version, FNV-1a trailer). encode writes version 2 and returns the size (0 if cap is too small);
/// decode also reads a version 1 blob (wave 11, no idnum: new fields zero) and refuses a wrong size/magic/version/checksum,
/// leaving *p untouched.
size_t lp_encode(const lock_plate_t *p, uint8_t *out, size_t cap);
bool lp_decode(lock_plate_t *p, const uint8_t *in, size_t len);

/// Text shown large on the plate: preset or custom (an empty custom text falls back to the first preset).
const char *lp_plate_text(const lock_plate_t *p);
const char *lp_preset(int index);

typedef struct { int (*eff_px)(int px); int (*width)(int eff_px, const char *s, size_t len, void *ctx); } lp_metrics_t;
/// Biggest size of `sizes` (descending) whose wrapped text fits box_w x box_h with no word broken across lines; the smallest
/// size is used (and may overflow, `*fits` false) when none fits. Returns the line count (spans filled), `*out_px` = size.
int lp_fit(const char *text, int box_w, int box_h, const int *sizes, int nsizes, const lp_metrics_t *m, void *ctx,
           text_span_t *spans, int max_spans, int *out_px, bool *fits);

typedef struct { int x, y, w, h; } lp_rect_t;
/// Plate layout inside a W x H canvas: frame rect, main text box, second-line box (h = 0 when there is no second line).
void lp_layout(int W, int H, int frame, bool has_line2, lp_rect_t *frame_r, lp_rect_t *main_r, lp_rect_t *line2_r);

/// vCard 3.0 text (CRLF) from name/phone/email/note, values escaped (backslash, comma, semicolon, newline). Returns the
/// length, or 0 when every field is empty or out does not fit.
size_t lp_vcard(const lock_plate_t *p, char *out, size_t cap);
/// QR (ECC M, versions 1..LP_QR_MAX_VERSION) into qr[LP_QR_BUF] with the qrcodegen layout; returns the side or 0.
int lp_qr_encode(const char *text, uint8_t *qr, uint8_t *tmp);
bool lp_qr_module(const uint8_t *qr, int x, int y);
