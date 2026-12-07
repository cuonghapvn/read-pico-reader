/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 8: reading-habit log (own code for lab-eink-reader). Upstream keeps only a 32-day ring of reading time
 * in NVS (`reading_ms`, book_ticket_data.inc), too short for a record streak or a 24-week heat map, so this log keeps
 * seconds per local day for STREAK_DAYS days (6 years, 4.4 KB). It is fed by book_ticket_record() (same day numbers,
 * same UTC offset: main/app/local_time.h) and merged with the NVS ring by max(), so a lost write is repaired for the last
 * 32 days. Pure C, host-tested by tools/streak_host_test.py. A "day" is a local day number (days since 1970-01-01).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define STREAK_DAYS 2190
#define STREAK_HEAT_WEEKS 24
#define STREAK_THRESHOLD_N 5
#define STREAK_GOAL_N 5

typedef struct {
    int32_t last;                 /* newest day tracked, 0 = nothing yet */
    uint8_t threshold_idx;        /* index into streak_threshold_choices() */
    uint8_t pad[3];
    uint16_t sec[STREAK_DAYS];    /* sec[i] = seconds read on day last - i (saturates at 65535) */
} streak_log_t;

void streak_init(streak_log_t *l);
/// Add seconds to a day; a newer day moves the window forward. Days older than the window are dropped (false).
bool streak_add(streak_log_t *l, int32_t day, uint32_t seconds);
/// Raise a day to at least `seconds` (merge with the NVS ring); never lowers a value.
bool streak_raise(streak_log_t *l, int32_t day, uint32_t seconds);
uint32_t streak_seconds(const streak_log_t *l, int32_t day);

const uint8_t *streak_threshold_choices(void);   /* minutes: 1 5 10 15 30 (default index 1 = 5) */
const uint8_t *streak_goal_choices(void);        /* minutes: 10 20 30 45 60 */
int streak_threshold_minutes(const streak_log_t *l);
bool streak_set_threshold_index(streak_log_t *l, int idx);
int streak_goal_index(int goal_minutes);         /* -1 when not one of the choices */

/// A day counts when seconds >= threshold minutes * 60.
bool streak_day_counts(const streak_log_t *l, int32_t day);
/// Consecutive counting days ending today; while today does not count yet the run ending yesterday is shown (not broken until midnight).
int streak_current(const streak_log_t *l, int32_t today);
/// Longest run of counting days in the log (up to today).
int streak_record(const streak_log_t *l, int32_t today);

/// Week containing `today`, Sunday first (vi calendar CN T2..T7). minutes[i] = whole minutes, future[i] = after today.
void streak_week(const streak_log_t *l, int32_t today, uint16_t minutes[7], bool future[7]);
/// Month calendar: first weekday (0 = Sunday), days in month, bit d-1 set = counting day, today's day number or 0.
void streak_month(const streak_log_t *l, int year, int month, int32_t today, int *first_wd, int *days, uint32_t *marks);
int streak_days_in_month(int year, int month);
/// 0 nothing (< 1 min), 1 under half the goal, 2 under the goal, 3 goal reached.
int streak_heat_level(uint32_t seconds, int goal_minutes);
/// Day number of heat-map cell (col 0..23 oldest..current week, row 0..6 Sunday..Saturday); the cell is in the future when > today.
int32_t streak_heat_day(int32_t today, int col, int row);
/// Totals over the 24 heat-map weeks up to today: minutes read and days that count.
void streak_heat_totals(const streak_log_t *l, int32_t today, uint32_t *minutes, int *counting_days);

/// Record framing (fun_blob): magic/version of `/sdcard/.readpico/stats/days.bin`.
#define STREAK_MAGIC UINT32_C(0x53545231)
#define STREAK_VERSION 1
