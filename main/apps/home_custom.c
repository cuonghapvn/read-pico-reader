/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 22: see home_custom.h. */
#include "home_custom.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define AREA_X 30
#define AREA_Y 162
#define AREA_W 624
#define AREA_H 864
#define COLS 6
#define ROWS 12
#define GAP 6

typedef struct { uint8_t c, r, w, h; } cellu_t;
typedef struct { const char *name; uint8_t n; cellu_t cell[HC_MAX_CELLS]; } layout_def_t;

static const layout_def_t LAYOUTS[HC_LAYOUTS] = {
    {"1 lớn + 2 nhỏ", 3, {{0, 0, 6, 6}, {0, 6, 3, 6}, {3, 6, 3, 6}}},
    {"2 × 2", 4, {{0, 0, 3, 6}, {3, 0, 3, 6}, {0, 6, 3, 6}, {3, 6, 3, 6}}},
    {"2 × 3", 6, {{0, 0, 3, 4}, {3, 0, 3, 4}, {0, 4, 3, 4}, {3, 4, 3, 4}, {0, 8, 3, 4}, {3, 8, 3, 4}}},
    {"1 rộng + 2 × 2", 5, {{0, 0, 6, 4}, {0, 4, 3, 4}, {3, 4, 3, 4}, {0, 8, 3, 4}, {3, 8, 3, 4}}},
    {"3 hàng", 3, {{0, 0, 6, 4}, {0, 4, 6, 4}, {0, 8, 6, 4}}},
    {"Trên lớn + 3 dưới", 4, {{0, 0, 6, 7}, {0, 7, 2, 5}, {2, 7, 2, 5}, {4, 7, 2, 5}}},
    {"Chữ L", 3, {{0, 0, 4, 8}, {4, 0, 2, 8}, {0, 8, 6, 4}}},
    {"2 cột cao", 2, {{0, 0, 3, 12}, {3, 0, 3, 12}}},
};

int hc_layout_cells(int layout) { return layout >= 0 && layout < HC_LAYOUTS ? LAYOUTS[layout].n : 0; }
const char *hc_layout_name(int layout) { return layout >= 0 && layout < HC_LAYOUTS ? LAYOUTS[layout].name : ""; }

bool hc_cell_rect(int layout, int cell, hs_rect_t *out) {
    if (cell < 0 || cell >= hc_layout_cells(layout)) return false;
    const cellu_t *u = &LAYOUTS[layout].cell[cell];
    const int x0 = AREA_X + u->c * AREA_W / COLS, x1 = AREA_X + (u->c + u->w) * AREA_W / COLS;
    const int y0 = AREA_Y + u->r * AREA_H / ROWS, y1 = AREA_Y + (u->r + u->h) * AREA_H / ROWS;
    *out = (hs_rect_t){x0 + GAP, y0 + GAP, x1 - x0 - 2 * GAP, y1 - y0 - 2 * GAP};
    return true;
}

int hc_cell_at(int layout, int x, int y) {
    hs_rect_t r;
    for (int i = 0; hc_cell_rect(layout, i, &r); ++i)
        if (hs_rect_hit(&r, x, y)) return i;
    return -1;
}

hc_size_t hc_size_class(int w, int h) {
    return (w >= 380 && h >= 200) || (w >= 280 && h >= 500) ? HC_LARGE : HC_SMALL;
}

static const struct { const char *name; uint8_t flags; } BLOCKS[HCB_COUNT] = {
    {"Trống", 0}, {"Sách đang đọc", 0}, {"Nút đọc tiếp", 0}, {"Sách gần đây", 0}, {"Đồng hồ số", 2}, {"Đồng hồ lật", 2},
    {"Ngày + âm lịch", 2}, {"Lịch tháng", 2}, {"Đọc hôm nay", 0}, {"Chuỗi đọc", 0}, {"Biểu đồ tuần", 0}, {"Ghi chú ghim", 0},
    {"Trích dẫn ngẫu nhiên", 0}, {"Pomodoro", 0}, {"Thói quen hôm nay", 0}, {"Việc cần làm", 0}, {"Thời tiết", 0},
    {"Thời tiết 3 ngày", 0}, {"Pin", 0}, {"Wi-Fi / IP", 0}, {"Lối tắt Kệ sách", 1}, {"Lối tắt Ghi chú", 1},
    {"Lối tắt Tiện ích", 1}, {"Lối tắt Cài đặt", 1}, {"Lời nhắn", 0}, {"Bầu trời đêm", 2}, {"Đếm ngược", 2}, {"Thống kê sách", 0},
};
const char *hc_block_name(int b) { return b >= 0 && b < HCB_COUNT ? BLOCKS[b].name : ""; }
bool hc_block_is_shortcut(int b) { return b >= 0 && b < HCB_COUNT && (BLOCKS[b].flags & 1); }
bool hc_block_is_minute(int b) { return b >= 0 && b < HCB_COUNT && (BLOCKS[b].flags & 2); }

bool hc_block_allowed(const hc_state_t *st, int cell, int block) {
    if (!hc_block_is_shortcut(block)) return true;
    const int n = hc_layout_cells(st->layout);
    for (int i = 0; i < n && i < HC_MAX_CELLS; ++i)
        if (i != cell && st->block[i] == block) return false;
    return true;
}

static const uint8_t DEFAULT_ORDER[] = {HCB_BOOK, HCB_TODAY, HCB_STREAK, HCB_CLOCK, HCB_PINNED, HCB_SC_SHELF, HCB_SC_NOTES, HCB_WEATHER};

void hc_defaults(hc_state_t *st) {
    memset(st, 0, sizeof(*st));
    for (int i = 0; i < HC_MAX_CELLS; ++i) st->block[i] = DEFAULT_ORDER[i];
}

static void cut_utf8(char *s, size_t cap) {      /* cap = bytes available including the NUL */
    s[cap - 1] = 0;
    const size_t n = strlen(s);
    size_t i = n;
    while (i && ((uint8_t)s[i - 1] & 0xC0) == 0x80) --i;
    if (i && (uint8_t)s[i - 1] >= 0xC0) {                                  /* drop a last character that lost its tail */
        const uint8_t lead = (uint8_t)s[i - 1];
        if (n - (i - 1) < (size_t)(lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2)) s[i - 1] = 0;
    } else if (i < n) s[i] = 0;                                            /* stray continuation bytes, no lead */
}

void hc_sanitize(hc_state_t *st) {
    if (st->layout >= HC_LAYOUTS) st->layout = 0;
    if (st->frame >= HC_FRAMES) st->frame = 0;
    for (int i = 0; i < HC_MAX_CELLS; ++i) if (st->block[i] >= HCB_COUNT) st->block[i] = HCB_EMPTY;
    const int n = hc_layout_cells(st->layout);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < i; ++j)
            if (hc_block_is_shortcut(st->block[i]) && st->block[i] == st->block[j]) { st->block[i] = HCB_EMPTY; break; }
    cut_utf8(st->msg, sizeof(st->msg));
    cut_utf8(st->cd, sizeof(st->cd));
}

void hc_set_layout(hc_state_t *st, int layout) {
    if (layout < 0 || layout >= HC_LAYOUTS) return;
    const int old = hc_layout_cells(st->layout);
    st->layout = (uint8_t)layout;
    const int n = hc_layout_cells(layout);
    for (int i = old; i < n; ++i) {                    /* new cells: first default block not already on the page */
        st->block[i] = HCB_EMPTY;
        for (size_t k = 0; k < sizeof(DEFAULT_ORDER); ++k) {
            int used = 0;
            for (int j = 0; j < n; ++j) if (j != i && st->block[j] == DEFAULT_ORDER[k]) used = 1;
            if (!used) { st->block[i] = DEFAULT_ORDER[k]; break; }
        }
    }
    hc_sanitize(st);
}

static uint8_t checksum(const uint8_t *p, size_t n) { uint8_t c = 0xA5; for (size_t i = 0; i < n; ++i) c = (uint8_t)((c << 1 | c >> 7) ^ p[i]); return c; }

size_t hc_encode(const hc_state_t *st, uint8_t *out, size_t cap) {
    hc_state_t t = *st;
    hc_sanitize(&t);
    const size_t ml = strlen(t.msg), cl = strlen(t.cd), need = 5 + HC_MAX_CELLS + 1 + ml + 1 + cl + 1;
    if (cap < need) return 0;
    size_t o = 0;
    out[o++] = 'H'; out[o++] = 'C'; out[o++] = HC_BLOB_VERSION; out[o++] = t.layout; out[o++] = t.frame;
    for (int i = 0; i < HC_MAX_CELLS; ++i) out[o++] = t.block[i];
    out[o++] = (uint8_t)ml; memcpy(out + o, t.msg, ml); o += ml;
    out[o++] = (uint8_t)cl; memcpy(out + o, t.cd, cl); o += cl;
    out[o] = checksum(out, o); ++o;
    return o;
}

bool hc_decode(hc_state_t *st, const uint8_t *in, size_t n) {
    if (n < 5 + HC_MAX_CELLS + 1 + 1 || n > HC_BLOB_MAX || in[0] != 'H' || in[1] != 'C' || in[2] < 1 || in[2] > HC_BLOB_VERSION) return false;
    if (checksum(in, n - 1) != in[n - 1]) return false;
    hc_state_t t;
    hc_defaults(&t);
    t.layout = in[3]; t.frame = in[4];
    memcpy(t.block, in + 5, HC_MAX_CELLS);
    size_t o = 5 + HC_MAX_CELLS;
    const size_t ml = in[o++];
    if (ml > HC_MSG_MAX || o + ml + 2 > n) return false;
    memset(t.msg, 0, sizeof(t.msg)); memcpy(t.msg, in + o, ml); o += ml;
    const size_t cl = in[o++];
    if (cl > HC_CD_MAX || o + cl + 1 != n) return false;
    memset(t.cd, 0, sizeof(t.cd)); memcpy(t.cd, in + o, cl);
    if (t.layout >= HC_LAYOUTS || t.frame >= HC_FRAMES) return false;
    hc_sanitize(&t);
    *st = t;
    return true;
}

/* ---- dates ---- */
int32_t hc_days_from_civil(int y, int m, int d) {                  /* Howard Hinnant's algorithm */
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400), doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}
int hc_weekday(int32_t day) { int w = (int)((day + 4) % 7); return w < 0 ? w + 7 : w; }
int hc_month_days(int y, int m) {
    static const uint8_t d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    return d[m - 1] + (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
}

int hc_moon_age_x10(int32_t day) {
    const double syn = 29.530588853, ref = 10962.76;              /* new moon 2000-01-06 18:14 UTC as a day number */
    double a = fmod((double)day + 0.5 - ref, syn);
    if (a < 0) a += syn;
    return (int)(a * 10.0);
}
int hc_moon_lit_pct(int age_x10) {
    const double ph = (double)age_x10 / 295.30588853 * 6.283185307;
    return (int)((1.0 - cos(ph)) * 50.0 + 0.5);
}
const char *hc_moon_name(int a) {
    static const char *const n[8] = {"Trăng mới", "Trăng lưỡi liềm", "Bán nguyệt đầu", "Trăng khuyết đầu", "Trăng tròn", "Trăng khuyết cuối", "Bán nguyệt cuối", "Trăng tàn"};
    return n[((a * 8 + 148) / 295) % 8];
}

bool hc_parse_countdown(const char *text, int32_t today, int32_t *target, char *label, size_t cap) {
    const char *p = text;
    char *e;
    long d = strtol(p, &e, 10);
    if (e == p || *e != '/') return false;
    p = e + 1;
    long m = strtol(p, &e, 10);
    if (e == p) return false;
    long y = 0;
    if (*e == '/') { p = e + 1; y = strtol(p, &e, 10); if (e == p || y < 1970 || y > 2099) return false; }
    if (m < 1 || m > 12 || d < 1 || (e != p && *e && *e != ' ')) return false;
    if (y == 0) {                                      /* next occurrence from today */
        const int32_t t = today;
        int yy = 1970 + (int)(t / 366);
        while (hc_days_from_civil(yy + 1, 1, 1) <= t) ++yy;
        for (int add = 0; add < 9; ++add) {
            if (d > hc_month_days(yy + add, (int)m)) continue;
            const int32_t cand = hc_days_from_civil(yy + add, (int)m, (int)d);
            if (cand >= t) { *target = cand; y = yy + add; break; }
        }
        if (!y) return false;
    } else {
        if (d > hc_month_days((int)y, (int)m)) return false;
        *target = hc_days_from_civil((int)y, (int)m, (int)d);
    }
    while (*e == ' ') ++e;
    if (cap) { strncpy(label, e, cap - 1); label[cap - 1] = 0; }
    return true;
}
