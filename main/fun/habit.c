/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: habit tracker, see habit.h. */
#include "habit.h"
#include <string.h>
#include "fun_blob.h"

void habit_init(habit_list_t *l, int32_t today) { memset(l, 0, sizeof(*l)); l->last_day = today; }
bool habit_sanitize(habit_list_t *l) {
    bool ok = l->count <= HABIT_MAX;
    if (!ok) l->count = HABIT_MAX;
    for (int i = 0; i < HABIT_MAX; ++i) l->items[i].name[HABIT_NAME - 1] = 0;
    return ok;
}
void habit_sync(habit_list_t *l, int32_t today) {
    int64_t gap = (int64_t)today - l->last_day;
    if (gap <= 0) return;                      /* same day, or the clock went back: keep history */
    for (int i = 0; i < l->count; ++i) l->items[i].bits = gap >= HABIT_HISTORY ? 0 : l->items[i].bits << gap;
    l->last_day = today;
}
bool habit_add(habit_list_t *l, const char *name, int32_t today) {
    char tmp[HABIT_NAME];
    fun_copy_utf8(tmp, sizeof(tmp), name);
    fun_trim(tmp);
    if (!tmp[0] || l->count >= HABIT_MAX) return false;
    habit_sync(l, today);
    habit_t *h = &l->items[l->count++];
    memset(h, 0, sizeof(*h));
    memcpy(h->name, tmp, sizeof(tmp));
    return true;
}
bool habit_remove(habit_list_t *l, int index) {
    if (index < 0 || index >= l->count) return false;
    memmove(&l->items[index], &l->items[index + 1], (size_t)(l->count - index - 1) * sizeof(habit_t));
    memset(&l->items[--l->count], 0, sizeof(habit_t));
    return true;
}
static int offset(const habit_list_t *l, int32_t day) { int64_t o = (int64_t)l->last_day - day; return o < 0 || o >= HABIT_HISTORY ? -1 : (int)o; }
bool habit_toggle(habit_list_t *l, int index, int32_t day, int32_t today) {
    if (index < 0 || index >= l->count) return false;
    habit_sync(l, today);
    int o = offset(l, day);
    if (o < 0 || day > today) return false;
    l->items[index].bits ^= 1ull << o;
    return true;
}
bool habit_done(const habit_list_t *l, int index, int32_t day, int32_t today) {
    if (index < 0 || index >= l->count || day > today) return false;
    int o = offset(l, day);
    return o >= 0 && (l->items[index].bits >> o & 1u);
}
int habit_streak(const habit_list_t *l, int index, int32_t today) {
    if (index < 0 || index >= l->count) return 0;
    int32_t day = habit_done(l, index, today, today) ? today : today - 1;
    int n = 0;
    while (n < HABIT_HISTORY && habit_done(l, index, day - n, today)) n++;
    return n;
}

habit_month_t habit_month(int32_t today, int delta) {
    int y, m, d;
    fun_civil_from_days(today, &y, &m, &d);
    int idx = y * 12 + (m - 1) + delta;
    habit_month_t r;
    r.year = idx / 12; r.month = idx % 12 + 1;
    r.first = fun_days_from_civil(r.year, r.month, 1);
    int ny = r.month == 12 ? r.year + 1 : r.year, nm = r.month == 12 ? 1 : r.month + 1;
    r.days = (int)(fun_days_from_civil(ny, nm, 1) - r.first);
    r.lead = (fun_weekday(r.first) + 6) % 7;      /* Monday = 0 */
    return r;
}
int habit_month_min_delta(int32_t today) {
    int y0, m0, y1, m1, d;
    fun_civil_from_days(today, &y0, &m0, &d);
    fun_civil_from_days(today - (HABIT_HISTORY - 1), &y1, &m1, &d);
    return (y1 * 12 + m1) - (y0 * 12 + m0);
}
bool habit_editable(int32_t day, int32_t today) { return day <= today && day > today - HABIT_EDIT_DAYS; }
