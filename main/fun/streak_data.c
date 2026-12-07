/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 8: reading-habit log persistence, see streak_data.h. */
#include "streak_data.h"
#include <limits.h>
#include "book_ticket.h"
#include "esp_timer.h"
#include "fun_blob.h"
#include "fun_store.h"
#include "local_time.h"

#define STATS_DIR "/sdcard/.readpico/stats"
#define SAVE_EVERY_US (10LL * 60 * 1000000)

static streak_log_t s_log;
static bool s_loaded, s_dirty;
static int64_t s_saved_at;

int32_t streak_data_today(void) {
    uint64_t ms = book_ticket_local_time_ms();      /* already shifted by KIIKO_LOCAL_UTC_OFFSET; 0 = clock not set */
    return ms ? (int32_t)(ms / 86400000u) : INT32_MIN;
}

static void merge_ring(void) {
    uint32_t sec[30];
    if (!book_ticket_recent_days(sec)) return;
    int32_t today = streak_data_today();
    for (int i = 0; i < 30; ++i) {
        if (!sec[i]) continue;
        uint32_t before = streak_seconds(&s_log, today - (29 - i));
        streak_raise(&s_log, today - (29 - i), sec[i]);
        if (streak_seconds(&s_log, today - (29 - i)) != before) s_dirty = true;
    }
}

streak_log_t *streak_data(void) {
    if (!s_loaded) {
        s_loaded = true;
        streak_init(&s_log);
        streak_log_t tmp;
        if (fun_store_load_in(STATS_DIR, "days", STREAK_MAGIC, STREAK_VERSION, &tmp, sizeof(tmp))) s_log = tmp;
        merge_ring();
    }
    return &s_log;
}

bool streak_data_save(void) {
    if (!s_loaded) return true;
    bool ok = fun_store_save_in(STATS_DIR, "days", STREAK_MAGIC, STREAK_VERSION, &s_log, sizeof(s_log));
    s_saved_at = esp_timer_get_time();
    if (ok) s_dirty = false;
    return ok;
}

bool streak_data_refresh(void) {
    streak_data();
    merge_ring();
    return s_dirty ? streak_data_save() : true;
}

void streak_data_record(uint32_t day, uint32_t milliseconds) {
    if (!day || !milliseconds) return;
    streak_data();
    if (!streak_add(&s_log, (int32_t)day, (milliseconds + 500) / 1000)) return;
    s_dirty = true;
    if (esp_timer_get_time() - s_saved_at >= SAVE_EVERY_US) streak_data_save();
}
