/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Pomodoro timer state machine (own code). Times are wall-clock epoch seconds from the RTC, so a
 * timer keeps running while the device is locked or in light sleep and is caught up by pomo_advance() on wake.
 * Phases chain on their own (work -> short break, every `per_long`-th work -> long break); the set ends after the long
 * break so a forgotten timer does not count cycles forever. Pure C, host-tested (tools/fun_host_test.py).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { POMO_IDLE = 0, POMO_WORK, POMO_BREAK, POMO_LONG } pomo_phase_t;

typedef struct {
    uint8_t work_min, break_min, long_min, per_long;   /* settings: 25 / 5 / 15 / 4 by default */
    uint8_t phase;                                      /* pomo_phase_t */
    uint8_t paused;
    uint16_t cycles;                                    /* work phases completed in this set */
    int64_t phase_end;                                  /* epoch seconds; meaningless when idle or paused */
    int32_t paused_left;                                /* seconds left while paused */
    uint32_t reserved;
} pomo_t;

#define POMO_MIN_MINUTES 1
#define POMO_MAX_MINUTES 90

void pomo_init(pomo_t *p);
/// Clamp settings into range and repair impossible states (used after loading a save).
void pomo_sanitize(pomo_t *p);
void pomo_start(pomo_t *p, int64_t now);
void pomo_pause(pomo_t *p, int64_t now);
void pomo_resume(pomo_t *p, int64_t now);
void pomo_stop(pomo_t *p);
/// End the current phase now (counts a skipped work phase as not completed).
void pomo_skip(pomo_t *p, int64_t now);
/// Apply every phase end up to `now` (several after a long sleep). Returns the number of phase changes.
int pomo_advance(pomo_t *p, int64_t now);
/// Seconds left in the current phase (0 when idle).
int32_t pomo_remaining(const pomo_t *p, int64_t now);
/// Whole minutes shown on screen: remaining seconds rounded up.
int pomo_display_minutes(const pomo_t *p, int64_t now);
/// Length of a phase in seconds.
int32_t pomo_phase_seconds(const pomo_t *p, pomo_phase_t phase);
/// Adjust a setting by `delta` minutes (0 work, 1 short break, 2 long break), clamped; false when unchanged.
bool pomo_adjust(pomo_t *p, int which, int delta);
