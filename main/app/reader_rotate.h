/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 21: pure logic for the reader's rotation (portrait / landscape left / landscape right) and for the
 * page-frame styles. No hardware, no epdiy: orientation -> frame size, touch + swipe mapping, reader body rectangle and the
 * line segments of each frame style, so the host test can check geometry (no text line under a border).
 *
 * Orientation 0 = system portrait (684x1216), 1 = landscape left (EPD_ROT_LANDSCAPE, 1216x684),
 * 2 = landscape right (EPD_ROT_INVERTED_LANDSCAPE). The touch panel always reports system-portrait coordinates.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { RR_PORTRAIT = 0, RR_LAND_A = 1, RR_LAND_B = 2, RR_ORIENT_COUNT = 3 };
enum { RR_PORTRAIT_W = 684, RR_PORTRAIT_H = 1216 };
enum { RR_SWIPE_L = 0, RR_SWIPE_R, RR_SWIPE_U, RR_SWIPE_D };

/* Frame styles (stored value + 1 in vi_prefs bits 5-6 when the old "page frame" bit is on; old "on" = RR_FRAME_PAPER). */
enum { RR_FRAME_OFF = 0, RR_FRAME_PAPER, RR_FRAME_THIN, RR_FRAME_DOUBLE, RR_FRAME_CORNER, RR_FRAME_COUNT };

typedef struct { int x, y, w, h; } rr_rect_t;
typedef struct { int x0, y0, x1, y1; uint8_t gray; } rr_seg_t;   /* inclusive end points, epd_draw_line style */
enum { RR_SEG_MAX = 24 };

int rr_clamp_orient(int orient);
int rr_next_orient(int orient);                 /* portrait -> A -> B -> portrait */
void rr_dims(int orient, int *w, int *h);       /* logical frame size in this orientation */
/* Touch (system portrait coordinates; inverted = system rotation is INVERTED_PORTRAIT, the real board) -> rotated frame; false outside. */
bool rr_touch(int inverted, int orient, int tx, int ty, int *lx, int *ly);
int rr_swipe(int inverted, int orient, int dir); /* swipe seen on the touch frame -> direction in the rotated frame */

int rr_frame_inset(int style);                  /* text-area inset on every side, 0 when off */
const char *rr_frame_name(int style);           /* Vietnamese label of the style */
/* Border box (inclusive coordinates) of the page sheet. Portrait: fixed sheet between the standard header and footer
 * (wave 9b); landscape: the whole frame above the 12 px progress strip. */
void rr_sheet(int orient, int *x0, int *y0, int *x1, int *y1);
/* Reader body for the current orientation under a frame style (margin = side margin, margin_y = top/bottom margin);
 * frame OFF in landscape = immersive layout (no header, 12 px progress strip). Portrait + OFF is the caller's old layout. */
rr_rect_t rr_body(int orient, int style, int margin, int margin_y);
/* Line segments of a frame style inside rr_sheet(); returns the count (<= RR_SEG_MAX). */
int rr_frame_lines(int orient, int style, rr_seg_t *out, int cap);
