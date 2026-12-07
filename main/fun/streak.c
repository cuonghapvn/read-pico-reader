/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 8: reading-habit log, see streak.h. */
#include "streak.h"
#include <string.h>
#include "fun_blob.h"

static const uint8_t k_threshold[STREAK_THRESHOLD_N] = {1, 5, 10, 15, 30};
static const uint8_t k_goal[STREAK_GOAL_N] = {10, 20, 30, 45, 60};

void streak_init(streak_log_t *l) { memset(l, 0, sizeof(*l)); l->threshold_idx = 1; }

static int slot(const streak_log_t *l, int32_t day) {
    if (!l->last || day > l->last) return -1;
    int64_t i = (int64_t)l->last - day;
    return i < STREAK_DAYS ? (int)i : -1;
}

static bool advance(streak_log_t *l, int32_t day) {
    if (day <= 0) return false;
    if (!l->last) { l->last = day; return true; }
    if (day <= l->last) return slot(l, day) >= 0;
    int64_t d = (int64_t)day - l->last;
    if (d >= STREAK_DAYS) memset(l->sec, 0, sizeof(l->sec));
    else {
        memmove(&l->sec[d], &l->sec[0], (STREAK_DAYS - (size_t)d) * sizeof(l->sec[0]));
        memset(&l->sec[0], 0, (size_t)d * sizeof(l->sec[0]));
    }
    l->last = day;
    return true;
}

bool streak_add(streak_log_t *l, int32_t day, uint32_t seconds) {
    if (!advance(l, day)) return false;
    uint32_t v = (uint32_t)l->sec[l->last - day] + seconds;
    l->sec[l->last - day] = v > 65535u ? 65535u : (uint16_t)v;
    return true;
}

bool streak_raise(streak_log_t *l, int32_t day, uint32_t seconds) {
    if (!advance(l, day)) return false;
    uint16_t v = seconds > 65535u ? 65535u : (uint16_t)seconds;
    if (l->sec[l->last - day] < v) l->sec[l->last - day] = v;
    return true;
}

uint32_t streak_seconds(const streak_log_t *l, int32_t day) {
    int i = slot(l, day);
    return i < 0 ? 0 : l->sec[i];
}

const uint8_t *streak_threshold_choices(void) { return k_threshold; }
const uint8_t *streak_goal_choices(void) { return k_goal; }
int streak_threshold_minutes(const streak_log_t *l) { return k_threshold[l->threshold_idx < STREAK_THRESHOLD_N ? l->threshold_idx : 1]; }
bool streak_set_threshold_index(streak_log_t *l, int idx) {
    if (idx < 0 || idx >= STREAK_THRESHOLD_N) return false;
    l->threshold_idx = (uint8_t)idx;
    return true;
}
int streak_goal_index(int goal_minutes) {
    for (int i = 0; i < STREAK_GOAL_N; ++i) if (k_goal[i] == goal_minutes) return i;
    return -1;
}

bool streak_day_counts(const streak_log_t *l, int32_t day) {
    return streak_seconds(l, day) >= (uint32_t)streak_threshold_minutes(l) * 60u;
}

int streak_current(const streak_log_t *l, int32_t today) {
    int32_t d = streak_day_counts(l, today) ? today : today - 1;
    int n = 0;
    while (n < STREAK_DAYS && streak_day_counts(l, d - n)) ++n;
    return n;
}

int streak_record(const streak_log_t *l, int32_t today) {
    int best = 0, run = 0;
    if (!l->last) return 0;
    int32_t end = today < l->last ? today : l->last;       /* nothing after today counts */
    for (int32_t d = l->last - (STREAK_DAYS - 1); d <= end; ++d) {
        if (streak_day_counts(l, d)) { if (++run > best) best = run; } else run = 0;
    }
    return best;
}

void streak_week(const streak_log_t *l, int32_t today, uint16_t minutes[7], bool future[7]) {
    int32_t start = today - fun_weekday(today);
    for (int i = 0; i < 7; ++i) {
        future[i] = start + i > today;
        minutes[i] = future[i] ? 0 : (uint16_t)(streak_seconds(l, start + i) / 60);
    }
}

int streak_days_in_month(int year, int month) {
    static const uint8_t n[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    return n[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

void streak_month(const streak_log_t *l, int year, int month, int32_t today, int *first_wd, int *days, uint32_t *marks) {
    int32_t first = fun_days_from_civil(year, month, 1);
    int n = streak_days_in_month(year, month);
    *first_wd = fun_weekday(first);
    *days = n;
    *marks = 0;
    for (int d = 0; d < n; ++d)
        if (first + d <= today && streak_day_counts(l, first + d)) *marks |= UINT32_C(1) << d;
}

int streak_heat_level(uint32_t seconds, int goal_minutes) {
    if (seconds < 60) return 0;
    uint32_t m = seconds / 60;
    if (goal_minutes > 0 && m >= (uint32_t)goal_minutes) return 3;
    return goal_minutes > 0 && m * 2 >= (uint32_t)goal_minutes ? 2 : 1;
}

int32_t streak_heat_day(int32_t today, int col, int row) {
    int32_t week_start = today - fun_weekday(today);
    return week_start - (STREAK_HEAT_WEEKS - 1 - col) * 7 + row;
}

void streak_heat_totals(const streak_log_t *l, int32_t today, uint32_t *minutes, int *counting_days) {
    uint64_t sec = 0;
    int n = 0;
    for (int c = 0; c < STREAK_HEAT_WEEKS; ++c)
        for (int r = 0; r < 7; ++r) {
            int32_t d = streak_heat_day(today, c, r);
            if (d > today) continue;
            sec += streak_seconds(l, d);
            n += streak_day_counts(l, d);
        }
    *minutes = (uint32_t)(sec / 60);
    *counting_days = n;
}
