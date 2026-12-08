/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 25b: key map OUTSIDE books (hardware page keys on the main pages, orange key short press when not
 * reading). Pure logic only: versioned blob encode/decode and the action -> effect table. Storage is keymap25_store.c,
 * wiring is the KIIKO_VI_PROFILE branches of app_loop.c. Inside books upstream's reader controls stay in charge; the
 * orange long press = Home (wave 14) is fixed and never goes through here. Host-tested by tools/keymap25_host_test.py.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    KM_DEFAULT = 0,   /* keep today's behaviour (page keys: previous/next tab; orange: upstream's short action) */
    KM_NONE, KM_HOME, KM_BACK, KM_REFRESH, KM_TAB_PREV, KM_TAB_NEXT, KM_LIGHT, KM_SLEEP,
    KM_ACTION_COUNT
} km_action_t;

typedef enum { KM_SLOT_PAGE_UP = 0, KM_SLOT_PAGE_DOWN, KM_SLOT_ORANGE, KM_SLOTS } km_slot_t;

typedef struct { uint8_t action[KM_SLOTS]; } km_map_t;

/* blob v1: [0]=version 1, [1]=slot count n, [2..2+n)=actions, last byte = checksum ((sum of the others) ^ 0xA5) */
#define KM_BLOB_MAX (3 + KM_SLOTS)
void km_defaults(km_map_t *m);
size_t km_encode(const km_map_t *m, uint8_t out[KM_BLOB_MAX]);
/* false (and *m = defaults) for an empty/short/bad-version/bad-checksum blob. A blob written with fewer slots (older
 * firmware) keeps the new slots at default; extra slots (newer firmware) are ignored; an out-of-range action = default. */
bool km_decode(const uint8_t *blob, size_t len, km_map_t *m);
bool km_action_valid(int a);
/* actions offered per slot, in menu order (page keys: no KM_BACK, they only act on the main pages) */
size_t km_choices(int slot, km_action_t *out, size_t cap);

typedef enum { KME_PASS, KME_NOOP, KME_HOME, KME_BACK, KME_REFRESH, KME_TAB, KME_LIGHT, KME_SLEEP } km_effect_t;
typedef struct { km_effect_t effect; int tab; /* KME_TAB: target root 0..3 */ } km_result_t;
typedef struct {
    bool at_home;      /* current page is Home */
    int tab;           /* main root index 0..3, -1 on a sub page */
    bool nav_blocked;  /* page forbids leaving now (OTA write...) */
    bool can_back;     /* a sub page that Back can leave */
} km_ctx_t;
km_result_t km_dispatch(int action, const km_ctx_t *c);
