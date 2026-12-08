/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 14: orange key decision, see orange_key.h.
 */
#include "orange_key.h"

orange_action_t orange_key_decide(int event, const orange_ctx_t *c) {
    if (event == ORANGE_EV_NONE) return ORANGE_IGNORE;
    if (event != ORANGE_EV_LONG) return ORANGE_PASS;           /* short press: unchanged */
    if (!c) return ORANGE_IGNORE;
    if (c->at_home && !c->keyboard_open) return ORANGE_MENU;   /* already Home: the only way to change the short-press action */
    if (c->nav_blocked) return ORANGE_IGNORE;
    if (c->keyboard_open) return c->fun_editing ? ORANGE_SAVE_HOME : ORANGE_IGNORE;   /* other editors: Back would drop the text, so stay */
    return ORANGE_HOME;
}
