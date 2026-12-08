/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 24: pure helpers for the pinned-note frames and the ID card photo/barcode. Own code, no UI, no I/O.
 *  - le_note_geom(): geometry of the 4 pinned-note frames on the 684x1216 canvas (paper, text body, header, footer and the
 *    rectangles the decoration occupies); the drawing code paints exactly those rectangles, so the text box never meets them.
 *  - Code 128 set B encoder (modules 1 = bar), ASCII 32..126, 1..LE_ID_MAX characters.
 *  - Avatar: centre-crop + box scale of a gray image to LE_AV x LE_AV, Floyd-Steinberg to 4 panel greys, 2 bits per pixel,
 *    checksummed file image (header + data + FNV trailer).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LE_NOTE_FRAMES 4        /* 0 vé xé, 1 kẹp giấy, 2 sổ lò xo, 3 giấy nhớ */
#define LE_CANVAS_W 684
#define LE_CANVAS_H 1216
#define LE_MAX_DECO 12

typedef struct { int x, y, w, h; } le_rect_t;
typedef struct {
    le_rect_t paper, body, head, foot;
    le_rect_t deco[LE_MAX_DECO];
    int ndeco;
} le_note_geom_t;

/// Fills g for frame (out of range = 0). All rectangles lie inside the canvas; body/head/foot never intersect a deco rectangle.
void le_note_geom(int frame, le_note_geom_t *g);
bool le_rect_hit(le_rect_t a, le_rect_t b);

#define LE_ID_MAX 20
#define LE_C128_MAX_MODULES ((LE_ID_MAX + 3) * 11 + 13)
/// True for 1..LE_ID_MAX characters, all printable ASCII (32..126).
bool le_c128_valid(const char *s);
/// Code 128 B symbol (start B, data, checksum, stop) as modules (1 = bar, 0 = space), without quiet zone. Returns the module
/// count (<= LE_C128_MAX_MODULES) or 0 when the text is not valid or cap is too small.
int le_c128_encode(const char *s, uint8_t *modules, int cap);
/// Element widths ("212222", stop has 7) of symbol value 0..106, for tests and drawing; "" when out of range.
const char *le_c128_pattern(int value);
/// Check value (mod 103) of the text for start B; -1 when invalid.
int le_c128_checksum(const char *s);

#define LE_AV 192
#define LE_AV_BYTES (LE_AV * LE_AV / 4)
#define LE_AV_FILE (16 + LE_AV_BYTES + 4)
/// Centre-crops a sw x sh gray image to a square and box-scales it to LE_AV x LE_AV into out[LE_AV*LE_AV]. False on bad sizes.
bool le_avatar_scale(const uint8_t *gray, int sw, int sh, uint8_t *out);
/// Floyd-Steinberg to 4 levels (0, 85, 170, 255), packed 4 pixels per byte (first pixel in the high bits). `work` needs
/// 2 * (LE_AV + 2) ints.
void le_avatar_dither(const uint8_t *gray, uint8_t *packed, int *work);
/// Pixel level 0..3 and its gray value.
int le_avatar_px(const uint8_t *packed, int x, int y);
uint8_t le_avatar_gray(int level);
/// File image: magic, size, packed data, FNV-1a trailer. encode returns LE_AV_FILE (0 if cap is smaller); decode refuses any
/// other size/magic/checksum and leaves packed untouched.
size_t le_avatar_encode(const uint8_t *packed, uint8_t *out, size_t cap);
bool le_avatar_decode(const uint8_t *in, size_t len, uint8_t *packed);
