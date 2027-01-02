/* SPDX-License-Identifier: AGPL-3.0-only */
/* Per-system picture, shape and resolution (games_fx_sys.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_fx_sys.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_lcd.h"
#include "domains/games/retroarch_tone.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/fsx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FX_SYS_MAX 64

static char g_folder[24];   /* system of the running game */

static void file_path(char *out, size_t cap) {
    char d[480];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/game-display.tsv", d[0] ? d : "/tmp");
}

/* The look a system starts with: the game boys get their own screens (user decision 2026-12-23);
 * PSP is smoothed (the user, 2026-12-27: jagged): 480 x 272 grows 2.13 times, so square pixels come out uneven, and
 * soft is the faster way as well (docs/psp-performance.md 2.3). */
void games_fx_sys_defaults(void) {
    static const struct { const char *folder; ra_shader_t s; } own[] = {
        {"gb", RA_SHADER_GENTLE}, {"gbc", RA_SHADER_GENTLE}, {"gba", RA_SHADER_GENTLE},
        {"psp", RA_SHADER_SOFT}, {"n64", RA_SHADER_SOFT},   /* 3D: hard pixels look rough */
    };
    ra_fx_cfg_t *fx = ra_fx_cfg();
    fx->shader = RA_SHADER_SHARP;
    fx->aspect = RA_ASPECT_ORIG;
    fx->bezel = 1;
    fx->high = 0;
    fx->tone = !strcmp(g_folder, "gb") || !strcmp(g_folder, "gbc") ? RA_TONE_LIGHT : RA_TONE_OFF;
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); ++i) if (!strcmp(g_folder, own[i].folder)) fx->shader = own[i].s;
    retroarch_mark_fx_dirty();
}

void games_fx_sys_load(const char *folder) {
    ra_fx_cfg_t *fx = ra_fx_cfg();
    snprintf(g_folder, sizeof(g_folder), "%s", folder ? folder : "");
    games_fx_sys_defaults();
    fx->green = !strcmp(g_folder, "gb");
    ra_lcd_reset();
    ra_bezel_system(g_folder);
    char p[512], line[96];
    file_path(p, sizeof(p));
    FILE *fp = g_folder[0] ? fopen(p, "r") : NULL;
    while (fp && fgets(line, sizeof(line), fp)) {
        char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t2) continue;
        *t1 = '\0';
        if (strcmp(line, g_folder) != 0) continue;
        int s = atoi(t1 + 1), a = atoi(t2 + 1);
        if (s >= 0 && s < RA_SHADER_COUNT) fx->shader = (ra_shader_t)s;
        if (a >= 0 && a < RA_ASPECT_COUNT) fx->aspect = (ra_aspect_t)a;
        const char *t3 = strchr(t2 + 1, '\t');   /* lines from before the bezels have no third number */
        if (t3) fx->bezel = atoi(t3 + 1) != 0;
        const char *t4 = t3 ? strchr(t3 + 1, '\t') : NULL;   /* nor older ones a fourth: the sound filter */
        int tone = t4 ? atoi(t4 + 1) : -1;
        if (tone >= 0 && tone < RA_TONE_COUNT) fx->tone = tone;
        const char *t5 = t4 ? strchr(t4 + 1, '\t') : NULL;   /* nor a fifth: the resolution */
        if (t5) fx->high = atoi(t5 + 1) != 0;
    }
    if (fp) fclose(fp);
    retroarch_mark_fx_dirty();
}

void games_fx_sys_save(void) {
    if (!g_folder[0] || dev_snapshot_active()) return;
    char p[512], keep[FX_SYS_MAX][96], line[96];
    int n = 0;
    file_path(p, sizeof(p));
    FILE *fp = fopen(p, "r");
    size_t fl = strlen(g_folder);
    while (fp && n < FX_SYS_MAX - 1 && fgets(line, sizeof(line), fp))   /* the other systems' lines */
        if (strchr(line, '\t') && !(strncmp(line, g_folder, fl) == 0 && line[fl] == '\t'))
            snprintf(keep[n++], sizeof(keep[0]), "%s", line);
    if (fp) fclose(fp);
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    fsx_out_t o;
    FILE *out = fsx_begin(&o, p);
    if (!out) return;
    for (int i = 0; i < n; ++i) fputs(keep[i], out);
    fprintf(out, "%s\t%d\t%d\t%d\t%d\t%d\n", g_folder, (int)fx->shader, (int)fx->aspect, fx->bezel, fx->tone, fx->high);
    fsx_commit(&o, 0);
}
