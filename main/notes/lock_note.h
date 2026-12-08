/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7b: lock-screen style 4 "Ghi chú ghim" (own code). Draws the pinned note or quote large inside a frame.
 * Source: the one-item copy `pinned.bin` that main/notes/notes_store.c keeps next to notes.bin (never the 200-item lists,
 * never a card scan): one small file read, a few KB of heap, freed before return. Nothing pinned or an unreadable copy
 * draws a placeholder card (the style stays selectable and the lock always has a picture). Always returns true.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

bool lock_note_draw(uint8_t *framebuffer);

/// Wave 24: the same picture scaled by num/den with its top-left at (ox, oy) (settings preview). `frame` 0..3, `text` the note.
/// Draws only inside the scaled 684x1216 canvas.
void lock_note_preview(uint8_t *framebuffer, int frame, int ox, int oy, int num, int den, const char *text);
