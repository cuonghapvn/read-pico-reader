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
    int32_t done_day;                                   /* 5b-2 (was reserved, 0): local day of done_today */
    uint16_t done_today;                                /* 5b-2: work phases completed on done_day */
    uint16_t reserved2[3];
} pomo_t;

/// Size of the wave 5a save (version 1): the fields through done_day, which old saves hold as 0.
#define POMO_V1_SIZE 24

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
/// 5b-2 presets: 0 = 25/5 (long 15), 1 = 50/10 (long 30). False for an unknown index.
bool pomo_preset(pomo_t *p, int which);
/// Preset matching the current work/break/long minutes, or -1 for custom values.
int pomo_preset_index(const pomo_t *p);
/// Work phases completed on the local day of `now` (day boundary at local midnight, KIIKO_LOCAL_UTC_OFFSET).
int pomo_today(const pomo_t *p, int64_t now);
