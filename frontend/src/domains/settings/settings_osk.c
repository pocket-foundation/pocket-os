/* SPDX-License-Identifier: AGPL-3.0-only */
/* Password / network-name keyboard (docs/ux/network-settings.md §7): the Wi-Fi
 * setup of the shared keyboard in core/osk.c. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net_priv.h"

#include <stdio.h>

void osk_open(int name_step, const char *for_name, const char *initial, int allow_empty,
              const char *msg, int msg_err) {
    char title[96];
    if (name_step) snprintf(title, sizeof(title), "Network name");
    else snprintf(title, sizeof(title), "Password for %s", for_name ? for_name : "");
    osk_cfg_t c = {
        .title = title,
        .placeholder = name_step ? "Enter the network's name" : "Enter password",
        .submit = name_step ? "Next" : "Join",
        .password = !name_step,
        .maxlen = name_step ? 32 : 63,
        .minlen = name_step ? 1 : 8,
        .allow_empty = !name_step && allow_empty,
        .short_msg = name_step ? "" : "Passwords have at least 8 characters.",
    };
    osk_open_cfg(&c, initial, msg, msg_err);
}
