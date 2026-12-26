/* SPDX-License-Identifier: AGPL-3.0-only */
/* Curated time zones as POSIX TZ strings (no tzdata on the image).
 * settings.conf stores the INDEX: append new zones at the end, never reorder.
 * Index 0 (UTC) is the default. DST rules are the current ones (2026). */
#include "core/clock.h"

static const struct { const char *name, *off, *posix; } k_tz[CLOCK_TZ_COUNT] = {
    {"UTC",                   "UTC",       "UTC0"},
    {"Honolulu",              "UTC-10",    "HST10"},
    {"Anchorage",             "UTC-9",     "AKST9AKDT,M3.2.0,M11.1.0"},
    {"Los Angeles",           "UTC-8",     "PST8PDT,M3.2.0,M11.1.0"},
    {"Denver",                "UTC-7",     "MST7MDT,M3.2.0,M11.1.0"},
    {"Phoenix",               "UTC-7",     "MST7"},
    {"Chicago",               "UTC-6",     "CST6CDT,M3.2.0,M11.1.0"},
    {"Mexico City",           "UTC-6",     "CST6"},
    {"New York",              "UTC-5",     "EST5EDT,M3.2.0,M11.1.0"},
    {"Sao Paulo",             "UTC-3",     "<-03>3"},
    {"London",                "UTC+0",     "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Lagos",                 "UTC+1",     "WAT-1"},
    {"Paris, Berlin, Madrid", "UTC+1",     "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Athens, Helsinki",      "UTC+2",     "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"Johannesburg",          "UTC+2",     "SAST-2"},
    {"Istanbul",              "UTC+3",     "<+03>-3"},
    {"Moscow",                "UTC+3",     "MSK-3"},
    {"Nairobi",               "UTC+3",     "EAT-3"},
    {"Dubai",                 "UTC+4",     "<+04>-4"},
    {"Karachi",               "UTC+5",     "PKT-5"},
    {"Kolkata, Delhi",        "UTC+5:30",  "IST-5:30"},
    {"Dhaka",                 "UTC+6",     "<+06>-6"},
    {"Bangkok, Hanoi",        "UTC+7",     "<+07>-7"},
    {"Jakarta (WIB)",         "UTC+7",     "WIB-7"},
    {"Bali, Makassar (WITA)", "UTC+8",     "WITA-8"},
    {"Singapore",             "UTC+8",     "<+08>-8"},
    {"Shanghai, Beijing",     "UTC+8",     "CST-8"},
    {"Manila",                "UTC+8",     "PST-8"},
    {"Jayapura (WIT)",        "UTC+9",     "WIT-9"},
    {"Tokyo",                 "UTC+9",     "JST-9"},
    {"Seoul",                 "UTC+9",     "KST-9"},
    {"Sydney, Melbourne",     "UTC+10",    "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"Auckland",              "UTC+12",    "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};

static int ok(int i) { return i >= 0 && i < CLOCK_TZ_COUNT; }
const char *clock_tz_name(int i)   { return k_tz[ok(i) ? i : 0].name; }
const char *clock_tz_offset(int i) { return k_tz[ok(i) ? i : 0].off; }
const char *clock_tz_posix(int i)  { return k_tz[ok(i) ? i : 0].posix; }
