/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 20: shared dictionary result view (own code). One state for the whole firmware: the word, the two
 * dictionaries on the TF card (/.readpico/dict/vi-vi = Việt–Việt, /.readpico/dict/en-vi = Anh–Việt, built by
 * tools/dict_build.py), the hits, the wrapped entry text of the shown tab and the page. Drawn into a body rectangle so the
 * reader sheet (book_reader_dict.inc) and the "Tra từ" page of the Ghi chú tile (app_fun_dict.c) look and act the same.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "ui_kit.h"

#define DICT_ROOT "/sdcard/.readpico/dict"

typedef enum { DV_NONE, DV_REDRAW, DV_RIGHT } dv_act_t;   /* DV_RIGHT: the right-hand button was tapped (the host decides: close / back / new word) */

/// Close the dictionaries and forget the word (call when the sheet or page goes away; the card may be removed after this).
void dv_release(void);
/// Look `word` up in both dictionaries (the one that fits the word first), show the best tab. Opens the files on first use.
void dv_lookup(const char *word);
const char *dv_word(void);
bool dv_has_result(void);
/// Draw tabs, headword, entry text, pager, message and the two buttons (left "Lưu vào Ghi chú", right `right_label`)
/// into `body` (x 36, width 612; the text area ends at y 1036, buttons at y 1141).
void dv_draw(uint8_t *fb, EpdRect body, const char *right_label);
/// Tap handling for the area drawn by dv_draw (same `body`).
dv_act_t dv_tap(int x, int y, EpdRect body);
/// Vertical swipe on the text (dir 2 = up = next page, 3 = down = previous). True when the page changed.
bool dv_swipe(int dir);
/// Book title put into the saved note (empty = none); kept across lookups.
void dv_set_book(const char *title);
/// Append the shown entry to Ghi chú as a note (with the book title when set). The message is shown on the page.
void dv_save_note(void);
/// The page asks for a redraw when the text size preference changed since the wrap (call from render; cheap).
void dv_refresh_layout(void);
