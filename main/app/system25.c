/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 25: see system25.h. */
#include "system25.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static const int PO_MINUTES[SYS25_PO_TIERS] = {0, 10, 30, 60, 120, 0};

bool sys25_po_tier_valid(int tier) { return tier >= 0 && tier < SYS25_PO_TIERS; }
int sys25_po_minutes(int tier) { return sys25_po_tier_valid(tier) ? PO_MINUTES[tier] : 0; }
bool sys25_po_due(int64_t now_ms, int64_t last_input_ms, int tier) {
    int m = sys25_po_minutes(tier);
    return m > 0 && now_ms >= last_input_ms && now_ms - last_input_ms >= (int64_t)m * 60000;
}
int64_t sys25_po_off_delay_us(int tier, int64_t sleep_start_us, int64_t origin_us) {
    if (!sys25_po_tier_valid(tier) || tier == 0) return -1;
    int m = PO_MINUTES[tier];
    if (m == 0) return 0;                                   /* never */
    if (origin_us <= 0 || origin_us > sleep_start_us) origin_us = sleep_start_us;
    int64_t left = (int64_t)m * 60000000 - (sleep_start_us - origin_us);
    return left < 1 ? 1 : left;
}

bool sys25_reset_abnormal(sys25_reset_kind_t kind) {
    return kind == SYS25_RST_PANIC || kind == SYS25_RST_INT_WDT || kind == SYS25_RST_TASK_WDT ||
           kind == SYS25_RST_WDT || kind == SYS25_RST_BROWNOUT;
}
const char *sys25_reset_name(sys25_reset_kind_t kind) {
    switch (kind) {
    case SYS25_RST_PANIC: return "panic";
    case SYS25_RST_INT_WDT: return "int_wdt";
    case SYS25_RST_TASK_WDT: return "task_wdt";
    case SYS25_RST_WDT: return "wdt";
    case SYS25_RST_BROWNOUT: return "brownout";
    case SYS25_RST_NORMAL: return "normal";
    default: return "other";
    }
}
size_t sys25_log_format(char *out, size_t cap, int64_t epoch, int utc_offset_s, sys25_reset_kind_t kind, const char *note,
                        uint32_t uptime_s, uint32_t heap_min, uint32_t psram_min) {
    if (!out || cap < 2) return 0;
    char when[48];
    if (epoch >= 1704067200) {
        time_t t = (time_t)(epoch + utc_offset_s);
        struct tm tmv;
        if (gmtime_r(&t, &tmv)) snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d", tmv.tm_year + 1900, tmv.tm_mon + 1,
                                         tmv.tm_mday, tmv.tm_hour, tmv.tm_min);
        else snprintf(when, sizeof(when), "chưa có giờ");
    } else snprintf(when, sizeof(when), "chưa có giờ");
    char nt[112] = "";
    if (note) {
        size_t j = 0;
        for (size_t i = 0; note[i] && j + 1 < sizeof(nt); ++i) nt[j++] = (unsigned char)note[i] < 32 || note[i] == 127 ? ' ' : note[i];
        nt[j] = 0;
    }
    char line[SYS25_LOG_LINE_MAX];
    int n = snprintf(line, sizeof(line), "%s reset=%s up=%us heap_min=%u psram_min=%u%s%s", when, sys25_reset_name(kind),
                     (unsigned)uptime_s, (unsigned)heap_min, (unsigned)psram_min, nt[0] ? " " : "", nt);
    if (n < 0) return 0;
    size_t len = (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1;
    if (len + 2 > cap) len = cap - 2;
    memcpy(out, line, len);
    out[len] = '\n';
    out[len + 1] = 0;
    return len + 1;
}
sys25_log_plan_t sys25_log_plan(size_t current_size, size_t add) {
    return current_size + add > SYS25_LOG_MAX_BYTES ? SYS25_LOG_ROTATE : SYS25_LOG_APPEND;
}
size_t sys25_log_tail_start(const char *buf, size_t n, int max_lines) {
    if (!buf || n == 0 || max_lines <= 0) return n;
    size_t end = n;
    if (buf[end - 1] == '\n') --end;                        /* the last line's own terminator is not a boundary */
    int seen = 0;
    size_t i = end;
    while (i > 0) {
        if (buf[i - 1] == '\n') {
            if (++seen == max_lines) return i;
        }
        --i;
    }
    return 0;
}

int sys25_batt_eta_min(const sys25_batt_sample_t *s, int n, bool charging) {
    if (!s || n < 2) return -1;
    const sys25_batt_sample_t *a = &s[0], *b = &s[n - 1];
    int64_t dt = b->t_s - a->t_s;
    int d = charging ? b->pct - a->pct : a->pct - b->pct;
    if (dt < 15 * 60 || d < 2 || b->pct < 0 || a->pct < 0) return -1;
    int left = charging ? 100 - b->pct : b->pct;
    int64_t minutes = (int64_t)left * dt / ((int64_t)d * 60);
    return minutes > 99999 ? 99999 : (int)minutes;
}
void sys25_fmt_minutes(char *out, size_t cap, int minutes) {
    if (minutes < 0) snprintf(out, cap, "—");
    else if (minutes >= 60) snprintf(out, cap, "%d giờ %02d phút", minutes / 60, minutes % 60);
    else snprintf(out, cap, "%d phút", minutes);
}

bool sys25_log_parse(const char *line, size_t len, sys25_log_entry_t *out) {
    char buf[SYS25_LOG_LINE_MAX + 1];
    if (!line || !out || len == 0 || len >= sizeof(buf)) return false;
    memcpy(buf, line, len);
    buf[len] = 0;
    while (len && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = 0;
    char *r = strstr(buf, " reset=");
    if (!r || r == buf || (size_t)(r - buf) >= sizeof(out->when)) return false;
    memset(out, 0, sizeof(*out));
    memcpy(out->when, buf, (size_t)(r - buf));
    int used = 0;
    if (sscanf(r + 1, "reset=%11s up=%us heap_min=%u psram_min=%u%n", out->reset, &out->up_s, &out->heap_min, &out->psram_min, &used) != 4)
        return false;
    const char *note = r + 1 + used;
    while (*note == ' ') ++note;
    snprintf(out->note, sizeof(out->note), "%s", note);
    return true;
}
