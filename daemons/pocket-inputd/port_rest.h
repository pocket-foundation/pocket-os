/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: the power button and the battery while a PortMaster port runs (the UI, which answers both, is not
 * running). A press on power stops the port where it is and turns the screen off, the next one goes on; other
 * buttons do nothing meanwhile. "Lock buttons" on the side switch stops it too, with the picture left on. The battery
 * is looked at twice a minute: a line on the screen at 10 % and 5 %, and at 2 % the port is ended in time, so that
 * the UI comes back and turns the handheld off properly (core/sys_power.c has the same numbers). */
#pragma once

void port_rest_active(int on, long now);   /* a port runs / is gone (then the screen is on again) */
int  port_rest_fd(void);                   /* the power button for poll(), -1 = none */
void port_rest_read(long now);             /* it was pressed */
int  port_rest_dark(void);
int  port_rest_quiet(void);                /* the port stands still: nothing may reach the pad */
long port_rest_tick(long now);             /* ms to the next look, -1 = none */
void port_rest_key(int down, long now);    /* what port_rest_read() does for each press (tests) */
