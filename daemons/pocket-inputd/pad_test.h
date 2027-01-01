/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: "Check the controls" in Settings. While that page is open every button, both sticks and the side
 * switch are told to it alone, as they are: no mapping, no shortcuts, nothing on the pad, so no button does its job.
 *
 * The page makes a pipe, <run>/pad-test, and reads it; we write lines:
 *   d NAME / u NAME   the button went down / up (NAME as in buttons.conf)
 *   h NAME            it was down already when the page opened
 *   w 0|1             raw level of the side switch
 *   s LX LY RX RY     raw values of the sticks
 * The page gone, for whatever reason, closes the pipe: then everything works as before, at once. */
#pragma once

void pad_test_check(int wanted, long now);   /* each round; wanted = <run>/pad-test is there */
int  pad_test_on(void);
int  pad_test_fd(void);         /* for poll(): an error on it = the page is gone (pad_test_stop) */
void pad_test_stop(void);

void pad_test_held(const char *name);
void pad_test_button(const char *name, int pressed);
void pad_test_side(int raw);
void pad_test_sticks(int lx, int ly, int rx, int ry, long now);
long pad_test_stick_ms(long now);   /* until the sticks are read again */
