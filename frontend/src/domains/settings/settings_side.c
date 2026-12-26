/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings > buttons: live help of the home button and side switch rows
 * (docs/ux/03-system-flows-and-states.md "Home button", "Side switch"). The
 * shell applies the choices (shell/shell_keys.c reads prefs every loop); the
 * switch rows say what the switch reads now, so the user can check which
 * position is "on". */
#include "domains/settings/settings_priv.h"
#include "domains/settings/ctrl_conf.h"
#include "core/side_switch.h"

const char *set_side_help(const setting_item_t *it) {
    if ((it->id == SID_HOME_SHORT || it->id == SID_HOME_LONG) && ctrl_home_is_hotkey())
        return "Does nothing now: the home button is used by your shortcuts.";
    if (it->id != SID_SIDE_FN && it->id != SID_SIDE_INVERT) return NULL;
    int raw = side_switch_raw(), on = side_switch_on();
    if (raw < 0) return it->id == SID_SIDE_FN ? "What the side switch does when it is on. No reading now." : NULL;
    if (it->id == SID_SIDE_FN) return on ? "The switch is on now." : "The switch is off now.";
    return on ? "The switch reads on now. Swap it if you think of this position as off."
              : "The switch reads off now. Swap it if you think of this position as on.";
}
