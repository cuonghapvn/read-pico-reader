/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: pure weather core, see weather.h. Data: Open-Meteo.com (CC BY 4.0). */
#include "weather.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fun_blob.h"

const wx_place_t wx_presets[WX_PRESET_COUNT] = {
    {"Hà Nội", 210285, 1058542}, {"TP Hồ Chí Minh", 108231, 1066297}, {"Đà Nẵng", 160544, 1082022}, {"Huế", 164637, 1075909},
    {"Hải Phòng", 208449, 1066881}, {"Cần Thơ", 100452, 1057469}, {"Tokyo", 356895, 1396917}, {"Osaka", 346937, 1355023},
};

/* ---------- WMO codes ---------- */
const char *wx_code_text(int c) {
    switch (c) {
    case 0: return "Trời quang";
    case 1: return "Gần như quang";
    case 2: return "Có mây rải rác";
    case 3: return "Nhiều mây";
    case 45: return "Sương mù";
    case 48: return "Sương mù đóng băng";
    case 51: return "Mưa phùn nhẹ";
    case 53: return "Mưa phùn";
    case 55: return "Mưa phùn dày";
    case 56: case 57: return "Mưa phùn lạnh";
    case 61: return "Mưa nhỏ";
    case 63: return "Mưa vừa";
    case 65: return "Mưa to";
    case 66: case 67: return "Mưa lạnh";
    case 71: return "Tuyết nhẹ";
    case 73: return "Tuyết";
    case 75: return "Tuyết dày";
    case 77: return "Hạt tuyết";
    case 80: return "Mưa rào nhẹ";
    case 81: return "Mưa rào";
    case 82: return "Mưa rào lớn";
    case 85: return "Tuyết rào nhẹ";
    case 86: return "Tuyết rào lớn";
    case 95: return "Dông";
    case 96: case 99: return "Dông kèm mưa đá";
    default: return "Không rõ";
    }
}
wx_icon_t wx_code_icon(int c) {
    if (c == 0 || c == 1) return WX_ICON_SUN;
    if (c == 2) return WX_ICON_PARTLY;
    if (c == 3) return WX_ICON_CLOUD;
    if (c == 45 || c == 48) return WX_ICON_FOG;
    if (c >= 51 && c <= 57) return WX_ICON_DRIZZLE;
    if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WX_ICON_RAIN;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_ICON_SNOW;
    if (c >= 95 && c <= 99) return WX_ICON_THUNDER;
    return WX_ICON_CLOUD;
}
const char *wx_uv_label(int uv_x10) {
    return uv_x10 < 30 ? "Thấp" : uv_x10 < 60 ? "Trung bình" : uv_x10 < 80 ? "Cao" : uv_x10 < 110 ? "Rất cao" : "Cực cao";
}
int wx_round(int v) { return v >= 0 ? (v + 5) / 10 : -((-v + 5) / 10); }
void wx_fmt_x10(char *out, size_t cap, int v) {
    int a = v < 0 ? -v : v;
    snprintf(out, cap, "%s%d,%d", v < 0 ? "-" : "", a / 10, a % 10);
}

/* ---------- tiny JSON reader (no allocation; keys we look up never contain escapes) ---------- */
static const char *ws(const char *p, const char *e) { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; return p; }
static const char *skip_str(const char *p, const char *e) {
    if (p >= e || *p != '"') return NULL;
    for (++p; p < e; ++p) { if (*p == '\\') { ++p; continue; } if (*p == '"') return p + 1; }
    return NULL;
}
static const char *skip_val(const char *p, const char *e, int depth) {
    p = ws(p, e);
    if (p >= e || depth > 10) return NULL;
    if (*p == '"') return skip_str(p, e);
    if (*p == '{' || *p == '[') {
        const char close = *p == '{' ? '}' : ']';
        p = ws(p + 1, e);
        if (p < e && *p == close) return p + 1;
        for (;;) {
            if (close == '}') {
                p = skip_str(ws(p, e), e);
                if (!p) return NULL;
                p = ws(p, e);
                if (p >= e || *p != ':') return NULL;
                ++p;
            }
            p = skip_val(p, e, depth + 1);
            if (!p) return NULL;
            p = ws(p, e);
            if (p >= e) return NULL;
            if (*p == ',') { p = ws(p + 1, e); continue; }
            return *p == close ? p + 1 : NULL;
        }
    }
    const char *s = p;
    while (p < e && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') ++p;
    return p > s ? p : NULL;
}
/* value of `key` in the object starting at `o`, or NULL */
static const char *obj_get(const char *o, const char *e, const char *key) {
    o = o ? ws(o, e) : NULL;
    if (!o || o >= e || *o != '{') return NULL;
    size_t kl = strlen(key);
    const char *p = ws(o + 1, e);
    while (p < e && *p == '"') {
        const char *ke = skip_str(p, e);
        if (!ke) return NULL;
        bool hit = (size_t)(ke - p) == kl + 2 && !memcmp(p + 1, key, kl);
        p = ws(ke, e);
        if (p >= e || *p != ':') return NULL;
        p = ws(p + 1, e);
        if (hit) return p;
        p = skip_val(p, e, 0);
        if (!p) return NULL;
        p = ws(p, e);
        if (p < e && *p == ',') p = ws(p + 1, e); else return NULL;
    }
    return NULL;
}
static const char *arr_first(const char *a, const char *e) {
    a = a ? ws(a, e) : NULL;
    if (!a || a >= e || *a != '[') return NULL;
    a = ws(a + 1, e);
    return a < e && *a != ']' ? a : NULL;
}
static const char *arr_next(const char *v, const char *e) {
    const char *n = skip_val(v, e, 0);
    if (!n) return NULL;
    n = ws(n, e);
    return n < e && *n == ',' ? ws(n + 1, e) : NULL;
}
static bool num_at(const char *p, const char *e, double *out) {
    char buf[32];
    if (!p) return false;
    p = ws(p, e);
    size_t n = 0;
    while (p + n < e && n < sizeof(buf) - 1 && (p[n] == '-' || p[n] == '+' || p[n] == '.' || p[n] == 'e' || p[n] == 'E' || (p[n] >= '0' && p[n] <= '9'))) { buf[n] = p[n]; ++n; }
    if (!n) return false;
    buf[n] = 0;
    char *end;
    *out = strtod(buf, &end);
    return *end == 0;
}
static bool str_at(const char *p, const char *e, char *out, size_t cap) {
    size_t n = 0;
    bool cut = false;
    p = p ? ws(p, e) : NULL;
    if (!p || p >= e || *p != '"' || cap < 2) return false;
    for (++p; p < e && *p != '"'; ++p) {
        unsigned cp = (unsigned char)*p;
        bool raw = *p != '\\';          /* bytes of a UTF-8 sequence are copied as they are */
        if (*p == '\\') {
            if (++p >= e) return false;
            if (*p == 'u') {
                if (e - p < 5) return false;
                char h[5] = {p[1], p[2], p[3], p[4], 0}, *end;
                cp = (unsigned)strtoul(h, &end, 16);
                if (*end) return false;
                p += 4;
            } else cp = *p == 'n' || *p == 't' || *p == 'r' ? ' ' : (unsigned char)*p;
        }
        if (cp < 0x20) cp = ' ';
        if (raw && cp >= 0x80) { if (n + 2 > cap) { cut = true; break; } out[n++] = (char)cp; continue; }
        char u[4]; int k = cp < 0x80 ? (u[0] = (char)cp, 1) : cp < 0x800 ? (u[0] = (char)(0xC0 | cp >> 6), u[1] = (char)(0x80 | (cp & 63)), 2)
                       : (u[0] = (char)(0xE0 | cp >> 12), u[1] = (char)(0x80 | (cp >> 6 & 63)), u[2] = (char)(0x80 | (cp & 63)), 3);
        if (n + (size_t)k + 1 > cap) { cut = true; break; }           /* silently cut: only a label */
        memcpy(out + n, u, (size_t)k); n += (size_t)k;
    }
    if (cut) {                                         /* never leave half a UTF-8 sequence */
        while (n && (out[n - 1] & 0xC0) == 0x80) --n;
        if (n && (unsigned char)out[n - 1] >= 0xC0) --n;
    }
    out[n] = 0;
    return true;
}
static bool time_at(const char *p, const char *e, int32_t *day, int *hour) {
    char s[24];
    if (!str_at(p, e, s, sizeof(s))) return false;
    int y, m, d, h = 0, mi = 0;
    int n = sscanf(s, "%4d-%2d-%2dT%2d:%2d", &y, &m, &d, &h, &mi);
    if (n < 3 || y < 2020 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31 || h < 0 || h > 23) return false;
    *day = fun_days_from_civil(y, m, d);
    if (hour) *hour = h;
    return true;
}
static int16_t x10(double v, int lo, int hi) { double t = v * 10.0 + (v < 0 ? -0.5 : 0.5); int i = (int)t; return (int16_t)(i < lo ? lo : i > hi ? hi : i); }
static int clamp_code(double v) { return v < 0 || v > 99 ? 255 : (int)v; }

/* values of `key` in object `o` as numbers into out[0..n) ; returns how many were numeric before the first non-number */
static int num_array(const char *o, const char *e, const char *key, double *out, int max) {
    const char *a = arr_first(obj_get(o, e, key), e);
    int n = 0;
    while (a && n < max) {
        if (!num_at(a, e, &out[n])) break;
        ++n;
        a = arr_next(a, e);
    }
    return n;
}

bool wx_parse_forecast(const char *json, size_t len, wx_data_t *out) {
    const char *e = json + len;
    const char *root = ws(json, e);
    if (root >= e || *root != '{') return false;
    memset(out, 0, sizeof(*out));
    const char *cur = obj_get(root, e, "current");
    double t, h = 0, w = 0, u = 0, c;
    if (!cur || !num_at(obj_get(cur, e, "temperature_2m"), e, &t) || !num_at(obj_get(cur, e, "weather_code"), e, &c)) return false;
    num_at(obj_get(cur, e, "relative_humidity_2m"), e, &h);
    num_at(obj_get(cur, e, "wind_speed_10m"), e, &w);
    num_at(obj_get(cur, e, "uv_index"), e, &u);
    out->cur_temp_x10 = x10(t, -900, 700); out->cur_wind_x10 = x10(w, 0, 4000); out->cur_uv_x10 = x10(u, 0, 200);
    out->cur_hum = (uint8_t)(h < 0 ? 0 : h > 100 ? 100 : h); out->cur_code = (uint8_t)clamp_code(c);
    /* daily */
    const char *daily = obj_get(root, e, "daily");
    double mx[WX_DAYS], mn[WX_DAYS], uv[WX_DAYS], co[WX_DAYS];
    int nmx = num_array(daily, e, "temperature_2m_max", mx, WX_DAYS), nmn = num_array(daily, e, "temperature_2m_min", mn, WX_DAYS);
    int nco = num_array(daily, e, "weather_code", co, WX_DAYS), nuv = num_array(daily, e, "uv_index_max", uv, WX_DAYS);
    int n = nmx < nmn ? nmx : nmn;
    if (nco < n) n = nco;
    const char *dt = arr_first(obj_get(daily, e, "time"), e);
    int32_t day0;
    if (n < 1 || !dt || !time_at(dt, e, &day0, NULL)) return false;
    out->day0 = day0; out->d_n = (uint8_t)n;
    for (int i = 0; i < n; ++i) {
        out->d_max_x10[i] = x10(mx[i], -900, 700); out->d_min_x10[i] = x10(mn[i], -900, 700);
        out->d_code[i] = (uint8_t)clamp_code(co[i]);
        out->d_uv_x10[i] = i < nuv ? x10(uv[i], 0, 200) : 0;
    }
    /* hourly (optional) */
    const char *hourly = obj_get(root, e, "hourly");
    double ht[WX_HOURS], hc[WX_HOURS];
    int nt = num_array(hourly, e, "temperature_2m", ht, WX_HOURS), nc = num_array(hourly, e, "weather_code", hc, WX_HOURS);
    int hn = nt < nc ? nt : nc, hour = 0;
    const char *tt = arr_first(obj_get(hourly, e, "time"), e);
    if (hn > 0 && tt && time_at(tt, e, &out->hour_day, &hour)) {
        out->hour0 = (uint8_t)hour; out->hr_n = (uint8_t)hn;
        for (int i = 0; i < hn; ++i) { out->hr_temp_x10[i] = x10(ht[i], -900, 700); out->hr_code[i] = (uint8_t)clamp_code(hc[i]); }
    }
    return true;
}

int wx_parse_geocode(const char *json, size_t len, wx_place_t *out, int max) {
    const char *e = json + len;
    const char *a = arr_first(obj_get(json, e, "results"), e);
    int n = 0;
    while (a && n < max) {
        double la, lo;
        char name[WX_NAME_MAX], admin[32] = "", country[32] = "", code[8] = "";
        if (str_at(obj_get(a, e, "name"), e, name, sizeof(name)) && num_at(obj_get(a, e, "latitude"), e, &la) && num_at(obj_get(a, e, "longitude"), e, &lo) &&
            la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && name[0]) {
            str_at(obj_get(a, e, "admin1"), e, admin, sizeof(admin));
            str_at(obj_get(a, e, "country"), e, country, sizeof(country));
            str_at(obj_get(a, e, "country_code"), e, code, sizeof(code));
            wx_place_t *p = &out[n++];
            memset(p, 0, sizeof(*p));
            const char *tail = admin[0] ? admin : country;       /* "Hạ Long, Quảng Ninh"; abroad: ", Nhật Bản" when it fits */
            int k = admin[0] && country[0] && strcmp(code, "VN") ? 2 : 1;
            char label[128];
            if (k == 2) snprintf(label, sizeof(label), "%s, %s, %s", name, admin, country);
            else if (tail[0] && strcmp(tail, name)) snprintf(label, sizeof(label), "%s, %s", name, tail);
            else snprintf(label, sizeof(label), "%s", name);
            fun_copy_utf8(p->name, sizeof(p->name), label);
            p->lat_e4 = (int32_t)(la * 10000.0 + (la < 0 ? -0.5 : 0.5)); p->lon_e4 = (int32_t)(lo * 10000.0 + (lo < 0 ? -0.5 : 0.5));
        }
        a = arr_next(a, e);
    }
    return n;
}

/* ---------- URLs ---------- */
static void fmt_deg(char *out, size_t cap, int32_t e4) { int a = e4 < 0 ? -e4 : e4; snprintf(out, cap, "%s%d.%04d", e4 < 0 ? "-" : "", a / 10000, a % 10000); }
bool wx_forecast_url(char *out, size_t cap, int32_t lat_e4, int32_t lon_e4) {
    if (lat_e4 < -900000 || lat_e4 > 900000 || lon_e4 < -1800000 || lon_e4 > 1800000) return false;
    char la[16], lo[16];
    fmt_deg(la, sizeof(la), lat_e4); fmt_deg(lo, sizeof(lo), lon_e4);
    int n = snprintf(out, cap, "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
                     "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,uv_index"
                     "&hourly=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min,uv_index_max"
                     "&forecast_days=7&forecast_hours=24&timezone=auto", la, lo);
    return n > 0 && (size_t)n < cap;
}
bool wx_geocode_url(char *out, size_t cap, const char *query) {
    static const char base[] = "https://geocoding-api.open-meteo.com/v1/search?name=";
    static const char tail[] = "&count=8&language=vi&format=json";
    size_t n = sizeof(base) - 1;
    if (cap < n + sizeof(tail) + 4) return false;
    memcpy(out, base, n);
    size_t used = 0;
    for (const unsigned char *q = (const unsigned char *)(query ? query : ""); *q && used < 48; ++q, ++used) {
        bool plain = (*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '-' || *q == '_' || *q == '.' || *q == '~';
        if (n + sizeof(tail) + 3 >= cap) return false;
        if (plain) out[n++] = (char)*q;
        else n += (size_t)snprintf(out + n, 4, "%%%02X", *q);
    }
    if (!used) return false;
    memcpy(out + n, tail, sizeof(tail));
    return true;
}

/* ---------- cache helpers ---------- */
void wx_hour_at(const wx_data_t *d, int i, int32_t *day, int *hour) { int t = d->hour0 + i; *day = d->hour_day + t / 24; *hour = t % 24; }
bool wx_valid(const wx_data_t *d) {
    return d->hr_n <= WX_HOURS && d->d_n >= 1 && d->d_n <= WX_DAYS && d->hour0 < 24 && d->cur_hum <= 100 &&
           memchr(d->name, 0, sizeof(d->name)) != NULL && d->fetched_utc > 1704067200;
}
bool wx_data_matches(const wx_data_t *d, int32_t lat, int32_t lon) { return d->lat_e4 == lat && d->lon_e4 == lon; }
int64_t wx_age_sec(const wx_data_t *d, int64_t now) {
    if (now < 1704067200 || d->fetched_utc > now + 300) return -1;
    return now > d->fetched_utc ? now - d->fetched_utc : 0;
}
bool wx_fresh(const wx_data_t *d, int64_t now, int64_t max_age) { int64_t a = wx_age_sec(d, now); return a >= 0 && a < max_age; }

/* ---------- location blob ---------- */
#define LOC_MAGIC 0x4C583139u
void wx_loc_default(wx_loc_t *l) {
    memset(l, 0, sizeof(*l));
    l->preset = WX_DEFAULT_PRESET; l->lat_e4 = wx_presets[WX_DEFAULT_PRESET].lat_e4; l->lon_e4 = wx_presets[WX_DEFAULT_PRESET].lon_e4;
    snprintf(l->name, sizeof(l->name), "%s", wx_presets[WX_DEFAULT_PRESET].name);
}
size_t wx_loc_encode(const wx_loc_t *l, uint8_t *out, size_t cap) { return fun_blob_pack(LOC_MAGIC, WX_LOC_VERSION, l, sizeof(*l), out, cap); }
bool wx_loc_decode(wx_loc_t *l, const uint8_t *in, size_t n) {
    wx_loc_t t;
    if (!fun_blob_unpack(LOC_MAGIC, WX_LOC_VERSION, in, n, &t, sizeof(t))) return false;
    t.name[WX_NAME_MAX - 1] = 0;
    if (t.preset != 0xFF && t.preset >= WX_PRESET_COUNT) return false;
    if (t.lat_e4 < -900000 || t.lat_e4 > 900000 || t.lon_e4 < -1800000 || t.lon_e4 > 1800000 || !t.name[0]) return false;
    *l = t;
    return true;
}
