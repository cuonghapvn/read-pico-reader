/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Pomodoro state machine, see pomodoro.h. */
#include "pomodoro.h"
#include <string.h>
#include "fun_blob.h"
#include "local_time.h"

static uint8_t clamp_min(int v) { return (uint8_t)(v < POMO_MIN_MINUTES ? POMO_MIN_MINUTES : v > POMO_MAX_MINUTES ? POMO_MAX_MINUTES : v); }

void pomo_init(pomo_t *p) {
    memset(p, 0, sizeof(*p));
    p->work_min = 25; p->break_min = 5; p->long_min = 15; p->per_long = 4;
}
void pomo_sanitize(pomo_t *p) {
    p->work_min = clamp_min(p->work_min); p->break_min = clamp_min(p->break_min); p->long_min = clamp_min(p->long_min);
    if (p->per_long < 1 || p->per_long > 8) p->per_long = 4;
    if (p->phase > POMO_LONG) p->phase = POMO_IDLE;
    if (p->phase == POMO_IDLE) p->paused = 0;
    p->paused = p->paused ? 1 : 0;
    int32_t len = pomo_phase_seconds(p, (pomo_phase_t)p->phase);
    if (p->paused_left < 0 || p->paused_left > len) p->paused_left = len;
}
int32_t pomo_phase_seconds(const pomo_t *p, pomo_phase_t phase) {
    return phase == POMO_WORK ? p->work_min * 60 : phase == POMO_BREAK ? p->break_min * 60 : phase == POMO_LONG ? p->long_min * 60 : 0;
}
static void enter(pomo_t *p, pomo_phase_t phase, int64_t from) {
    p->phase = (uint8_t)phase; p->paused = 0;
    p->phase_end = from + pomo_phase_seconds(p, phase);
}
void pomo_start(pomo_t *p, int64_t now) { p->cycles = 0; enter(p, POMO_WORK, now); }
void pomo_pause(pomo_t *p, int64_t now) {
    if (p->phase == POMO_IDLE || p->paused) return;
    pomo_advance(p, now);
    if (p->phase == POMO_IDLE) return;
    p->paused_left = pomo_remaining(p, now);
    p->paused = 1;
}
void pomo_resume(pomo_t *p, int64_t now) {
    if (p->phase == POMO_IDLE || !p->paused) return;
    p->paused = 0;
    p->phase_end = now + p->paused_left;
}
void pomo_stop(pomo_t *p) { p->phase = POMO_IDLE; p->paused = 0; p->cycles = 0; p->phase_end = 0; p->paused_left = 0; }

/// Move to the phase after the current one, starting at `at`.
static void next(pomo_t *p, int64_t at, bool completed) {
    if (p->phase == POMO_WORK) {
        if (completed) {
            p->cycles++;
            int32_t day = fun_local_day(at, KIIKO_LOCAL_UTC_OFFSET);   /* counted on the day the phase ended */
            if (day != p->done_day) { p->done_day = day; p->done_today = 0; }
            if (p->done_today < 999) p->done_today++;
        }
        if (completed && p->cycles % p->per_long == 0) enter(p, POMO_LONG, at);
        else enter(p, POMO_BREAK, at);
    } else if (p->phase == POMO_LONG) {
        p->phase = POMO_IDLE; p->paused = 0;     /* set finished: keep `cycles` for the end screen */
    } else enter(p, POMO_WORK, at);
}
void pomo_skip(pomo_t *p, int64_t now) {
    if (p->phase == POMO_IDLE) return;
    next(p, now, false);
}
int pomo_advance(pomo_t *p, int64_t now) {
    int changes = 0;
    while (p->phase != POMO_IDLE && !p->paused && now >= p->phase_end && changes < 64) {
        next(p, p->phase_end, true);              /* chain from the scheduled end, not from now */
        changes++;
    }
    return changes;
}
int32_t pomo_remaining(const pomo_t *p, int64_t now) {
    if (p->phase == POMO_IDLE) return 0;
    if (p->paused) return p->paused_left;
    int64_t left = p->phase_end - now;
    return left < 0 ? 0 : (int32_t)left;
}
int pomo_display_minutes(const pomo_t *p, int64_t now) { return (int)((pomo_remaining(p, now) + 59) / 60); }
bool pomo_adjust(pomo_t *p, int which, int delta) {
    uint8_t *v = which == 0 ? &p->work_min : which == 1 ? &p->break_min : &p->long_min;
    uint8_t n = clamp_min(*v + delta);
    if (n == *v) return false;
    *v = n;
    return true;
}
static const uint8_t PRESETS[2][3] = {{25, 5, 15}, {50, 10, 30}};
bool pomo_preset(pomo_t *p, int which) {
    if (which < 0 || which > 1) return false;
    p->work_min = PRESETS[which][0]; p->break_min = PRESETS[which][1]; p->long_min = PRESETS[which][2];
    return true;
}
int pomo_preset_index(const pomo_t *p) {
    for (int i = 0; i < 2; ++i)
        if (p->work_min == PRESETS[i][0] && p->break_min == PRESETS[i][1] && p->long_min == PRESETS[i][2]) return i;
    return -1;
}
int pomo_today(const pomo_t *p, int64_t now) { return fun_local_day(now, KIIKO_LOCAL_UTC_OFFSET) == p->done_day ? p->done_today : 0; }
