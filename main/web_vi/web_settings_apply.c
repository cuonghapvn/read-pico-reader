/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 26: glue between the phone web page and the on-device settings. Every value reaches the same setter the
 * on-device settings page uses (the setters validate again and keep the NVS keys), then is read back; the request only
 * succeeds when the stored value equals the requested one. No credential is ever read here: KOSync only exposes its
 * on/off switch. */
#include "web_settings.h"
#include "settings.h"
#include "vi_prefs.h"
#include "reader_rotate.h"
#include "kosync_store.h"
#include "lock_plate_store.h"
#include "read_pico_pmu.h"

static int get(wvs_key_t k) {
    switch (k) {
    case WVS_HOME: return (int)app_settings_home_component();
    case WVS_SHELF: return app_settings_shelf_style();
    case WVS_FONT: return app_settings_system_font_size();
    case WVS_LOCK: return app_settings_lock_style();
    case WVS_NOTEFRAME: return lock_plate_get()->note_frame;
    case WVS_TURN: return app_settings_reader_turn_effect();
    case WVS_FRAME: return vi_page_frame_style();
    case WVS_BIGTEXT: return vi_pref_get(VI_PREF_BIG_TEXT);
    case WVS_LUNAR: return vi_pref_get(VI_PREF_LUNAR);
    case WVS_BATT: return vi_pref_get(VI_PREF_BATTERY_PCT);
    case WVS_KOSYNC: return kosync_store_auto_get();
    default: return -1;
    }
}

bool wvs_apply(const wvs_cmd_t *c) {
    if (!c || !wvs_valid(c->key, c->value)) return false;
    const int v = c->value;
    switch (c->key) {
    case WVS_HOME: app_settings_set_home_component((app_home_component_t)v); break;
    case WVS_SHELF: app_settings_set_shelf_style((uint8_t)v); break;
    case WVS_FONT: app_settings_set_system_font_size((uint8_t)v); break;
    case WVS_LOCK: app_settings_set_lock_style((uint8_t)v); break;
    case WVS_NOTEFRAME: {
        lock_plate_t t = *lock_plate_get();
        t.note_frame = (uint8_t)v;
        if (!lock_plate_set(&t)) return false;
        break;
    }
    case WVS_TURN: app_settings_set_reader_turn_effect((uint8_t)v); break;
    case WVS_FRAME: vi_page_frame_set_style(v); break;
    case WVS_BIGTEXT: vi_pref_set(VI_PREF_BIG_TEXT, v != 0); break;
    case WVS_LUNAR: vi_pref_set(VI_PREF_LUNAR, v != 0); break;
    case WVS_BATT: vi_pref_set(VI_PREF_BATTERY_PCT, v != 0); break;
    case WVS_KOSYNC: kosync_store_auto_set(v != 0); break;
    default: return false;
    }
    return get(c->key) == v;
}

void wvs_snapshot(int vals[WVS_COUNT], int *battery, int *charging, int *wallpaper) {
    for (int k = 0; k < WVS_COUNT; ++k) vals[k] = get((wvs_key_t)k);
    const pmu_snapshot_t *p = read_pico_pmu_get();
    *battery = pmu_battery_percent(p);
    *charging = pmu_battery_charging(p);
    *wallpaper = app_settings_wallpaper_path()[0] != 0;
}
