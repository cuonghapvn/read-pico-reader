/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7a: text helpers for notes and quotes (own code). `quote_split` cuts a page of book text into
 * sentences (the units a reader picks a quote from); `text_wrap` breaks a text into lines for a given pixel width through
 * a caller-supplied width function (so it is host-testable). Pure C, byte offsets into the input.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define QUOTE_SENTENCE_SOFT 240   /* a sentence without a terminator is cut at a space/char after this many bytes */

typedef struct { uint32_t start, end; } text_span_t;

/// Sentences of s[0..len): ends after . ! ? … 。！？ (+ closing quotes), at a newline, or by the soft cap. Whitespace and
/// U+FFFC (inline image) are trimmed; spans with fewer than 2 visible characters are dropped. Returns the count (<= max).
int quote_split(const char *s, size_t len, text_span_t *out, int max);

typedef int (*text_width_fn)(const char *s, size_t len, void *ctx);
/// Greedy line breaking at spaces (a word wider than max_w breaks by character; a newline forces a break). Returns the
/// number of lines (<= max); remaining text is dropped when max is reached.
int text_wrap(const char *s, size_t len, int max_w, text_width_fn width, void *ctx, text_span_t *out, int max);
