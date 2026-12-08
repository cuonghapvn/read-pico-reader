/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 25b: see keymap25.h. */
#include "keymap25.h"

bool km_action_valid(int a) { return a >= 0 && a < KM_ACTION_COUNT; }
void km_defaults(km_map_t *m) { for (int i = 0; i < KM_SLOTS; ++i) m->action[i] = KM_DEFAULT; }
static uint8_t sum_(const uint8_t *p, size_t n) { unsigned s = 0; for (size_t i = 0; i < n; ++i) s += p[i]; return (uint8_t)(s ^ 0xA5); }
size_t km_encode(const km_map_t *m, uint8_t out[KM_BLOB_MAX]) {
    out[0] = 1; out[1] = KM_SLOTS;
    for (int i = 0; i < KM_SLOTS; ++i) out[2 + i] = km_action_valid(m->action[i]) ? m->action[i] : KM_DEFAULT;
    out[2 + KM_SLOTS] = sum_(out, 2 + KM_SLOTS);
    return KM_BLOB_MAX;
}
bool km_decode(const uint8_t *b, size_t len, km_map_t *m) {
    km_defaults(m);
    if (!b || len < 3 || b[0] != 1) return false;
    size_t n = b[1];
    if (n > 32 || len != 3 + n || sum_(b, 2 + n) != b[2 + n]) return false;
    for (size_t i = 0; i < n && i < KM_SLOTS; ++i) m->action[i] = km_action_valid(b[2 + i]) ? b[2 + i] : KM_DEFAULT;
    return true;
}
size_t km_choices(int slot, km_action_t *out, size_t cap) {
    static const km_action_t page[] = {KM_DEFAULT, KM_NONE, KM_HOME, KM_REFRESH, KM_TAB_PREV, KM_TAB_NEXT, KM_LIGHT, KM_SLEEP};
    static const km_action_t orange[] = {KM_DEFAULT, KM_NONE, KM_HOME, KM_BACK, KM_REFRESH, KM_TAB_PREV, KM_TAB_NEXT, KM_LIGHT, KM_SLEEP};
    const km_action_t *src = slot == KM_SLOT_ORANGE ? orange : page;
    size_t n = slot == KM_SLOT_ORANGE ? sizeof orange / sizeof *orange : sizeof page / sizeof *page;
    if (n > cap) n = cap;
    for (size_t i = 0; i < n; ++i) out[i] = src[i];
    return n;
}
km_result_t km_dispatch(int action, const km_ctx_t *c) {
    km_result_t r = {KME_NOOP, 0};
    switch (action) {
    case KM_DEFAULT: r.effect = KME_PASS; break;
    case KM_HOME: if (!c->nav_blocked && !c->at_home) r.effect = KME_HOME; break;
    case KM_BACK: if (!c->nav_blocked && c->can_back) r.effect = KME_BACK; break;
    case KM_TAB_PREV: case KM_TAB_NEXT:
        if (!c->nav_blocked && c->tab >= 0 && c->tab < 4) { r.effect = KME_TAB; r.tab = (c->tab + (action == KM_TAB_PREV ? 3 : 1)) % 4; }
        break;
    case KM_REFRESH: r.effect = KME_REFRESH; break;
    case KM_LIGHT: r.effect = KME_LIGHT; break;
    case KM_SLEEP: r.effect = KME_SLEEP; break;
    default: break;   /* KM_NONE and garbage */
    }
    return r;
}
