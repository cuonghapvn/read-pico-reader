/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 25: device glue of the system items (NVS, RTC memory, TF log file, battery samples). Pure logic is in
 * system25.[ch]. All functions are cheap and never block on the card except the ones that say so.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "system25.h"

/* item 1: auto power-off tier (NVS u8 sys25_po, default 0 = follow the Nguồn & ngủ mode) */
int sys25_po_tier(void);
bool sys25_po_set_tier(int tier);
/* Loop calls this just before entering lock sleep so sleep.c can count the power-off delay from the last interaction. */
void sys25_set_idle_origin_us(int64_t origin_us);
int64_t sys25_idle_origin_us(void);

/* item 3: recovery log. `sys25_boot` once at loop start; `sys25_tick` every loop pass (self-throttled). */
void sys25_boot(void);
void sys25_tick(int64_t now_ms);
/* Last bytes (<= cap-1, NUL terminated) of /sdcard/.metalio_s31/recovery.log; false when there is none. Blocks on the card. */
bool sys25_log_read_tail(char *buf, size_t cap, size_t *n);
bool sys25_log_clear(void);

/* item 2: battery page data */
typedef struct {
    bool valid;            /* fuel gauge answered */
    int pct;               /* 0..100 */
    int mv;                /* 0 = unknown */
    int temp_c10;          /* PMU MCU temperature in 0.1 C, INT16_MIN = unknown */
    int charge_state;      /* 0 unknown, 1 not charging, 2 charging, 3 full, 4 fault */
    bool charging;
    int eta_min;           /* -1 unknown */
    uint32_t last_full_epoch;  /* 0 = never seen */
} sys25_batt_t;
void sys25_batt_get(sys25_batt_t *out);

/* item 4: after a successful online update the next visit to the update page checks once more by itself. */
void sys25_ota_recheck_set(void);
bool sys25_ota_recheck_take(void);
