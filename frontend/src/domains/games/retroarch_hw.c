/* SPDX-License-Identifier: AGPL-3.0-only */
/* Off-screen OpenGL ES for libretro cores (retroarch_hw.h). */
#include "domains/games/retroarch_hw.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_show.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The few EGL / GLES names used here (no headers for them in the toolchain). */
typedef void *egl_t;
enum { EGL_NONE_ = 0x3038, EGL_ES_API = 0x30A0, GL_FBO = 0x8D40, GL_READ_FBO = 0x8CA8, GL_RBO = 0x8D41, GL_TEX2D = 0x0DE1,
       GL_RGBA_ = 0x1908, GL_BGRA_ = 0x80E1, GL_UBYTE = 0x1401, GL_PACK_BUF = 0x88EB, PICS = 2, INTO = 4 };

static struct {
    void *egl, *gles;
    egl_t dpy, cfg;
    egl_t (*GetDisplay)(egl_t);
    unsigned (*Initialize)(egl_t, int *, int *);
    unsigned (*BindAPI)(unsigned);
    unsigned (*ChooseConfig)(egl_t, const int *, egl_t *, int, int *);
    egl_t (*CreateContext)(egl_t, egl_t, egl_t, const int *);
    egl_t (*CreatePbufferSurface)(egl_t, egl_t, const int *);
    unsigned (*MakeCurrent)(egl_t, egl_t, egl_t, egl_t);
    unsigned (*DestroyContext)(egl_t, egl_t);
    unsigned (*DestroySurface)(egl_t, egl_t);
    void *(*GetProcAddress)(const char *);
    const char *(*GetString)(unsigned);
    void (*GenFramebuffers)(int, unsigned *);
    void (*BindFramebuffer)(unsigned, unsigned);
    void (*DeleteFramebuffers)(int, const unsigned *);
    void (*FramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    void (*FramebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned);
    unsigned (*CheckFramebufferStatus)(unsigned);
    void (*GenRenderbuffers)(int, unsigned *);
    void (*BindRenderbuffer)(unsigned, unsigned);
    void (*DeleteRenderbuffers)(int, const unsigned *);
    void (*RenderbufferStorage)(unsigned, unsigned, int, int);
    void (*GenTextures)(int, unsigned *);
    void (*BindTexture)(unsigned, unsigned);
    void (*DeleteTextures)(int, const unsigned *);
    void (*TexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
    void (*TexParameteri)(unsigned, unsigned, int);
    void (*ClearColor)(float, float, float, float);
    void (*Clear)(unsigned);
    void (*PixelStorei)(unsigned, int);
    void (*BindBuffer)(unsigned, unsigned);
    void (*ReadPixels)(int, int, int, int, unsigned, unsigned, void *);
    void (*Flush)(void);
    void *(*FenceSync)(unsigned, unsigned);
    unsigned (*ClientWaitSync)(void *, unsigned, uint64_t);
    void (*WaitSync)(void *, unsigned, uint64_t);
    void (*DeleteSync)(void *);
    void (*GetIntegerv)(unsigned, int *);
} gl;

static struct {
    int wanted, up;
    struct retro_hw_render_callback cb;
    egl_t ctx, surf;
    unsigned fbo[PICS], tex[PICS], rbo, w, h, fmt;
    int cur;   /* the picture the core draws now */
    unsigned kept, kept_w, kept_h;   /* the texture kept for the screen, this large */
    struct { unsigned tex, fbo; } in[INTO], *into;   /* textures of others the core can draw into; the one of now */
} H;

/* The reader: a thread with its own context that waits for the GPU and copies a finished picture out,
 * so that neither the wait nor the copy holds up the core. During play it draws the picture on the
 * screen instead (ra_hw_job): a pass costs the driver a millisecond, which the core's thread has not. */
static struct {
    pthread_t th;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    egl_t ctx, surf;
    int up, quit;
    int job, jobs;       /* 1 = `pic` is being read; how many since the last start */
    int pic;
    unsigned tex;
    void (*fn)(void *), *arg;   /* the job is this instead */
    void *fence;
    unsigned w, h, fbo;
    uint32_t *raw, *out[PICS];
    size_t cap;
} R = {.lock = PTHREAD_MUTEX_INITIALIZER, .cond = PTHREAD_COND_INITIALIZER};

static void *sym(void *lib, const char *name, int *miss) {
    void *p = dlsym(lib, name);
    if (!p) { fprintf(stderr, "[games] gpu: %s is missing\n", name); *miss = 1; }
    return p;
}

static int libs(void) {
    if (gl.dpy) return 0;
    if (!gl.egl) gl.egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!gl.gles) gl.gles = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!gl.egl || !gl.gles) return -1;
    int miss = 0;
    #define E(f) *(void **)(&gl.f) = sym(gl.egl, "egl" #f, &miss)
    #define G(f) *(void **)(&gl.f) = sym(gl.gles, "gl" #f, &miss)
    E(GetDisplay); E(Initialize); E(BindAPI); E(ChooseConfig); E(CreateContext); E(CreatePbufferSurface); E(MakeCurrent);
    E(DestroyContext); E(DestroySurface); E(GetProcAddress);
    G(GetString); G(GenFramebuffers); G(BindFramebuffer); G(DeleteFramebuffers); G(FramebufferTexture2D); G(FramebufferRenderbuffer);
    G(CheckFramebufferStatus); G(GenRenderbuffers); G(BindRenderbuffer); G(DeleteRenderbuffers); G(RenderbufferStorage);
    G(GenTextures); G(BindTexture); G(DeleteTextures); G(TexImage2D); G(TexParameteri); G(ClearColor); G(Clear);
    G(PixelStorei); G(BindBuffer); G(ReadPixels);
    G(Flush); G(FenceSync); G(ClientWaitSync); G(WaitSync); G(DeleteSync); G(GetIntegerv);
    #undef E
    #undef G
    if (miss) return -1;
    egl_t d = gl.GetDisplay(NULL);
    static const int want[] = {0x3033, 1 /* pbuffer */, 0x3040, 4 /* es2 */, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, EGL_NONE_};
    int n = 0;
    if (!d || !gl.Initialize(d, NULL, NULL) || !gl.BindAPI(EGL_ES_API) || !gl.ChooseConfig(d, want, &gl.cfg, 1, &n) || n < 1) return -1;
    gl.dpy = d;
    return 0;
}

static int context(void) {
    static const int es[] = {0x3098, 3, EGL_NONE_}, one[] = {0x3057, 16, 0x3056, 16, EGL_NONE_};
    if (H.ctx) return 0;
    if (libs() != 0) return -1;
    H.ctx = gl.CreateContext(gl.dpy, gl.cfg, NULL, es);
    H.surf = gl.CreatePbufferSurface(gl.dpy, gl.cfg, one);
    if (H.ctx && H.surf && gl.MakeCurrent(gl.dpy, H.surf, H.surf, H.ctx)) {
        const char *ext = gl.GetString(0x1F03), *who = gl.GetString(0x1F01);
        H.fmt = ext && strstr(ext, "GL_EXT_read_format_bgra") ? GL_BGRA_ : GL_RGBA_;
        fprintf(stderr, "[games] gpu: %s\n", who ? who : "?");
        return 0;
    }
    ra_hw_end();
    return -1;
}

static void read_picture(void) {
    unsigned w = R.w, h = R.h;
    size_t n = (size_t)w * h;
    if (n > R.cap) {
        free(R.raw); free(R.out[0]); free(R.out[1]);
        R.raw = malloc(n * 4); R.out[0] = calloc(n, 4); R.out[1] = calloc(n, 4);
        R.cap = R.raw && R.out[0] && R.out[1] ? n : 0;
    }
    gl.ClientWaitSync(R.fence, 0, 1000000000ull);
    gl.DeleteSync(R.fence);
    if (!R.cap) return;
    if (!R.fbo) gl.GenFramebuffers(1, &R.fbo);
    gl.BindFramebuffer(GL_FBO, R.fbo);
    gl.FramebufferTexture2D(GL_FBO, 0x8CE0, GL_TEX2D, R.tex, 0);
    gl.ReadPixels(0, 0, (int)w, (int)h, H.fmt, GL_UBYTE, R.raw);
    gl.FramebufferTexture2D(GL_FBO, 0x8CE0, GL_TEX2D, 0, 0);
    for (unsigned y = 0; y < h; ++y) {   /* gl counts rows from the bottom */
        const uint32_t *s = R.raw + (size_t)(H.cb.bottom_left_origin ? h - 1 - y : y) * w;
        uint32_t *d = R.out[R.pic] + (size_t)y * w;
        if (H.fmt == GL_BGRA_) { memcpy(d, s, (size_t)w * 4); continue; }
        for (unsigned x = 0; x < w; ++x) d[x] = 0xFF000000u | (s[x] & 0xFFu) << 16 | (s[x] & 0xFF00u) | (s[x] >> 16 & 0xFFu);
    }
}

static void *reader(void *arg) {
    (void)arg;
    int ok = gl.BindAPI(EGL_ES_API) && gl.MakeCurrent(gl.dpy, R.surf, R.surf, R.ctx);
    pthread_mutex_lock(&R.lock);
    R.up = ok ? 1 : -1;
    pthread_cond_broadcast(&R.cond);
    while (ok) {
        while (!R.job && !R.quit) pthread_cond_wait(&R.cond, &R.lock);
        if (!R.job) break;
        pthread_mutex_unlock(&R.lock);
        if (R.fn) { gl.WaitSync(R.fence, 0, ~0ull); gl.DeleteSync(R.fence); R.fn(R.arg); }
        else read_picture();
        pthread_mutex_lock(&R.lock);
        R.job = 0;
        pthread_cond_broadcast(&R.cond);
    }
    pthread_mutex_unlock(&R.lock);
    if (R.fbo) gl.DeleteFramebuffers(1, &R.fbo);
    R.fbo = 0;
    gl.MakeCurrent(gl.dpy, NULL, NULL, NULL);
    return NULL;
}

static void reader_idle(void) {   /* the picture in its hands is done */
    pthread_mutex_lock(&R.lock);
    while (R.job) pthread_cond_wait(&R.cond, &R.lock);
    pthread_mutex_unlock(&R.lock);
}

static void reader_stop(void) {
    if (R.up) {
        pthread_mutex_lock(&R.lock);
        R.quit = 1;
        pthread_cond_broadcast(&R.cond);
        pthread_mutex_unlock(&R.lock);
        pthread_join(R.th, NULL);
    }
    if (R.ctx) gl.DestroyContext(gl.dpy, R.ctx);
    if (R.surf) gl.DestroySurface(gl.dpy, R.surf);
    free(R.raw); free(R.out[0]); free(R.out[1]);
    R.ctx = R.surf = NULL; R.raw = R.out[0] = R.out[1] = NULL;
    R.cap = 0; R.up = R.quit = R.job = R.jobs = 0;
}

static int reader_start(void) {
    static const int es[] = {0x3098, 3, EGL_NONE_}, one[] = {0x3057, 16, 0x3056, 16, EGL_NONE_};
    R.ctx = gl.CreateContext(gl.dpy, gl.cfg, H.ctx, es);
    R.surf = gl.CreatePbufferSurface(gl.dpy, gl.cfg, one);
    if (R.ctx && R.surf && pthread_create(&R.th, NULL, reader, NULL) == 0) {
        pthread_mutex_lock(&R.lock);
        while (!R.up) pthread_cond_wait(&R.cond, &R.lock);
        pthread_mutex_unlock(&R.lock);
        if (R.up > 0) return 0;
    }
    reader_stop();
    return -1;
}

static uintptr_t cur_fbo(void) { return H.into ? H.into->fbo : H.fbo[H.cur]; }

static int complete(unsigned fbo, unsigned tex) {
    gl.BindFramebuffer(GL_FBO, fbo);
    gl.FramebufferTexture2D(GL_FBO, 0x8CE0, GL_TEX2D, tex, 0);
    gl.FramebufferRenderbuffer(GL_FBO, 0x8D00, GL_RBO, H.rbo);
    gl.FramebufferRenderbuffer(GL_FBO, 0x8D20, GL_RBO, H.rbo);
    return gl.CheckFramebufferStatus(GL_FBO) == 0x8CD5;
}

void ra_hw_size(int *w, int *h) { *w = (int)H.w; *h = (int)H.h; }
int ra_hw_top_down(void) { return !H.cb.bottom_left_origin; }
int ra_hw_into(unsigned tex) {
    H.into = NULL;
    if (!tex) return 0;
    int k = 0, was = 0;
    while (k < INTO && H.in[k].tex && H.in[k].tex != tex) ++k;
    if (!H.up || k == INTO) return -1;
    if (!H.in[k].tex) {
        gl.GetIntegerv(0x8CA6, &was);
        gl.GenFramebuffers(1, &H.in[k].fbo);
        int ok = complete(H.in[k].fbo, tex);
        gl.BindFramebuffer(GL_FBO, (unsigned)was);
        if (!ok) { gl.DeleteFramebuffers(1, &H.in[k].fbo); return -1; }
        H.in[k].tex = tex;
    }
    H.into = &H.in[k];
    return 0;
}

void *ra_hw_proc(const char *name) {
    void *p = gl.GetProcAddress ? gl.GetProcAddress(name) : NULL;
    if (!p && gl.gles) p = dlsym(gl.gles, name);
    return p || !gl.egl ? p : dlsym(gl.egl, name);
}
static lr_proc_t proc(const char *name) {
    union { void *p; lr_proc_t f; } u = {.p = ra_hw_proc(name)};
    return u.f;
}

int ra_hw_env(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER) return 0;   /* the core picks */
    if (cmd != RETRO_ENVIRONMENT_SET_HW_RENDER) return -1;
    struct retro_hw_render_callback *cb = data;
    if (!cb || (cb->context_type != RETRO_HW_CONTEXT_OPENGLES2 && cb->context_type != RETRO_HW_CONTEXT_OPENGLES3 &&
                cb->context_type != RETRO_HW_CONTEXT_OPENGLES_VERSION)) return 0;
    if (context() != 0) { fprintf(stderr, "[games] gpu: no OpenGL ES here\n"); return 0; }
    cb->get_current_framebuffer = cur_fbo;
    cb->get_proc_address = proc;
    H.cb = *cb;
    H.wanted = 1;
    return 1;
}

static void picture_free(void) {
    reader_idle();
    R.jobs = 0;
    ra_show_forget();
    for (int k = 0; k < INTO; ++k) if (H.in[k].tex) gl.DeleteFramebuffers(1, &H.in[k].fbo);
    memset(H.in, 0, sizeof(H.in)); H.into = NULL;
    if (H.fbo[0]) gl.DeleteFramebuffers(PICS, H.fbo);
    if (H.tex[0]) gl.DeleteTextures(PICS, H.tex);
    if (H.rbo) gl.DeleteRenderbuffers(1, &H.rbo);
    memset(H.fbo, 0, sizeof(H.fbo)); memset(H.tex, 0, sizeof(H.tex));
    H.rbo = H.w = H.h = 0;
    H.cur = 0; H.kept_w = 0;
}

static int picture(unsigned w, unsigned h) {
    if (w < 1 || h < 1 || w > 4096 || h > 4096) return -1;
    picture_free();
    gl.GenRenderbuffers(1, &H.rbo);
    gl.BindRenderbuffer(GL_RBO, H.rbo);
    gl.RenderbufferStorage(GL_RBO, 0x88F0, (int)w, (int)h);   /* depth 24, stencil 8 */
    gl.BindRenderbuffer(GL_RBO, 0);
    gl.GenTextures(PICS, H.tex);
    gl.GenFramebuffers(PICS, H.fbo);
    for (int k = PICS - 1; k >= 0; --k) {   /* 0 last: it stays bound */
        gl.BindTexture(GL_TEX2D, H.tex[k]);
        gl.TexImage2D(GL_TEX2D, 0, GL_RGBA_, (int)w, (int)h, 0, GL_RGBA_, GL_UBYTE, NULL);
        gl.TexParameteri(GL_TEX2D, 0x2801, 0x2601);   /* linear, no mipmaps */
        gl.BindTexture(GL_TEX2D, 0);
        if (!complete(H.fbo[k], H.tex[k])) { fprintf(stderr, "[games] gpu: no %u x %u picture\n", w, h); return -1; }
        gl.ClearColor(0, 0, 0, 1);
        gl.Clear(0x4000);
    }
    H.w = w; H.h = h;
    return 0;
}

int ra_hw_begin(unsigned max_w, unsigned max_h) {
    if (!H.wanted) return 0;
    if (picture(max_w, max_h) != 0 || reader_start() != 0) return -1;
    H.up = 1;
    if (H.cb.context_reset) H.cb.context_reset();
    return 0;
}

void ra_hw_resize(unsigned max_w, unsigned max_h) {
    if (H.up && (max_w != H.w || max_h != H.h)) picture(max_w, max_h);
}
int ra_hw_on(void) { return H.up; }

/* Hand a picture to the reader. */
static void read_start(int pic, unsigned tex, unsigned w, unsigned h) {
    void *fence = gl.FenceSync(0x9117, 0);
    gl.Flush();
    pthread_mutex_lock(&R.lock);
    R.fence = fence; R.pic = pic; R.tex = tex; R.w = w; R.h = h; R.fn = NULL;
    R.job = R.jobs = 1;
    pthread_cond_broadcast(&R.cond);
    pthread_mutex_unlock(&R.lock);
}

void ra_hw_job(void (*fn)(void *), void *arg) {
    if (!R.up) return;
    reader_idle();
    void *fence = gl.FenceSync(0x9117, 0);
    gl.Flush();
    pthread_mutex_lock(&R.lock);
    R.fence = fence; R.fn = fn; R.arg = arg;
    R.job = 1; R.jobs = 0;
    pthread_cond_broadcast(&R.cond);
    pthread_mutex_unlock(&R.lock);
}
void ra_hw_job_done(void) { reader_idle(); }

/* The GPU still draws the newest picture while the core works on the next one, so what comes back is the
 * picture before it (the first call waits for its own). Waiting for the newest made the two take turns. */
const uint32_t *ra_hw_read(unsigned w, unsigned h) {
    if (!H.up || !H.fbo[0] || !w || !h || w > H.w || h > H.h) return NULL;
    reader_idle();
    if (w != R.w || h != R.h) R.jobs = 0;   /* another size: start over */
    int first = R.jobs == 0, pic = H.cur;
    read_start(pic, H.tex[pic], w, h);
    H.cur = !pic; H.kept_w = 0;
    if (first) reader_idle();
    return R.out[first ? pic : !pic];
}

void ra_hw_keep(unsigned w, unsigned h) {
    if (!H.up || !w || !h || w > H.w || h > H.h) return;
    reader_idle();
    R.jobs = 0;   /* the reader's pictures are old now */
    H.kept_w = w; H.kept_h = h;
    H.kept = H.into ? H.into->tex : H.tex[H.cur];
    if (!H.into) H.cur = !H.cur;
}

int ra_hw_kept(ra_hw_pic_t *pic) {
    if (!H.up || !H.kept_w) return 0;
    *pic = (ra_hw_pic_t){H.kept, H.kept_w, H.kept_h, H.w, H.h, H.cb.bottom_left_origin, H.kept != H.tex[0] && H.kept != H.tex[1]};
    return 1;
}

const uint32_t *ra_hw_read_kept(void) {
    if (!H.up || !H.kept_w) return NULL;
    reader_idle();
    read_start(!H.cur, H.kept, H.kept_w, H.kept_h);
    reader_idle();
    R.jobs = 0;
    return R.out[!H.cur];
}

void ra_hw_context_gone(void) {
    if (!H.up) return;
    if (H.cb.context_destroy) H.cb.context_destroy();
}

void ra_hw_end(void) {
    if (H.ctx) {
        reader_idle();
        ra_show_end();
        reader_stop();
        picture_free();
        gl.MakeCurrent(gl.dpy, NULL, NULL, NULL);
        gl.DestroyContext(gl.dpy, H.ctx);
    }
    if (H.surf) gl.DestroySurface(gl.dpy, H.surf);
    memset(&H, 0, sizeof(H));   /* the libraries and the display stay for the next game */
}
