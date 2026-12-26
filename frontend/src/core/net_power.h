/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Wi-Fi radio power save, and the device power state the Web Companion shows
 * its browsers (docs/ux/network-settings.md "wi-fi power saving",
 * docs/web-companion.md "device power").
 *
 * Power save is on only when ALL hold: settings > battery & sleep > wi-fi rests
 * is on (master switch), the companion reports no operation in progress (webd
 * STATUS busy), no ssh session is connected, no update / backup / scrape /
 * PortMaster / Files job runs (jobs_busy), and the screen is off. Never with
 * the screen on (D24 reverted 2026-12-18, docs/wifi-diagnostics.md §3).
 * Activity turns it off at once. Never scans.
 * Applied on changes only (one `pocket-net wifi-powersave on|off` per edge). */

/* Every frame from main_idle.c. */
void net_power_frame(int screen_off, int jobs_busy);

/* Right before suspend (shell_do_sleep): tells pocket-webd "SLEEPING user"
 * synchronously (<= 1.2 s) so open browsers get the notice while Wi-Fi is
 * still up; forgets the applied state so the wake re-sends "awake" + off. */
void net_power_before_sleep(void);
