/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 9: Vietnamese lunar calendar (am lich), pure C, no UI or IO.
 * Algorithm: Ho Ngoc Duc's public lunar-calendar method (new moon from Meeus-style terms, sun longitude for the 11th
 * month), reimplemented here. Vietnam uses UTC+7 to decide the new-moon day, so callers pass the solar date and this
 * file always converts with timezone 7, whatever the device offset is (the device shows UTC+9).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct { int day, month, year; bool leap; } lunar_date_t;

/* Valid for solar years 1900..2199; other input yields {0,0,0,false}. */
lunar_date_t lunar_vi_from_solar(int day, int month, int year);
/* "12/10 ÂL"; a leap month shows "12/6n ÂL". Returns bytes written (cut to fit `cap`). */
size_t lunar_vi_short(const lunar_date_t *d, char *out, size_t cap);
/* "ngày 12 tháng 10 năm Ất Tỵ" (leap month: "tháng 6 nhuận"). */
size_t lunar_vi_full(const lunar_date_t *d, char *out, size_t cap);
