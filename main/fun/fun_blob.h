/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: framed binary records for the tools/games saves (own code for lab-eink-reader).
 * Layout: magic u32, version u16, payload length u16, FNV-1a u32 of the payload, then the payload (little endian,
 * same firmware only: a layout change bumps the version and old saves are simply ignored). Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FUN_BLOB_HEADER 12u

uint32_t fun_fnv1a(const void *data, size_t len);
/// Returns the record size, or 0 when `cap` is too small or `len` > 65535.
size_t fun_blob_pack(uint32_t magic, uint16_t version, const void *data, size_t len, uint8_t *out, size_t cap);
/// True only when magic, version, exact length and checksum match; `data` is untouched otherwise.
bool fun_blob_unpack(uint32_t magic, uint16_t version, const uint8_t *in, size_t n, void *data, size_t len);

/// Local day number (days since 1970-01-01) of a UTC epoch with a fixed offset (KIIKO_LOCAL_UTC_OFFSET, local_time.h).
int32_t fun_local_day(int64_t utc_sec, int32_t offset_sec);
/// 0 = Sunday ... 6 = Saturday.
int fun_weekday(int32_t day);
/// Day number of a civil date, and back (5b-2 habit month view).
int32_t fun_days_from_civil(int y, int m, int d);
void fun_civil_from_days(int32_t day, int *y, int *m, int *d);
/// xorshift32; a zero state is replaced by a constant so the sequence never sticks.
uint32_t fun_rand(uint32_t *state);
/// Uniform-enough value in [0, n) for small n.
uint32_t fun_rand_below(uint32_t *state, uint32_t n);
/// Trim ASCII spaces/tabs/line breaks in place.
void fun_trim(char *s);
/// Copy at most cap-1 bytes without cutting a UTF-8 sequence.
void fun_copy_utf8(char *out, size_t cap, const char *in);
