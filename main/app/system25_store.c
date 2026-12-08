/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 25: see system25_store.h. */
#include "system25_store.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "kiiko_board_config.h"
#include "local_time.h"
#include "nvs.h"
#include "read_pico_pmu.h"
#ifdef ESP_PLATFORM
#include "crash_note.h"
#include "esp_system.h"
#endif
#ifndef RTC_NOINIT_ATTR
#define RTC_NOINIT_ATTR
#endif

#define KEY_PO "sys25_po"
#define KEY_FULL "sys25_full"
#define KEY_OTARC "sys25_otarc"
#define LOG_DIR "/sdcard/.metalio_s31"
#define LOG_PATH LOG_DIR "/recovery.log"
#define LOG_OLD LOG_PATH ".old"

/* ---- NVS ---- */
static int s_po_tier = -1;
static bool nvs_put_u8_(const char *key, uint8_t v) {
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(h, key, v);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}
int sys25_po_tier(void) {
    if (s_po_tier < 0) {
        nvs_handle_t h;
        uint8_t raw = 0;
        s_po_tier = 0;
        if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
            if (nvs_get_u8(h, KEY_PO, &raw) == ESP_OK && sys25_po_tier_valid(raw)) s_po_tier = raw;
            nvs_close(h);
        }
    }
    return s_po_tier;
}
bool sys25_po_set_tier(int tier) {
    if (!sys25_po_tier_valid(tier)) return false;
    if (tier == sys25_po_tier()) return true;
    if (!nvs_put_u8_(KEY_PO, (uint8_t)tier)) return false;
    s_po_tier = tier;
    return true;
}
static int64_t s_origin_us;
void sys25_set_idle_origin_us(int64_t origin_us) { s_origin_us = origin_us; }
int64_t sys25_idle_origin_us(void) { return s_origin_us; }

void sys25_ota_recheck_set(void) { (void)nvs_put_u8_(KEY_OTARC, 1); }
bool sys25_ota_recheck_take(void) {
    nvs_handle_t h;
    uint8_t raw = 0;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return false;
    bool had = nvs_get_u8(h, KEY_OTARC, &raw) == ESP_OK && raw == 1;
    nvs_close(h);
    if (had) (void)nvs_put_u8_(KEY_OTARC, 0);    /* cleared first: a check that fails must not loop on every visit */
    return had;
}

/* ---- RTC memory: heap minimums of the running firmware, read after the next (abnormal) reset ---- */
typedef struct { uint32_t magic, uptime_s, heap_min, psram_min, check; } rtc_rec_t;
#define RTC_MAGIC 0x53323525u
RTC_NOINIT_ATTR static rtc_rec_t s_rtc;
static uint32_t rtc_check(const rtc_rec_t *r) { return (r->magic ^ r->uptime_s ^ (r->heap_min * 3u) ^ (r->psram_min * 7u)) + 0x9e3779b9u; }

static char s_pending[SYS25_LOG_LINE_MAX + 4];
static size_t s_pending_len;
static int s_pending_tries;
static int64_t s_next_tick_ms, s_next_batt_ms;

/* ---- battery samples ---- */
static sys25_batt_sample_t s_samples[SYS25_BATT_SAMPLES];
static int s_nsamples;
static bool s_last_charging;
static uint32_t s_full_epoch;
static bool s_full_loaded;

static void load_full(void) {
    if (s_full_loaded) return;
    s_full_loaded = true;
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        uint32_t v = 0;
        if (nvs_get_u32(h, KEY_FULL, &v) == ESP_OK) s_full_epoch = v;
        nvs_close(h);
    }
}
static void save_full(uint32_t epoch) {
    nvs_handle_t h;
    if (nvs_open(KIIKO_BOARD_SETTINGS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_u32(h, KEY_FULL, epoch) == ESP_OK) (void)nvs_commit(h);
    nvs_close(h);
    s_full_epoch = epoch;
}
static void batt_read(sys25_batt_t *o) {
    memset(o, 0, sizeof(*o));
    o->temp_c10 = INT16_MIN;
    o->eta_min = -1;
    const pmu_snapshot_t *p = read_pico_pmu_get();
    int pct = pmu_battery_percent(p);
    if (pct < 0) return;
    o->valid = true;
    o->pct = pct > 100 ? 100 : pct;
    o->mv = p->battery_mv;
    o->charge_state = p->charge_state;
    o->charging = pmu_battery_charging(p);
    if (p->mcu_temp_centi != 0) o->temp_c10 = p->mcu_temp_centi / 10;
}
static void batt_sample(int64_t now_ms) {
    sys25_batt_t b;
    batt_read(&b);
    if (!b.valid) return;
    if (b.charging != s_last_charging) { s_nsamples = 0; s_last_charging = b.charging; }  /* direction changed: restart */
    int64_t t = now_ms / 1000;
    if (s_nsamples == SYS25_BATT_SAMPLES) { memmove(&s_samples[0], &s_samples[1], sizeof(s_samples[0]) * (SYS25_BATT_SAMPLES - 1)); --s_nsamples; }
    s_samples[s_nsamples].t_s = t;
    s_samples[s_nsamples].pct = b.pct;
    ++s_nsamples;
    load_full();
    time_t now = time(NULL);
    /* "last full charge": 100% (or the PMU's inferred-full state) while on the charger, at most once per 6 hours */
    if (now >= 1704067200 && ((b.charging && b.pct >= 100) || b.charge_state == 3) &&
        (s_full_epoch == 0 || (int64_t)now - (int64_t)s_full_epoch > 6 * 3600))
        save_full((uint32_t)now);
}
void sys25_batt_get(sys25_batt_t *out) {
    batt_read(out);
    load_full();
    out->last_full_epoch = s_full_epoch;
    if (out->valid) out->eta_min = sys25_batt_eta_min(s_samples, s_nsamples, out->charging);
}

/* ---- recovery log ---- */
static sys25_reset_kind_t reset_kind(void) {
#ifdef ESP_PLATFORM
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC: return SYS25_RST_PANIC;
    case ESP_RST_INT_WDT: return SYS25_RST_INT_WDT;
    case ESP_RST_TASK_WDT: return SYS25_RST_TASK_WDT;
    case ESP_RST_WDT: return SYS25_RST_WDT;
    case ESP_RST_BROWNOUT: return SYS25_RST_BROWNOUT;
    case ESP_RST_POWERON: case ESP_RST_SW: case ESP_RST_DEEPSLEEP: case ESP_RST_EXT: return SYS25_RST_NORMAL;
    default: return SYS25_RST_OTHER;
    }
#else
    return SYS25_RST_NORMAL;
#endif
}
void sys25_boot(void) {
    sys25_reset_kind_t kind = reset_kind();
    rtc_rec_t prev = s_rtc;
    bool have = prev.magic == RTC_MAGIC && prev.check == rtc_check(&prev);
    if (sys25_reset_abnormal(kind)) {
        const char *note = NULL;
#ifdef ESP_PLATFORM
        if (kind == SYS25_RST_PANIC && crash_note_valid()) note = crash_note_text();
#endif
        /* heap numbers are the PREVIOUS run's minimums (RTC memory), 0 when RTC memory was lost (brownout can wipe it) */
        s_pending_len = sys25_log_format(s_pending, sizeof(s_pending), (int64_t)time(NULL), KIIKO_LOCAL_UTC_OFFSET, kind, note,
                                         have ? prev.uptime_s : 0, have ? prev.heap_min : 0, have ? prev.psram_min : 0);
        s_pending_tries = 0;
    }
    memset(&s_rtc, 0, sizeof(s_rtc));
}
static bool file_size(const char *path, size_t *size) {
    struct stat st;
    if (stat(path, &st) != 0) return false;
    *size = (size_t)st.st_size;
    return true;
}
static bool log_append(const char *line, size_t len) {
    size_t size = 0;
    (void)file_size(LOG_PATH, &size);
    mkdir(LOG_DIR, 0775);
    if (sys25_log_plan(size, len) == SYS25_LOG_ROTATE) {
        remove(LOG_OLD);
        rename(LOG_PATH, LOG_OLD);
    }
    FILE *f = fopen(LOG_PATH, "ab");
    if (!f) return false;
    bool ok = fwrite(line, 1, len, f) == len;
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    return ok;
}
void sys25_tick(int64_t now_ms) {
    if (now_ms < s_next_tick_ms) return;
    s_next_tick_ms = now_ms + 5000;
    if (s_pending_len) {
        /* the card mounts a little after the first frame: retry every 5 s, give up after ~2 minutes (the line is lost, not looped) */
        if (log_append(s_pending, s_pending_len) || ++s_pending_tries >= 24) s_pending_len = 0;
    }
    if (now_ms >= s_next_batt_ms) {
        s_next_batt_ms = now_ms + 60000;
        s_rtc.uptime_s = (uint32_t)(now_ms / 1000);
        s_rtc.heap_min = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        s_rtc.psram_min = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
        s_rtc.magic = RTC_MAGIC;
        s_rtc.check = rtc_check(&s_rtc);
        batt_sample(now_ms);
    }
}
bool sys25_log_read_tail(char *buf, size_t cap, size_t *n) {
    *n = 0;
    if (cap < 2) return false;
    FILE *f = fopen(LOG_PATH, "rb");
    if (!f) return false;
    size_t size = 0;
    bool ok = false;
    if (fseek(f, 0, SEEK_END) == 0) {
        long end = ftell(f);
        if (end >= 0) size = (size_t)end;
        size_t want = size < cap - 1 ? size : cap - 1;
        if (fseek(f, (long)(size - want), SEEK_SET) == 0) {
            size_t got = fread(buf, 1, want, f);
            buf[got] = 0;
            *n = got;
            ok = true;
            if (size > want) {   /* started mid-line: drop the partial first line */
                char *nl = memchr(buf, '\n', got);
                if (nl) { size_t skip = (size_t)(nl - buf) + 1; memmove(buf, buf + skip, got - skip + 1); *n = got - skip; }
            }
        }
    }
    fclose(f);
    return ok;
}
bool sys25_log_clear(void) {
    remove(LOG_OLD);
    return remove(LOG_PATH) == 0;
}
