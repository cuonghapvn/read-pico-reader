/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: weather (own code). Pure core, host-tested by tools/weather_host_test.py: WMO code -> Vietnamese
 * text + icon class, a small JSON reader for the two Open-Meteo answers (forecast, geocoding), the fixed cache frame,
 * staleness, request URLs and the location blob. Data: Open-Meteo.com (CC BY 4.0). No network, no globals.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WX_HOURS 24
#define WX_DAYS 7
#define WX_NAME_MAX 40
#define WX_PLACES_MAX 8
#define WX_FRESH_CLOCK_SEC (3 * 3600)      /* the clock page shows the temperature only when the data is younger than this */
#define WX_MAGIC 0x57583139u               /* "WX19" */
#define WX_CACHE_VERSION 1
#define WX_LOC_VERSION 1

typedef enum { WX_ICON_SUN, WX_ICON_PARTLY, WX_ICON_CLOUD, WX_ICON_FOG, WX_ICON_DRIZZLE, WX_ICON_RAIN, WX_ICON_SNOW, WX_ICON_THUNDER, WX_ICON_COUNT } wx_icon_t;

/* Cache frame body: little endian, naturally aligned with no implicit padding (rsv fills the tail), so seed_weather.py writes the same 200 bytes. */
typedef struct {
    int64_t fetched_utc;                  /* epoch seconds of the successful fetch */
    int32_t lat_e4, lon_e4;               /* location the data is for (degrees * 1e4) */
    int32_t day0;                         /* day number (days since 1970-01-01, local) of daily[0] */
    int32_t hour_day;                     /* day number of hourly[0] */
    int16_t cur_temp_x10, cur_wind_x10, cur_uv_x10;
    int16_t hr_temp_x10[WX_HOURS];
    int16_t d_max_x10[WX_DAYS], d_min_x10[WX_DAYS], d_uv_x10[WX_DAYS];
    uint8_t cur_hum, cur_code;
    uint8_t hour0;                        /* local hour (0-23) of hourly[0] */
    uint8_t hr_n, d_n;                    /* valid entries */
    uint8_t hr_code[WX_HOURS];
    uint8_t d_code[WX_DAYS];
    char name[WX_NAME_MAX];
    uint8_t rsv[4];
} wx_data_t;

typedef struct { char name[WX_NAME_MAX]; int32_t lat_e4, lon_e4; } wx_place_t;
extern const wx_place_t wx_presets[8];    /* Hà Nội, TP Hồ Chí Minh, Đà Nẵng, Huế, Hải Phòng, Cần Thơ, Tokyo, Osaka */
#define WX_PRESET_COUNT 8
#define WX_DEFAULT_PRESET 6               /* Tokyo */

const char *wx_code_text(int code);       /* Vietnamese condition for a WMO code ("Trời quang", "Mưa nhỏ", ...) */
wx_icon_t wx_code_icon(int code);
const char *wx_uv_label(int uv_x10);      /* Thấp / Trung bình / Cao / Rất cao / Cực cao */
/// "-3,5" style text (comma decimal) of a value in tenths.
void wx_fmt_x10(char *out, size_t cap, int v_x10);
/// Rounded whole degrees of a tenths value (half away from zero).
int wx_round(int v_x10);

/// Parse an Open-Meteo forecast answer (current + hourly + daily, timezone=auto). Fills everything except
/// fetched_utc, lat/lon and name (the caller sets them). False when `current` or `daily` is missing/invalid.
bool wx_parse_forecast(const char *json, size_t len, wx_data_t *out);
/// Parse a geocoding answer: up to `max` places ("Name, Admin1, Country" in `name`, ASCII/UTF-8 kept). Returns the count.
int wx_parse_geocode(const char *json, size_t len, wx_place_t *out, int max);

bool wx_forecast_url(char *out, size_t cap, int32_t lat_e4, int32_t lon_e4);
bool wx_geocode_url(char *out, size_t cap, const char *query);   /* percent-encodes UTF-8, language=vi, count 8 */

/// Weekday-independent local hour/day of hourly[i] (hour rolls into the next day).
void wx_hour_at(const wx_data_t *d, int i, int32_t *day, int *hour);
bool wx_valid(const wx_data_t *d);                                /* structural sanity of a loaded cache */
bool wx_data_matches(const wx_data_t *d, int32_t lat_e4, int32_t lon_e4);
/// Age in seconds, -1 when the clock is not set or the data is "from the future".
int64_t wx_age_sec(const wx_data_t *d, int64_t now);
bool wx_fresh(const wx_data_t *d, int64_t now, int64_t max_age_sec);

/// Location blob (NVS value): framed with fun_blob (magic, version, FNV). `preset` is 0..7 or 0xFF for a searched place.
typedef struct { int32_t lat_e4, lon_e4; uint8_t preset, rsv[3]; char name[WX_NAME_MAX]; } wx_loc_t;
void wx_loc_default(wx_loc_t *loc);
size_t wx_loc_encode(const wx_loc_t *loc, uint8_t *out, size_t cap);
bool wx_loc_decode(wx_loc_t *loc, const uint8_t *in, size_t n);
