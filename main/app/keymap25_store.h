/* SPDX-License-Identifier: LicenseRef-Kiikoread-Personal-Study-1.0
 * vi profile wave 25b: NVS storage of the key map (blob `keymap25_v1`, format in keymap25.h). Cached after the first read. */
#pragma once
#include "keymap25.h"
km_action_t km_get(km_slot_t slot);
bool km_set(km_slot_t slot, km_action_t action);   /* false when the NVS write fails (cache unchanged) */
