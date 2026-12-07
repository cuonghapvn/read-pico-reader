/* SPDX-License-Identifier: Apache-2.0
 * KOSync finer position inside a chapter (vi profile wave 6c): KOReader xpointer <-> "base character index".
 *
 * Design follows CrossPoint Reader lib/KOReaderSync/ChapterXPathResolver (MIT, Copyright (c) 2025 CrossPoint
 * Reader organization, see LICENSE-CrossPoint.txt): walk the chapter XHTML once, keep the element path with
 * per-parent sibling counters, count text nodes per element, report /body/DocFragment[N]/body/<path>/text().<off>.
 * Differences: a small streaming tokenizer instead of expat (no dependency, fixed memory), and the position is a
 * *base character index* instead of a visible-codepoint offset: whitespace and combining marks are not counted, so
 * the same number comes out of our extracted chapter text (whitespace normalised, NFC or NFD) and out of the raw
 * HTML. Pure C, no IO of its own; the caller supplies the bytes. Host-tested by tools/kosync_xpath_host_test.py.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Supplies the next chunk of the chapter HTML: false = read error, `*got` == 0 = end of data.
typedef bool (*kosync_xp_read_t)(void *ctx, void *buf, size_t cap, size_t *got);

/// Base-character index `base_index` (0-based, in body text only) -> "/body/DocFragment[chapter1]/body/<path>/text().<off>".
/// `chapter1` is the 1-based spine number. False when the HTML is malformed, too deep, the index is past the end, or
/// `cap` is too small: the caller keeps the plain "/body/DocFragment[N]/body" + percentage.
bool kosync_xp_locate(kosync_xp_read_t rd, void *ctx, uint32_t chapter1, uint32_t base_index, char *out, size_t cap);
/// KOReader xpointer -> base-character index of that place (the number of base characters before it). False when the
/// xpointer cannot be parsed or does not exist in this chapter. The DocFragment number is NOT checked here.
bool kosync_xp_resolve(kosync_xp_read_t rd, void *ctx, const char *xpath, uint32_t *base_index);

/// Base characters (not whitespace, not a combining mark) in utf8[0..len).
uint32_t kosync_xp_base_count(const char *utf8, size_t len);
/// Byte offset in utf8[0..len) of base character number `base_index`; false when the text has fewer.
bool kosync_xp_text_offset(const char *utf8, size_t len, uint32_t base_index, size_t *byte_off);
/// 1-based DocFragment number of an xpointer, 0 when absent/invalid.
uint32_t kosync_xp_fragment(const char *xpath);
