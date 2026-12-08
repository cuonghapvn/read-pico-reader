/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 9: four small on/off preferences of the Vietnamese build, one NVS byte (`vi_prefs`, namespace
 * KIIKO_BOARD_SETTINGS_NAMESPACE), cached after the first read. Defaults: lunar date off, battery % shown, auto-capitalise
 * on, page frame off. Only compiled under KIIKO_VI_PROFILE.
 */
#pragma once
#include <stdbool.h>

typedef enum { VI_PREF_LUNAR, VI_PREF_BATTERY_PCT, VI_PREF_AUTOCAP, VI_PREF_PAGE_FRAME, VI_PREF_BIG_TEXT /* wave 13, default off */ } vi_pref_t;

bool vi_pref_get(vi_pref_t pref);
/* Returns false when the value could not be stored (the cached value is then left unchanged). */
bool vi_pref_set(vi_pref_t pref, bool on);

/* Text-area inset in pixels on every side while the page frame is on, else 0. Also used by the layout (pagination). */
int vi_page_frame_inset(void);
