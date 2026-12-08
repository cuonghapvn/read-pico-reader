/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 14: what the orange key (GPIO61, "AI" key) does. Pure decision only; the loop in app_loop.c owns the
 * wiring. Press classification (debounce, ~500 ms long event, no short event after a long one) stays in upstream's
 * components/metalio_hw/metalio_ai_key.c. Host-tested by tools/orange_key_host_test.py.
 */
#pragma once
#include <stdbool.h>

/* Same values as METALIO_AI_NONE/SHORT/LONG in metalio_hw.h (app_loop.c asserts it). */
enum { ORANGE_EV_NONE = 0, ORANGE_EV_SHORT = 1, ORANGE_EV_LONG = 2 };

typedef enum {
    ORANGE_PASS,        /* leave to the upstream short-press action */
    ORANGE_IGNORE,      /* do nothing, no redraw */
    ORANGE_MENU,        /* on Home: open upstream's short-press action menu (ui_ai_menu) */
    ORANGE_HOME,        /* go to Home; the app's on_exit saves its state */
    ORANGE_SAVE_HOME    /* the Tiện ích keyboard editor is open: save its text as Xong would, then Home */
} orange_action_t;

typedef struct {
    bool at_home;          /* current page is already Home */
    bool nav_blocked;      /* page forbids leaving now (OTA write...) */
    bool keyboard_open;    /* some page has the shared keyboard open */
    bool fun_editing;      /* ...and it is the Tiện ích editor, which can save a draft */
} orange_ctx_t;

/// The loop only calls this when the upstream gate (no setup flow, lock, power dialog, PMU/VCOM page, OTA/USB/download) passed.
orange_action_t orange_key_decide(int event, const orange_ctx_t *c);
