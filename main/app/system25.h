/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 25: pure logic of the system items (auto power-off tiers, recovery log line + rotation, battery time
 * estimate). No ESP-IDF includes; host-tested by tools/system25_host_test.py. Device glue lives in system25_store.c.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- auto power-off (item 1) ----
 * tier 0 = follow upstream "Nguồn & ngủ" mode (default, nothing changes), 1..4 = 10/30/60/120 minutes without any
 * interaction, 5 = never power off (stay in light sleep). */
#define SYS25_PO_TIERS 6
bool sys25_po_tier_valid(int tier);
int sys25_po_minutes(int tier);                 /* 10/30/60/120 for tiers 1..4, 0 otherwise */
/* Loop check while the screen is awake: true only for tiers 1..4 once the idle time reached the tier. */
bool sys25_po_due(int64_t now_ms, int64_t last_input_ms, int tier);
/* Sleep side: how long after entering sleep to power off. -1 = keep upstream policy, 0 = never, else microseconds
 * (at least 1) counted from the last interaction `origin_us`, not from the start of sleep. */
int64_t sys25_po_off_delay_us(int tier, int64_t sleep_start_us, int64_t origin_us);

/* ---- recovery log (item 3) ---- */
typedef enum {
    SYS25_RST_NORMAL, SYS25_RST_PANIC, SYS25_RST_INT_WDT, SYS25_RST_TASK_WDT, SYS25_RST_WDT, SYS25_RST_BROWNOUT,
    SYS25_RST_OTHER
} sys25_reset_kind_t;
bool sys25_reset_abnormal(sys25_reset_kind_t kind);
const char *sys25_reset_name(sys25_reset_kind_t kind);
#define SYS25_LOG_MAX_BYTES 65536u
#define SYS25_LOG_LINE_MAX 240
/* One line, '\n' terminated, never longer than cap. epoch < 1704067200 (clock not set) prints "chưa có giờ". `note` is
 * the panic record (may be NULL); control characters are replaced by spaces. Returns the length without the NUL. */
size_t sys25_log_format(char *out, size_t cap, int64_t epoch, int utc_offset_s, sys25_reset_kind_t kind, const char *note,
                        uint32_t uptime_s, uint32_t heap_min, uint32_t psram_min);
typedef enum { SYS25_LOG_APPEND, SYS25_LOG_ROTATE } sys25_log_plan_t;
/* Rotate (rename to recovery.log.old, start a new file) when the append would pass the cap. */
sys25_log_plan_t sys25_log_plan(size_t current_size, size_t add);
/* Offset in buf[0..n) where the last `max_lines` lines start (a partial first line of a cut buffer is skipped). */
size_t sys25_log_tail_start(const char *buf, size_t n, int max_lines);

/* ---- battery info (item 2) ---- */
typedef struct { int64_t t_s; int pct; } sys25_batt_sample_t;
#define SYS25_BATT_SAMPLES 24
/* Minutes to empty (discharging) or to full (charging) from the first..last sample, -1 when unknown (fewer than two
 * samples, under 15 minutes of history, change under 2 points, wrong direction). */
int sys25_batt_eta_min(const sys25_batt_sample_t *s, int n, bool charging);
/* "3 giờ 20 phút", "45 phút"; "—" for a negative value. */
void sys25_fmt_minutes(char *out, size_t cap, int minutes);

/* ---- recovery log viewer ---- */
typedef struct { char when[24]; char reset[12]; unsigned up_s, heap_min, psram_min; char note[112]; } sys25_log_entry_t;
/* Parse one line written by sys25_log_format (without or with the final '\n'); false when it does not match. */
bool sys25_log_parse(const char *line, size_t len, sys25_log_entry_t *out);
