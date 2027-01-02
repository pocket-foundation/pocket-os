/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/retroarch.h"
#include "domains/games/achv.h"
#include "domains/games/games_archive.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_state.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_audio.h"
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_disk.h"
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_hw.h"
#include "domains/games/games_code.h"
#include "domains/games/retroarch_input.h"
#include "domains/games/retroarch_turbo.h"
#include "domains/games/retroarch_opt.h"
#include "domains/games/retroarch_pace.h"
#include "domains/games/retroarch_paint.h"
#include "domains/games/retroarch_perf.h"
#include "domains/games/retroarch_pix.h"
#include "domains/games/retroarch_even.h"
#include "domains/games/retroarch_plan.h"
#include "domains/games/retroarch_show.h"
#include "domains/games/retroarch_view.h"
#include "domains/games/games_clock.h"
#include "core/vblank.h"
#include "domains/games/cheat_store.h"
#include "domains/media/media_session.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
static struct {
    void *dl;
    int   active, pix_fmt, fx_dirty, last_soft;
    int   own_pace, ran;         /* ra_aud_ahead(); it has run a frame */
    int   slim, gave_up;         /* loading a state of before 1.0.1: GET_AUDIO_VIDEO_ENABLE gets no answer; the core asked to stop: it could not start this game */
    unsigned hw_w, hw_h;         /* a gpu frame not read back yet */
    int   hidden, until, knows, got_pic, stays;       /* running a frame nobody sees; the core sent a picture */
    int   always_draw, repeats;  /* this core repeats frames after a hidden one: let it draw them all */
    ra_plan_t plan; ra_even_t even;
    float aspect;
    double fps;
    void   (*init)(void);
    void   (*deinit)(void);
    void   (*set_env)(lr_env_cb_t);
    void   (*set_vid)(lr_vid_cb_t);
    void   (*set_aud)(lr_aud_cb_t);
    void   (*set_aud_batch)(lr_aud_batch_cb_t);
    void   (*set_in_poll)(lr_in_poll_cb_t);
    void   (*set_in_state)(lr_in_state_cb_t);
    bool   (*load_game)(const struct retro_game_info *);
    void   (*unload_game)(void);
    void   (*run)(void);
    void   (*reset)(void);
    void   (*get_sys_info)(struct retro_system_info *);
    void   (*get_av_info)(struct retro_system_av_info *);
    size_t (*serialize_size)(void);
    bool   (*serialize)(void *, size_t);
    bool   (*unserialize)(const void *, size_t);
    void  *(*get_mem_data)(unsigned);
    size_t (*get_mem_size)(unsigned);
    void   (*cheat_reset)(void);
    void   (*cheat_set)(unsigned, bool, const char *);

    uint32_t          *fb, *fx_fb;
    const uint32_t    *view;       /* the newest picture: fb, or memory of the core (store) */
    unsigned           fb_w, fb_h, fb_cap, rot;
    int                fb_dirty;
    int                on_gpu;     /* the newest frame is kept on the gpu: fb is older (settle) */
    SDL_Texture       *tex;
    unsigned           tex_w, tex_h;

    unsigned long      sram_crc;   /* battery save as last read or written */
    char               base_dir[224], sys_dir[256], save_dir[256], own_dir[320], state_dir[256], rom_stem[160];
} g;

const char *retroarch_files_base(void) {   /* also asked before any game was started (save states app) */
    const char *base = getenv("POCKET_FILES_ROOT");
    if (!base || !base[0] || access(base, W_OK) != 0) mkdir(base = "/tmp/pocketos", 0755);
    return snprintf(g.base_dir, sizeof(g.base_dir), "%.220s", base), g.base_dir;
}
static void init_dirs(const char *rom_path, const char *system) {
    const char *base = retroarch_files_base();
    snprintf(g.sys_dir, sizeof(g.sys_dir), "%.220s/bios", base);
    snprintf(g.save_dir, sizeof(g.save_dir), "%.220s/saves", base);
    snprintf(g.state_dir, sizeof(g.state_dir), "%.220s/states", base);
    mkdir(g.sys_dir, 0755); mkdir(g.save_dir, 0755); mkdir(g.state_dir, 0755);
    /* saves/<system>, as for states: the same file name on two systems is two saves */
    snprintf(g.own_dir, sizeof(g.own_dir), "%.250s/%.60s", g.save_dir, system && system[0] ? system : "other");
    mkdir(g.own_dir, 0755);
    const char *sl = strrchr(rom_path, '/'), *nm = sl ? sl + 1 : rom_path;
    snprintf(g.rom_stem, sizeof(g.rom_stem), "%.159s", nm);
    char *dot = strrchr(g.rom_stem, '.');
    if (dot && dot != g.rom_stem) *dot = '\0';
}

static bool cb_env(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_GET_CAN_DUPE)         { if (data) *(bool *)data = true; return true; }
    { int d = ra_disk_env(cmd, data); if (d >= 0) return d != 0; }   /* multi-disc: retroarch_disk.c */
    { if (games_code_env(cmd, data) || achv_env(cmd, data) || ra_perf_env(cmd, data, g.fps)) return true; int o = ra_opt_env(cmd, data); if (o < 0) o = ra_hw_env(cmd, data); if (o >= 0) return o != 0; }
    if (cmd == RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY) { if (data) *(const char **)data = ra_opt_system_dir(g.sys_dir); return true; }
    if (cmd == RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY)   { if (data) *(const char **)data = g.save_dir; return true; }
    /* FBNeo takes no answer for online play, and its states then lack the pictures of CPS3 games (gone backgrounds). */
    if (cmd == RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE) { if (g.slim) return false; if (data) *(int *)data = g.hidden && !g.always_draw ? 2 : 3; return true; }
    if (cmd == RETRO_ENVIRONMENT_SET_ROTATION && data && *(const unsigned *)data <= 3) { g.rot = *(const unsigned *)data; g.fb_dirty = 1; return true; }
    if (cmd == RETRO_ENVIRONMENT_SET_GEOMETRY && data) {
        float ar = ((const struct retro_game_geometry *)data)->aspect_ratio;
        if (ar > 0.1f) g.aspect = ar;
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO && data) {   /* another picture size or frame rate; the sound rate stays */
        const struct retro_system_av_info *av = (const struct retro_system_av_info *)data;
        if (av->geometry.aspect_ratio > 0.1f) g.aspect = av->geometry.aspect_ratio;
        if (av->timing.fps > 10.0) g.fps = av->timing.fps;
        ra_hw_resize(av->geometry.max_width, av->geometry.max_height);
        return true;
    }
    if (cmd == RETRO_ENVIRONMENT_SHUTDOWN) { g.gave_up = 1; return true; }
    if (cmd == RA_ENVIRONMENT_UNTIL_SHOWN) { if (data) *(int *)data = g.until; g.knows = 1; return data && ra_fx_cfg()->ff_mult > 1; }
    if (cmd == RA_ENVIRONMENT_PICTURE_STAYS) { g.stays = 1; return true; } if (cmd == RA_ENVIRONMENT_PICTURE_GOES) { ra_paint_wait(); return true; }
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT && data && *(const unsigned *)data <= 2) { g.pix_fmt = *(const int *)data; return true; }
    return false;
}

static void store(const void *data, unsigned w, unsigned h, size_t pitch, int fmt);
static void cb_video(const void *data, unsigned w, unsigned h, size_t pitch) {
    int fmt = g.pix_fmt;
    if (data == RETRO_HW_FRAME_BUFFER_VALID) {   /* on the gpu: read back only when somebody sees it */
        g.hw_w = w; g.hw_h = h;
        if (g.hidden) { g.got_pic = 1; return; }
    } else if (!data && !g.hidden && g.hw_w) { w = g.hw_w; h = g.hw_h; }   /* a repeat of a hidden one */
    if (g.hw_w && !g.hidden && ra_show_on()) {   /* the gpu puts it on the screen */
        ra_hw_keep(w, h);
        g.fb_w = w; g.fb_h = h; g.fb_dirty = g.on_gpu = g.got_pic = 1; g.hw_w = 0;
        return;
    }
    if (g.hw_w && !g.hidden) { data = ra_hw_read(w, h); pitch = (size_t)w * 4; fmt = RETRO_PIXEL_FORMAT_XRGB8888; g.hw_w = 0; }
    if (!data || w == 0 || h == 0) return;
    g.got_pic = 1;   /* a hidden frame too: this core draws anyway, and the shown one may repeat it */
    store(data, w, h, pitch, fmt);
    g.fb_dirty = 1;
}

/* A core picture into g.fb, or left where it is when the core says that it stays there (1.6 ms for 512 x 768). */
static void store(const void *data, unsigned w, unsigned h, size_t pitch, int fmt) {
    unsigned need = w * h;
    if (need > g.fb_cap) {
        ra_paint_wait(); uint32_t *nb = realloc(g.fb, (size_t)need * sizeof(uint32_t));
        if (nb) g.fb = nb;   /* each kept at once: the old block is gone even if the other one fails */
        uint32_t *nf = realloc(g.fx_fb, (size_t)need * sizeof(uint32_t));
        if (nf) g.fx_fb = nf;
        if (!nb || !nf) return;
        g.fb_cap = need;
    }
    unsigned rot = g.rot, dw = (rot & 1) ? h : w, dh = (rot & 1) ? w : h;
    g.view = g.stays && !rot && fmt == RETRO_PIXEL_FORMAT_XRGB8888 && pitch == (size_t)w * 4 ? data : g.fb;
    if (g.view == g.fb) ra_paint_wait(), ra_pix_frame(g.fb, data, w, h, pitch, fmt, rot);
    g.stays = 0;
    g.fb_w = dw; g.fb_h = dh; g.on_gpu = 0;
}

/* Somebody wants the pixels of a frame that only the gpu has. */
static void settle(void) {
    ra_hw_pic_t p;
    if (!g.on_gpu) return;
    const uint32_t *px = ra_hw_kept(&p) ? ra_hw_read_kept() : NULL;
    g.on_gpu = 0;
    if (px) store(px, p.w, p.h, (size_t)p.w * 4, RETRO_PIXEL_FORMAT_XRGB8888);
}

static void sram_io(int save) {
    if (save && getenv("POCKETOS_SNAPSHOT")) return;   /* snapshot runs never write saves */
    if (!g.get_mem_data || !g.get_mem_size) return;
    size_t n = g.get_mem_size(RETRO_MEMORY_SAVE_RAM);
    void *ptr = g.get_mem_data(RETRO_MEMORY_SAVE_RAM);
    if (!ptr || n == 0) return;
    char p[512]; snprintf(p, sizeof(p), "%.319s/%.159s.srm", g.own_dir, g.rom_stem);
    if (save) {   /* only when the game changed it; never leaves half a save behind */
        unsigned long c = crc32(0L, ptr, (uInt)n);
        if (c == g.sram_crc && access(p, F_OK) == 0) return;
        if (games_write_atomic(p, NULL, 0, ptr, n) == 0) g.sram_crc = c;
        else fprintf(stderr, "[games] could not write %s\n", p);
        return;
    }
    FILE *fp = fopen(p, "rb");
    if (!fp) {   /* not saved here yet: the old flat file, which is never changed */
        snprintf(p, sizeof(p), "%.250s/%.159s.srm", g.save_dir, g.rom_stem);
        fp = fopen(p, "rb");
    }
    if (fp) { size_t r = fread(ptr, 1, n, fp); (void)r; fclose(fp); }
    g.sram_crc = crc32(0L, ptr, (uInt)n);
}
void retroarch_save_sram(void) { if (g.active) sram_io(1); }
retroarch_status_t retroarch_status(const char *core_so) {
    char core[512]; return ra_core_find(core_so, core, sizeof(core)) ? RA_READY : RA_NO_CORE;
}

/* The core goes without having played. */
static int fail(const char *why, char *err, size_t cap) {
    if (g.deinit) g.deinit();
    ra_hw_end(); ra_opt_begin(NULL);
    dlclose(g.dl); memset(&g, 0, sizeof(g));
    if (why && err) snprintf(err, cap, "%s", why);
    return -1;
}

static int start(const char *core_so, const char *con_tag, const char *system, const char *rom_path, char *err_out, size_t err_cap) {
    char core[512];
    if (!ra_core_find(core_so, core, sizeof(core))) { if (err_out) snprintf(err_out, err_cap, "Missing core: %s", core_so ? core_so : "libretro"); return -1; }
    const int nogame = rom_path && !rom_path[0];   /* "": a core that runs without content (PortMaster ports) */
    if (!rom_path || (!nogame && access(rom_path, R_OK) != 0)) { if (err_out) snprintf(err_out, err_cap, "Rom file not readable"); return -1; }
    if (media_session_video_active() && media_session_now_playing()) media_video_toggle();
    init_dirs(nogame ? core : rom_path, system);

    g.dl = dlopen(core, RTLD_LAZY);
    if (!g.dl) { if (err_out) snprintf(err_out, err_cap, "Failed to load core"); return -1; }
    #define LOAD(f, s) *(void **)(&g.f) = dlsym(g.dl, s)
    LOAD(init, "retro_init"); LOAD(deinit, "retro_deinit");
    LOAD(set_env, "retro_set_environment"); LOAD(set_vid, "retro_set_video_refresh");
    LOAD(set_aud, "retro_set_audio_sample"); LOAD(set_aud_batch, "retro_set_audio_sample_batch");
    LOAD(set_in_poll, "retro_set_input_poll"); LOAD(set_in_state, "retro_set_input_state");
    LOAD(load_game, "retro_load_game"); LOAD(unload_game, "retro_unload_game");
    LOAD(run, "retro_run"); LOAD(reset, "retro_reset");
    LOAD(get_sys_info, "retro_get_system_info"); LOAD(get_av_info, "retro_get_system_av_info");
    LOAD(serialize_size, "retro_serialize_size"); LOAD(serialize, "retro_serialize");
    LOAD(unserialize, "retro_unserialize"); LOAD(get_mem_data, "retro_get_memory_data");
    LOAD(get_mem_size, "retro_get_memory_size"); LOAD(cheat_reset, "retro_cheat_reset");
    LOAD(cheat_set, "retro_cheat_set");
    if (core_so && !strncmp(core_so, "flycast", 7)) g.own_pace = 1;
    #undef LOAD
    if (!g.init || !g.set_env || !g.load_game || !g.run) { dlclose(g.dl); memset(&g, 0, sizeof(g)); if (err_out) snprintf(err_out, err_cap, "Invalid libretro core"); return -1; }
    g.pix_fmt = RETRO_PIXEL_FORMAT_0RGB1555; ra_disk_reset(); ra_opt_begin(core_so); games_code_begin(system);
    g.set_env(cb_env); g.set_vid(cb_video); g.set_aud(ra_aud_sample); g.set_aud_batch(ra_aud_batch);
    ra_in_begin(system); g.set_in_poll(ra_in_poll); g.set_in_state(ra_in_state); g.init();
    ra_disk_begin(g.own_dir, g.save_dir, g.rom_stem);   /* the last disc, before load_game */

    struct retro_system_info si = {0}; if (g.get_sys_info) g.get_sys_info(&si);
    char xpath[512];
    int ex = nogame ? 0 : games_archive_prepare(rom_path, core_so, si.valid_extensions, xpath, sizeof(xpath), err_out, err_out ? err_cap : 0);
    if (ex < 0) return fail(NULL, NULL, 0);
    const char *load_path = ex ? xpath : rom_path;
    struct retro_game_info gi = {.path = load_path};
    void *rom_buf = (si.need_fullpath || nogame) ? NULL : games_archive_read(load_path, &gi.size);
    gi.data = rom_buf; games_code_file(load_path);
    bool ok = g.load_game(nogame ? NULL : &gi);
    if (ok && !nogame && achv_wanted(system)) achv_begin(&(achv_game_t){system, rom_path, load_path, rom_buf, gi.size, si.library_name, si.library_version, g.get_mem_data, g.get_mem_size});
    else free(rom_buf);
    if (ex && (!ok || !si.need_fullpath)) games_archive_cleanup();   /* data already in memory */
    if (!ok) return fail("Core failed to load rom", err_out, err_cap);
    struct retro_system_av_info av = {0}; if (g.get_av_info) g.get_av_info(&av);
    if (ra_hw_begin(av.geometry.max_width, av.geometry.max_height) != 0) {
        if (g.unload_game) g.unload_game();
        return fail("The graphics chip is not available", err_out, err_cap);
    }
    sram_io(0); ra_in_plug(g.dl, core_so);
    cheat_store_begin(g.base_dir, con_tag, g.rom_stem, load_path, g.cheat_reset && g.cheat_set);   /* reads only <stem>.state */

    g.fps = av.timing.fps > 10.0 ? av.timing.fps : 60.0;
    g.aspect = av.geometry.aspect_ratio > 0.1f ? av.geometry.aspect_ratio
             : (av.geometry.base_height > 0 ? (float)av.geometry.base_width / (float)av.geometry.base_height : 4.0f / 3.0f);
    ra_aud_open(av.timing.sample_rate > 8000.0 ? (int)av.timing.sample_rate : 44100, ra_hw_on());
    ra_pace_reset(); g.active = 1; g.fx_dirty = 1;
    retroarch_apply_cheats();   /* the ones on from last time: does nothing before the game is active */
    return 0;
}
int retroarch_start(const char *core_so, const char *con_tag, const char *system, const char *rom_path, char *err_out, size_t err_cap) {
    retroarch_stop();
    games_clock_play(1);   /* loading is heavy for every core */
    int rc = start(core_so, con_tag, system, rom_path, err_out, err_cap);
    if (rc != 0 || !ra_hw_on()) games_clock_release(0);
    return rc;
}

void retroarch_stop(void) {
    achv_end();
    if (!g.active && !g.dl) return;
    ra_paint_wait();   /* helpers may still read the picture */
    if (g.active) { sram_io(1); ra_hw_context_gone(); if (g.unload_game) g.unload_game(); if (g.deinit) g.deinit(); }
    ra_hw_end(); ra_opt_begin(NULL); ra_duo_end();
    ra_aud_close();   /* device + bluetooth sink back to music */
    ra_pace_reset();   /* lets go of the vblank */
    games_clock_release(0); ra_perf_pause();
    if (g.tex) { SDL_DestroyTexture(g.tex); g.tex = NULL; }
    free(g.fb); free(g.fx_fb); ra_view_free(); ra_bezel_free();
    if (g.dl) dlclose(g.dl);
    cheat_store_end(); games_archive_cleanup(); ra_disk_reset();   /* writes the cheat state if it changed */
    memset(&g, 0, sizeof(g));
}

void retroarch_reset(void) { if (g.active && g.reset) { g.reset(); achv_reset(); } }
static float display_aspect(void) {
    return g.aspect > 0.1f ? g.aspect : (g.fb_h ? (float)g.fb_w / (float)g.fb_h : 4.0f / 3.0f);
}
int  retroarch_active(void) { return g.active; } int retroarch_gave_up(void) { return g.active && g.gave_up; }
const uint32_t *retroarch_frame(unsigned *w, unsigned *h, float *ar, int *dirty) { settle(); *w = g.fb_w; *h = g.fb_h; *ar = display_aspect(); *dirty = g.fb_dirty; g.fb_dirty = 0; g.fx_dirty = 1; return (g.active && g.view && g.fb_w && g.fb_h) ? g.view : NULL; }
void retroarch_mark_fx_dirty(void) { g.fx_dirty = 1; ra_opt_touch(); }   /* a look may ask for a core option */

static double period_us(void) { double hz = vblank_hz(); return 1e6 / (hz > 0 ? hz : 60.0); }
static void run_one(void) {
    int had = g.got_pic; Uint64 t = vblank_now_us();
    g.ran = 1; g.got_pic = 0; ra_turbo_tick(); g.run();
    /* A picture of the cpu is also copied to the panel in its turn. */
    ra_even_ran(&g.even, g.got_pic, (double)(vblank_now_us() - t) + (g.got_pic && !ra_hw_on() ? g.plan.draw_us : 0), period_us());
    g.got_pic |= had; achv_frame(); ra_aud_frame_end();
}
/* Before the shown one. A 30 fps game may repeat its picture in that one, the new one hidden: such a core draws every frame. */
static void run_hidden(int n) {
    g.hidden = 1;
    for (g.until = n; g.until > 0; --g.until) { Uint64 t = vblank_now_us(); run_one(); ra_plan_hid(&g.plan, n, g.until, (double)(vblank_now_us() - t)); }
    g.hidden = 0;
}

void retroarch_tick(int paused) {   /* vsync or wall-clock pacing: retroarch_pace.h; how many: retroarch_plan.h */
    double skew = 1.0;
    int due = ra_pace_frames(g.active ? g.fps : 0, paused, &skew);
    if (paused || !g.active) { games_clock_release(1); ra_perf_pause(); ra_in_stopped(); }
    if (!g.active || due <= 0 || !g.run) return;
    if (g.own_pace && ra_aud_ahead(g.fps)) return;
    int ff = ra_fx_cfg()->ff_mult, beat = 0; if (ff < 1) ff = 1; else if (ff > FF_MAX) ff = FF_MAX;
    if (ff > 1 || g.own_pace) ra_even_reset(&g.even);
    else if (!ra_duo_busy() && (beat = ra_even_turn(&g.even, due)) < 0) return;
    vblank_beat(ra_duo_busy() ? 0 : ra_even_stay(&g.even)); ra_aud_skew(skew);
    games_clock_play(ra_hw_on());
    SDL_PumpEvents();   /* input as late as possible: the core polls it in its frame */
    double period = period_us();
    /* A gpu core works as hard for a hidden frame: catching up would cost pictures, unless it is an empty one (never right after two pictures in a row). */
    int n = beat ? 0 : ff == 1 && ra_hw_on() ? g.even.gap != 1 && ra_plan_pair(&g.plan, due, period) : ra_plan_hidden(&g.plan, due, ff, period, ra_aud_low());
    Uint64 t0 = vblank_now_us();
    g.got_pic = 0; run_hidden(n);
    int drew_hidden = g.got_pic;
    Uint64 t1 = vblank_now_us();
    g.got_pic = 0; run_one();
    while (n + 1 < beat) { run_one(); ++n; }
    Uint64 t2 = vblank_now_us();
    if (n && !beat && !g.knows && !g.got_pic && !drew_hidden && ++g.repeats >= 2) g.always_draw = 1;
    ra_plan_cost(&g.plan, n, (double)(t1 - t0), (double)(t2 - t1), ra_hw_on());
    ra_plan_load(&g.plan, (double)(t2 - t0) / (n + 1), g.got_pic, period); if (g.plan.heavy) ra_aud_slow(); ra_perf_core(n + 1, t2 - t0);
    ra_perf_shown(beat ? 0 : n, ff > 1, g.fps);   /* on the beat: no picture is lost */
    if (ff == 1) games_clock_turn(((double)(t2 - t0) + g.plan.draw_us) / period, due > 1);
    else games_clock_turn(1.0, 3);   /* fast forward uses all the clock there is, at once: the plan learns from its first turns */
}
void retroarch_draw_cost(Uint64 us, Uint64 busy_us) { ra_perf_draw(us); ra_plan_draw(&g.plan, (double)us); g.plan.busy_us = (double)busy_us; g.plan.queued = busy_us != us; }
int  retroarch_heavy(void) { return g.active && (g.plan.heavy || g.plan.span > 1) && !ra_hw_on(); }   /* or fast forward that has no time left */

void retroarch_render(SDL_Renderer *r, int x, int y, int w, int h) {
    settle();
    if (!g.active || !g.view || !g.fx_fb || g.fb_w == 0 || g.fb_h == 0) return;
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    if (ra_view_wanted() && ra_view_render(r, (SDL_Rect){x, y, w, h}, g.fb_dirty || g.fx_dirty)) { g.fb_dirty = g.fx_dirty = 0; return; }
    int soft = (fx->shader == RA_SHADER_SOFT);
    if (!g.tex || g.tex_w != g.fb_w || g.tex_h != g.fb_h || g.last_soft != soft) {
        if (g.tex) SDL_DestroyTexture(g.tex);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, soft ? "1" : "0");
        g.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, (int)g.fb_w, (int)g.fb_h);
        g.tex_w = g.fb_w; g.tex_h = g.fb_h; g.last_soft = soft; g.fx_dirty = 1;
    }
    if (!g.tex) return;
    if (g.fb_dirty || g.fx_dirty) {
        ra_fx_apply_pixels(g.view, g.fx_fb, g.fb_w, g.fb_h, fx->shader);
        SDL_UpdateTexture(g.tex, NULL, g.fx_fb, (int)(g.fb_w * sizeof(uint32_t)));
        g.fb_dirty = 0; g.fx_dirty = 0;
    }
    SDL_Rect dst = ra_fx_calc_dst(x, y, w, h, g.fb_w, g.fb_h, display_aspect(), fx->aspect);
    SDL_RenderCopy(r, g.tex, NULL, &dst);
}

/* Gpu cores: no rewind (states of tens of MB, and asking the size alone holds PPSSPP still). */
size_t retroarch_state_size(void) { return (g.active && g.serialize_size && !ra_hw_on()) ? g.serialize_size() : 0; }
int retroarch_has_states(void) { return g.active && g.serialize && g.serialize_size && g.serialize_size() > 0; }
int retroarch_serialize_to(void *buf, size_t n) { return (g.active && g.serialize && g.serialize(buf, n)) ? 0 : -1; }

void *retroarch_serialize_alloc(size_t *n) {
    *n = 0;
    if (!g.active || !g.serialize_size || !g.serialize) return NULL;
    size_t sz = g.serialize_size(); void *buf = sz ? malloc(sz) : NULL;
    if (buf && !g.serialize(buf, sz)) { free(buf); buf = NULL; } else if (buf) *n = sz;
    return buf;
}
int retroarch_unserialize(const void *buf, size_t n) {
    if (!g.active || !g.unserialize || !buf || !n) return -1;
    /* Up to 1.0.0 FBNeo states were saved in the other layout: the size tells (a mix-up crashes the core). */
    if (!ra_hw_on() && g.serialize_size && g.serialize_size() != n) { g.slim = 1; g.slim = g.serialize_size() == n; }
    int early = g.ran ? 0 : 30, ok;   /* N64 takes no state before its first frames */
    while ((ok = g.unserialize(buf, n) ? 0 : -1) != 0 && early-- > 0) run_hidden(1);
    if (g.slim) { g.slim = 0; g.serialize_size(); } g.fx_dirty = 1;   /* asking again ends its online play */
    return ok;
}
int retroarch_gpu_frame(unsigned *w, unsigned *h, float *ar, int *dirty) { *w = g.fb_w; *h = g.fb_h; *ar = display_aspect(); *dirty = g.fb_dirty; g.fb_dirty = 0; g.fx_dirty = 1; return g.active && g.on_gpu; }
int retroarch_gpu_ok(void) { return g.active && !(g.rot & 3) && ra_show_can(); }
const uint32_t *retroarch_peek_frame(unsigned *w, unsigned *h, float *ar) { settle(); *w = g.fb_w; *h = g.fb_h; *ar = display_aspect(); return (g.active && g.view && g.fb_w && g.fb_h) ? g.view : NULL; }
const char *retroarch_rom_stem(void) { return g.rom_stem; }

void retroarch_apply_cheats(void) { if (g.active && g.cheat_reset && g.cheat_set) { g.cheat_reset(); cheat_store_give(g.cheat_set); } }
