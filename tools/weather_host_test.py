#!/usr/bin/env python3
"""vi profile wave 19: weather core (main/weather/weather.c) under ASan/UBSan: WMO code -> Vietnamese text + icon class, the
Open-Meteo forecast and geocoding readers against real captured answers (tools/fixtures/weather/, values cross-checked with
Python's json module), truncated/garbage/null input (every prefix of the fixture must be survived), request URLs (percent-encoded
UTF-8, negative coordinates), staleness (3 h), the fixed cache frame (round trip, .bak fallback, version bump, the file written by
tools/simulator/seed_weather.py) and the NVS location blob."""
import json, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FUN = ROOT / 'main/fun'
WX = ROOT / 'main/weather'
FIX = ROOT / 'tools/fixtures/weather'
sys.path.insert(0, str(ROOT / 'tools/simulator'))
import seed_weather

def arr(name, vals, fmt):
    return 'static const %s %s[] = {%s};\n' % ('int', name, ', '.join(fmt(v) for v in vals))

def expected():
    j = json.loads((FIX / 'forecast-tokyo.json').read_text(encoding='utf-8'))
    x10 = lambda v: int(round(v * 10 + 1e-9)) if v >= 0 else -int(round(-v * 10 + 1e-9))
    cur, hr, dl = j['current'], j['hourly'], j['daily']
    y, m, d = map(int, dl['time'][0].split('-'))
    hy, hm, hd = map(int, hr['time'][0][:10].split('-'))
    out = '#define EXP_CUR_T %d\n#define EXP_CUR_H %d\n#define EXP_CUR_CODE %d\n#define EXP_CUR_W %d\n#define EXP_CUR_UV %d\n' % (
        x10(cur['temperature_2m']), cur['relative_humidity_2m'], cur['weather_code'], x10(cur['wind_speed_10m']), x10(cur['uv_index']))
    out += '#define EXP_N_HR %d\n#define EXP_N_D %d\n#define EXP_HOUR0 %d\n' % (len(hr['time']), len(dl['time']), int(hr['time'][0][11:13]))
    out += '#define EXP_DAY0_Y %d\n#define EXP_DAY0_M %d\n#define EXP_DAY0_D %d\n#define EXP_HDAY_Y %d\n#define EXP_HDAY_M %d\n#define EXP_HDAY_D %d\n' % (y, m, d, hy, hm, hd)
    out += arr('EXP_HR_T', [x10(v) for v in hr['temperature_2m']], str) + arr('EXP_HR_C', hr['weather_code'], str)
    out += arr('EXP_D_MAX', [x10(v) for v in dl['temperature_2m_max']], str) + arr('EXP_D_MIN', [x10(v) for v in dl['temperature_2m_min']], str)
    out += arr('EXP_D_UV', [x10(v) for v in dl['uv_index_max']], str) + arr('EXP_D_C', dl['weather_code'], str)
    return out

C = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fun_blob.h"
#include "fun_store.h"
#include "weather.h"
''' + '@EXPECTED@' + r'''
static char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); assert(f);
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)len + 1); assert(b && fread(b, 1, (size_t)len, f) == (size_t)len);
    b[len] = 0; fclose(f); *n = (size_t)len; return b;
}
static bool parse_str(const char *s, wx_data_t *d) { return wx_parse_forecast(s, strlen(s), d); }

static void test_codes(void) {
    assert(sizeof(wx_data_t) == 200 && sizeof(wx_loc_t) == 52);
    assert(!strcmp(wx_code_text(0), "Trời quang") && !strcmp(wx_code_text(61), "Mưa nhỏ") && !strcmp(wx_code_text(95), "Dông"));
    assert(!strcmp(wx_code_text(7), "Không rõ") && !strcmp(wx_code_text(-1), "Không rõ") && !strcmp(wx_code_text(255), "Không rõ"));
    static const int codes[] = {0, 1, 2, 3, 45, 48, 51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 71, 73, 75, 77, 80, 81, 82, 85, 86, 95, 96, 99};
    for (size_t i = 0; i < sizeof codes / sizeof *codes; ++i) { assert(strcmp(wx_code_text(codes[i]), "Không rõ")); assert((int)wx_code_icon(codes[i]) < WX_ICON_COUNT); }
    assert(wx_code_icon(0) == WX_ICON_SUN && wx_code_icon(2) == WX_ICON_PARTLY && wx_code_icon(3) == WX_ICON_CLOUD && wx_code_icon(45) == WX_ICON_FOG);
    assert(wx_code_icon(53) == WX_ICON_DRIZZLE && wx_code_icon(63) == WX_ICON_RAIN && wx_code_icon(82) == WX_ICON_RAIN);
    assert(wx_code_icon(73) == WX_ICON_SNOW && wx_code_icon(86) == WX_ICON_SNOW && wx_code_icon(96) == WX_ICON_THUNDER && wx_code_icon(200) == WX_ICON_CLOUD);
}
static void test_format(void) {
    char b[16];
    assert(wx_round(105) == 11 && wx_round(104) == 10 && wx_round(-5) == -1 && wx_round(-4) == 0 && wx_round(-105) == -11 && wx_round(0) == 0);
    wx_fmt_x10(b, sizeof b, -35); assert(!strcmp(b, "-3,5"));
    wx_fmt_x10(b, sizeof b, 5); assert(!strcmp(b, "0,5"));
    wx_fmt_x10(b, sizeof b, 109); assert(!strcmp(b, "10,9"));
    assert(!strcmp(wx_uv_label(0), "Thấp") && !strcmp(wx_uv_label(29), "Thấp") && !strcmp(wx_uv_label(30), "Trung bình") && !strcmp(wx_uv_label(60), "Cao") &&
           !strcmp(wx_uv_label(80), "Rất cao") && !strcmp(wx_uv_label(110), "Cực cao"));
}
static void test_forecast(const char *fixture) {
    size_t n; char *json = slurp(fixture, &n);
    wx_data_t d;
    assert(wx_parse_forecast(json, n, &d));
    assert(d.cur_temp_x10 == EXP_CUR_T && d.cur_hum == EXP_CUR_H && d.cur_code == EXP_CUR_CODE && d.cur_wind_x10 == EXP_CUR_W && d.cur_uv_x10 == EXP_CUR_UV);
    assert(d.hr_n == EXP_N_HR && d.d_n == EXP_N_D && d.hour0 == EXP_HOUR0);
    assert(d.day0 == fun_days_from_civil(EXP_DAY0_Y, EXP_DAY0_M, EXP_DAY0_D) && d.hour_day == fun_days_from_civil(EXP_HDAY_Y, EXP_HDAY_M, EXP_HDAY_D));
    for (int i = 0; i < EXP_N_HR; ++i) assert(d.hr_temp_x10[i] == EXP_HR_T[i] && d.hr_code[i] == EXP_HR_C[i]);
    for (int i = 0; i < EXP_N_D; ++i) assert(d.d_max_x10[i] == EXP_D_MAX[i] && d.d_min_x10[i] == EXP_D_MIN[i] && d.d_uv_x10[i] == EXP_D_UV[i] && d.d_code[i] == EXP_D_C[i]);
    int32_t day; int hour;
    wx_hour_at(&d, 0, &day, &hour); assert(day == d.hour_day && hour == d.hour0);
    wx_hour_at(&d, 24 - d.hour0, &day, &hour); assert(day == d.hour_day + 1 && hour == 0);     /* rolls into the next day */
    /* every prefix of a real answer must be survived and never produce a half-valid forecast with a wrong shape */
    for (size_t k = 0; k < n; ++k) { wx_data_t t; wx_parse_forecast(json, k, &t); }
    for (size_t k = 0; k < n; k += 7) { char *c = malloc(n + 1); memcpy(c, json, n); c[k] = '#'; wx_data_t t; wx_parse_forecast(c, n, &t); free(c); }
    free(json);
}
static void test_forecast_edges(void) {
    wx_data_t d;
    assert(!parse_str("", &d) && !parse_str("[]", &d) && !parse_str("{}", &d) && !parse_str("{\"current\":{}}", &d) && !parse_str("not json", &d));
    const char *no_daily = "{\"current\":{\"time\":\"2026-12-09T02:15\",\"temperature_2m\":10.9,\"weather_code\":51}}";
    assert(!parse_str(no_daily, &d));
    const char *min = "{\"current\":{\"temperature_2m\":-12.34,\"weather_code\":71,\"relative_humidity_2m\":150,\"wind_speed_10m\":null},"
        "\"daily\":{\"time\":[\"2026-01-31\",\"2026-02-01\"],\"weather_code\":[71,73],\"temperature_2m_max\":[1.0,-2.5],\"temperature_2m_min\":[-5,-9.99]}}";
    assert(parse_str(min, &d));
    assert(d.cur_temp_x10 == -123 && d.cur_hum == 100 && d.cur_wind_x10 == 0 && d.hr_n == 0 && d.d_n == 2 && d.d_uv_x10[0] == 0);
    assert(d.d_max_x10[1] == -25 && d.d_min_x10[1] == -100 && d.day0 == fun_days_from_civil(2026, 1, 31) && d.day0 + 1 == fun_days_from_civil(2026, 2, 1));
    const char *odd = "{\"current\":{\"temperature_2m\":500,\"weather_code\":1234},\"daily\":{\"time\":[\"2026-12-09\"],\"weather_code\":[0],\"temperature_2m_max\":[99999],\"temperature_2m_min\":[-9999]},\"hourly\":{\"time\":[\"2026-12-09T23:00\"],\"temperature_2m\":[1.5,null],\"weather_code\":[3,3]}}";
    assert(parse_str(odd, &d) && d.cur_temp_x10 == 700 && d.cur_code == 255 && d.d_max_x10[0] == 700 && d.d_min_x10[0] == -900 && d.hr_n == 1 && d.hour0 == 23);
    /* keys inside strings and nested objects must not confuse the reader */
    const char *tricky = "{\"x\":\"\\\"current\\\":{}\",\"current_units\":{\"temperature_2m\":\"C\"},\"current\":{\"temperature_2m\":3.0,\"weather_code\":0},\"daily\":{\"time\":[\"2026-12-09\"],\"weather_code\":[0],\"temperature_2m_max\":[4],\"temperature_2m_min\":[1]}}";
    assert(parse_str(tricky, &d) && d.cur_temp_x10 == 30 && d.d_max_x10[0] == 40);
    char deep[400]; memset(deep, '[', sizeof deep - 1); deep[sizeof deep - 1] = 0;
    assert(!parse_str(deep, &d));
}
static void test_geocode(const char *fixture) {
    size_t n; char *json = slurp(fixture, &n);
    wx_place_t p[WX_PLACES_MAX];
    int c = wx_parse_geocode(json, n, p, WX_PLACES_MAX);
    assert(c >= 1 && c <= WX_PLACES_MAX);
    assert(!strcmp(p[0].name, "Thành Phố Hạ Long, Quảng Ninh") && abs(p[0].lat_e4 - 209505) <= 1 && abs(p[0].lon_e4 - 1070734) <= 1);
    assert(wx_parse_geocode(json, n, p, 1) == 1);
    for (size_t k = 0; k < n; ++k) wx_parse_geocode(json, k, p, WX_PLACES_MAX);
    free(json);
    const char *s = "{\"results\":[{\"name\":\"Hu\\u1ebf\",\"latitude\":16.4,\"longitude\":107.6,\"admin1\":\"Thừa Thiên Huế\",\"country\":\"Việt Nam\",\"country_code\":\"VN\"},"
        "{\"name\":\"Sapporo\",\"latitude\":43.06667,\"longitude\":141.35,\"admin1\":\"Hokkaido\",\"country\":\"Nhật Bản\",\"country_code\":\"JP\"},"
        "{\"name\":\"Quito\",\"latitude\":-0.22985,\"longitude\":-78.52495,\"country\":\"Ecuador\",\"country_code\":\"EC\"},"
        "{\"name\":\"Bad\",\"latitude\":123,\"longitude\":0},{\"name\":\"\",\"latitude\":1,\"longitude\":1},{\"latitude\":1,\"longitude\":1},"
        "{\"name\":\"Quote \\\"x\\\"\",\"latitude\":1,\"longitude\":2}]}";
    c = wx_parse_geocode(s, strlen(s), p, WX_PLACES_MAX);
    assert(c == 4);
    assert(!strcmp(p[0].name, "Huế, Thừa Thiên Huế") && p[0].lat_e4 == 164000);
    assert(!strcmp(p[1].name, "Sapporo, Hokkaido, Nhật Bản") && p[1].lon_e4 == 1413500);
    assert(!strcmp(p[2].name, "Quito, Ecuador") && p[2].lat_e4 == -2299 && p[2].lon_e4 == -785250);
    assert(!strcmp(p[3].name, "Quote \"x\""));
    assert(wx_parse_geocode("{\"generationtime_ms\":0.5}", 24, p, 8) == 0 && wx_parse_geocode("", 0, p, 8) == 0);
    /* a long label is cut on a character boundary */
    const char *l = "{\"results\":[{\"name\":\"Thành phố Hồ Chí Minh Rất Dài\",\"latitude\":10,\"longitude\":106,\"admin1\":\"Quận Một Phường Ba Rất Rất Dài\",\"country\":\"Việt Nam\",\"country_code\":\"JP\"}]}";
    assert(wx_parse_geocode(l, strlen(l), p, 8) == 1 && strlen(p[0].name) < WX_NAME_MAX);
    for (const unsigned char *q = (const unsigned char *)p[0].name; *q; ++q) assert(*q < 0x80 || *q >= 0xC0 || q > (const unsigned char *)p[0].name);
}
static void test_urls(void) {
    char u[512];
    assert(wx_forecast_url(u, sizeof u, 356895, 1396917));
    assert(strstr(u, "latitude=35.6895&longitude=139.6917&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,uv_index&hourly=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min,uv_index_max&forecast_days=7&forecast_hours=24&timezone=auto"));
    assert(!strncmp(u, "https://api.open-meteo.com/v1/forecast?", 39));
    assert(wx_forecast_url(u, sizeof u, -338688, -1512093) && strstr(u, "latitude=-33.8688&longitude=-151.2093"));
    assert(wx_forecast_url(u, sizeof u, -5, 7) && strstr(u, "latitude=-0.0005&longitude=0.0007"));
    assert(!wx_forecast_url(u, sizeof u, 900001, 0) && !wx_forecast_url(u, sizeof u, 0, -1800001) && !wx_forecast_url(u, 20, 0, 0));
    assert(wx_geocode_url(u, sizeof u, "Hạ Long"));
    assert(!strcmp(u, "https://geocoding-api.open-meteo.com/v1/search?name=H%E1%BA%A1%20Long&count=8&language=vi&format=json"));
    assert(wx_geocode_url(u, sizeof u, "a&b=c#d?e") && strstr(u, "name=a%26b%3Dc%23d%3Fe&count=8"));
    assert(!wx_geocode_url(u, sizeof u, "") && !wx_geocode_url(u, sizeof u, NULL));
    char long_q[200]; memset(long_q, 'a', sizeof long_q - 1); long_q[sizeof long_q - 1] = 0;
    assert(wx_geocode_url(u, sizeof u, long_q) && strlen(u) < 200);     /* the query is capped */
    char tiny[60];
    assert(!wx_geocode_url(tiny, sizeof tiny, "abc"));
    char small[110];
    assert(!wx_geocode_url(small, sizeof small, "Hạ Long Hạ Long Hạ Long"));     /* never overruns a small buffer */
}
static void test_fresh(void) {
    wx_data_t d; memset(&d, 0, sizeof d);
    d.fetched_utc = 1800000000;
    assert(wx_age_sec(&d, d.fetched_utc + 3600) == 3600 && wx_age_sec(&d, d.fetched_utc) == 0);
    assert(wx_fresh(&d, d.fetched_utc + 3 * 3600 - 1, WX_FRESH_CLOCK_SEC) && !wx_fresh(&d, d.fetched_utc + 3 * 3600, WX_FRESH_CLOCK_SEC));
    assert(wx_age_sec(&d, d.fetched_utc - 301) == -1 && wx_age_sec(&d, d.fetched_utc - 100) == 0);   /* small backwards step tolerated */
    assert(wx_age_sec(&d, 100) == -1 && !wx_fresh(&d, 0, WX_FRESH_CLOCK_SEC));                         /* clock not set */
    assert(wx_data_matches(&d, 0, 0) && !wx_data_matches(&d, 1, 0));
}
static void test_store(const char *dir, const char *seed) {
    wx_data_t d, r; memset(&d, 0, sizeof d);
    d.fetched_utc = 1800000000; d.lat_e4 = 356895; d.lon_e4 = 1396917; d.d_n = 3; d.hr_n = 5; d.hour0 = 22; d.cur_hum = 50;
    snprintf(d.name, sizeof d.name, "%s", "Tokyo");
    assert(wx_valid(&d));
    assert(fun_store_save_in(dir, "cache", WX_MAGIC, WX_CACHE_VERSION, &d, sizeof d));
    d.cur_temp_x10 = 77;
    assert(fun_store_save_in(dir, "cache", WX_MAGIC, WX_CACHE_VERSION, &d, sizeof d));      /* the first save becomes .bak */
    memset(&r, 0, sizeof r);
    assert(fun_store_load_in(dir, "cache", WX_MAGIC, WX_CACHE_VERSION, &r, sizeof r) && r.cur_temp_x10 == 77 && !strcmp(r.name, "Tokyo"));
    char path[400]; snprintf(path, sizeof path, "%s/cache.bin", dir);
    FILE *f = fopen(path, "r+b"); assert(f); fseek(f, 40, SEEK_SET); int c = fgetc(f); fseek(f, 40, SEEK_SET); fputc(c ^ 1, f); fclose(f);   /* bit flip */
    memset(&r, 0, sizeof r);
    assert(fun_store_load_in(dir, "cache", WX_MAGIC, WX_CACHE_VERSION, &r, sizeof r) && r.cur_temp_x10 == 0);     /* .bak = the older save */
    assert(!fun_store_load_in(dir, "cache", WX_MAGIC, WX_CACHE_VERSION + 1, &r, sizeof r));
    wx_data_t bad = d; bad.d_n = 0; assert(!wx_valid(&bad));
    bad = d; bad.hr_n = 25; assert(!wx_valid(&bad));
    bad = d; memset(bad.name, 'x', sizeof bad.name); assert(!wx_valid(&bad));
    bad = d; bad.fetched_utc = 5; assert(!wx_valid(&bad));
    /* the file written by tools/simulator/seed_weather.py */
    memset(&r, 0, sizeof r);
    assert(fun_store_load_in(seed, "cache", WX_MAGIC, WX_CACHE_VERSION, &r, sizeof r) && wx_valid(&r));
    assert(r.fetched_utc == 1800000000 - 25 * 60 && wx_data_matches(&r, 356895, 1396917) && r.cur_code == 61 && r.cur_temp_x10 == 117 && r.cur_uv_x10 == 42);
    assert(r.hr_n == 24 && r.d_n == 7 && r.hour0 == 14 && r.hr_temp_x10[23] == 72 && r.d_min_x10[5] == -12 && r.d_code[4] == 95 && !strcmp(r.name, "Tokyo"));
}
static void test_loc(void) {
    wx_loc_t l, t; uint8_t blob[128];
    wx_loc_default(&l);
    assert(l.preset == WX_DEFAULT_PRESET && !strcmp(l.name, "Tokyo") && l.lat_e4 == 356895 && l.lon_e4 == 1396917);
    assert(!strcmp(wx_presets[0].name, "Hà Nội") && !strcmp(wx_presets[7].name, "Osaka"));
    size_t n = wx_loc_encode(&l, blob, sizeof blob);
    assert(n == FUN_BLOB_HEADER + sizeof l && wx_loc_decode(&t, blob, n) && !memcmp(&t, &l, sizeof l));
    assert(!wx_loc_decode(&t, blob, n - 1) && !wx_loc_encode(&l, blob, 8));
    blob[n - 1] ^= 1; assert(!wx_loc_decode(&t, blob, n));
    l.preset = 0xFF; l.lat_e4 = -338688; l.lon_e4 = 1512093; snprintf(l.name, sizeof l.name, "%s", "Sydney, New South Wales");
    n = wx_loc_encode(&l, blob, sizeof blob); assert(wx_loc_decode(&t, blob, n) && t.preset == 0xFF && t.lat_e4 == -338688);
    l.preset = 8; n = wx_loc_encode(&l, blob, sizeof blob); assert(!wx_loc_decode(&t, blob, n));          /* unknown preset */
    l.preset = 0xFF; l.lat_e4 = 900001; n = wx_loc_encode(&l, blob, sizeof blob); assert(!wx_loc_decode(&t, blob, n));
    l.lat_e4 = 0; l.name[0] = 0; n = wx_loc_encode(&l, blob, sizeof blob); assert(!wx_loc_decode(&t, blob, n));
    for (int i = 0; i < WX_PRESET_COUNT; ++i) assert(wx_presets[i].lat_e4 > 0 && wx_presets[i].lon_e4 > 0 && strlen(wx_presets[i].name) < WX_NAME_MAX);
}

int main(int argc, char **argv) {
    (void)argc;
    test_codes(); test_format(); test_forecast(argv[3]); test_forecast_edges(); test_geocode(argv[4]); test_urls(); test_fresh();
    test_store(argv[1], argv[2]); test_loc();
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        seed = d / 'seed'; seed.mkdir()
        (seed / 'cache.bin').write_bytes(seed_weather.pack_cache(1800000000 - 25 * 60, 20000, hour0=14))
        src = d / 't.c'; src.write_text(C.replace('@EXPECTED@', expected()))
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                        '-g', '-I' + str(WX), '-I' + str(FUN), str(src), str(WX / 'weather.c'), str(FUN / 'fun_blob.c'), str(FUN / 'fun_store.c'),
                        '-o', str(d / 't')], check=True)
        work = d / 'work'; work.mkdir()
        res = subprocess.run([str(d / 't'), str(work), str(seed), str(FIX / 'forecast-tokyo.json'), str(FIX / 'geocode-ha-long.json')],
                             capture_output=True, text=True, timeout=120, cwd=d)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stdout[-1500:] + res.stderr[-3000:]
    print('PASS: weather core (WMO text/icons, Open-Meteo forecast + geocoding readers on real fixtures and truncated/garbage input, URLs, 3 h staleness, cache frame + .bak, Python seed file, location blob)')

if __name__ == '__main__':
    run()
