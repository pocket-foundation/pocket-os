/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Call first thing in main(): from then on the process ends without running
 * shared-library destructors (exit handlers registered later still run first).
 * The A133 video engine blob libVE, dlopen()ed by FFmpeg's h264_cedar decoder
 * on the first hardware-decoded video, can segfault in its destructors; that
 * would turn every UI exit (game handoff, power off) into a crash. Linux only. */
void main_exit_install(void);
