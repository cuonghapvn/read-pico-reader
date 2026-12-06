/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: habit tracker (own code). Up to 8 habits, each with a 64-day done bitmap where bit 0 is the
 * list's `last_day` (a local day number, see fun_local_day). habit_sync() shifts every bitmap when the day changes,
 * so month and year boundaries need no calendar logic. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define HABIT_MAX 8
#define HABIT_NAME 40
#define HABIT_HISTORY 64

typedef struct {
    char name[HABIT_NAME];
    uint64_t bits;
} habit_t;

typedef struct {
    uint8_t count;
    uint8_t reserved[3];
    int32_t last_day;
    habit_t items[HABIT_MAX];
} habit_list_t;

void habit_init(habit_list_t *l, int32_t today);
/// Repair a loaded list (count range, terminated names); returns false when it had to drop data.
bool habit_sanitize(habit_list_t *l);
/// Re-anchor every bitmap on `today` (days in between count as not done). A clock moved back keeps the data as is.
void habit_sync(habit_list_t *l, int32_t today);
/// Trimmed, non-empty, list not full; name cut at a UTF-8 boundary.
bool habit_add(habit_list_t *l, const char *name, int32_t today);
bool habit_remove(habit_list_t *l, int index);
/// Toggle `day` (today or up to 63 days back); false when out of range.
bool habit_toggle(habit_list_t *l, int index, int32_t day, int32_t today);
bool habit_done(const habit_list_t *l, int index, int32_t day, int32_t today);
/// Consecutive done days ending today, or ending yesterday while today is still open. Capped at HABIT_HISTORY.
int habit_streak(const habit_list_t *l, int index, int32_t today);

/* wave 5b-2: month view */
#define HABIT_EDIT_DAYS 7   /* today and the 6 days before can be toggled from the month view */
typedef struct {
    int year, month;        /* month 1..12 */
    int32_t first;          /* day number of the 1st */
    int days;               /* days in the month */
    int lead;               /* blank cells before the 1st in a Monday-first week (0..6) */
} habit_month_t;
/// Layout of the month `delta` months from the month containing `today` (delta <= 0 for the past).
habit_month_t habit_month(int32_t today, int delta);
/// Most negative delta whose month still holds a day of the stored history (today - HABIT_HISTORY + 1).
int habit_month_min_delta(int32_t today);
/// True for today and the HABIT_EDIT_DAYS - 1 days before it.
bool habit_editable(int32_t day, int32_t today);
