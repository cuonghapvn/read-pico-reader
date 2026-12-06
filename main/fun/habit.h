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
