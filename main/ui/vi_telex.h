/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile: Telex input engine, pure C with no UI, heap or IO dependency (used by ui_keyboard.c).
 *
 * Keys: aa->a^  aw->a(  ee->e^  oo->o^  ow->o+  uw->u+  dd->d-  (also uow->u+o+)
 *       tones s f r x j = sac huyen hoi nga nang, z clears the tone. Typing the same modifier/tone again undoes it
 *       and keeps the key as a plain letter ("ass" -> "as", "aaa" -> "aa").
 * Tone placement is the modern rule, one rule for every word:
 *   1. a vowel with a vowel mark (a^ a( e^ o^ o+ u+) takes the tone; with two (u+o+) the last one;
 *   2. else one vowel: it; two vowels: the second when a final consonant follows (toán, hoàn), otherwise the first
 *      (modern style: hòa, khỏe, thủy, mái, tào, mía); three vowels: the middle one (ngoài);
 *   "qu" and "gi" keep u/i as consonants (qua, gia).
 * Works on the current word only: the letters right before the caret. Case is preserved. The tone is re-placed
 * after every key, so hòa + n becomes hoàn.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Byte offset where the word ending at text[cursor] starts (letters: ASCII A-Z/a-z and Vietnamese vowels/d-stroke). */
size_t vi_telex_word_start(const char *text, size_t cursor);

/* Apply `key` (ASCII letter) to the NUL-free UTF-8 `word` (length `len`); writes the new word including the key
 * effect to `out` (NUL-terminated) and returns its length. Returns 0 when the input cannot be handled (key not a
 * letter, word with a foreign character or over 31 letters, `cap` too small): the caller then inserts the key as is. */
size_t vi_telex_feed(const char *word, size_t len, char key, char *out, size_t cap);

/* Wave 9 auto-capitalise: true when the next letter typed at `cursor` should be upper case, i.e. the caret is at the very
 * start of the text, or right after ". ", "! " or "? " (one or more spaces, no other character in between). Pure, same
 * guard as the engine. The keyboard uses it only for normal text fields, never for password/URL/user-name fields. */
bool vi_autocap_wanted(const char *text, size_t cursor);
