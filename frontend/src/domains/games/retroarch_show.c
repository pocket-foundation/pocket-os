/* SPDX-License-Identifier: AGPL-3.0-only */
/* A GPU core's picture straight into a framebuffer page (retroarch_show.h). All GL here runs on the
 * second context's thread (ra_hw_job); the caller only gets a ticket. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/retroarch_show.h"
#include "domains/games/retroarch_hw.h"
#include "platform/platform.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

enum { PAGES = 4, TICKETS = 6, FBO = 0x8D40, TEX2D = 0x0DE1, FENCE = 0x30F9, DMA_BUF = 0x3270, NONE = 0x3038 };

typedef struct { long off; int w, h, stride; unsigned tex, fbo; void *img; } page_t;

typedef struct { int taken, done; void *fence; } ticket_t;   /* a draw: done = the gpu has it, fence = its end */
typedef struct { ra_hw_pic_t pic; long off; int stride, fw, soft; SDL_Rect d; ticket_t *t; } draw_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;   /* the tickets */
static pthread_cond_t  g_cond = PTHREAD_COND_INITIALIZER;
static ticket_t g_ticket[TICKETS];

static struct {
    int     tried, bufs;   /* bufs: the dma-buf's fd */
    volatile int ok;
    long    target;
    void   *dpy;
    ticket_t *last;
    draw_t  job;
    page_t  page[PAGES], own[PAGES];   /* own: the core draws there itself (no fbo here, on the core's context) */
    int     turn, own_turn;
    unsigned prog;
    int     u_scale, u_flip;
} S = {.target = -1, .bufs = -1};

static struct {
    void *(*CreateImage)(void *, void *, unsigned, void *, const int *);
    unsigned (*DestroyImage)(void *, void *);
    void *(*CreateSync)(void *, unsigned, const int *);
    unsigned (*DestroySync)(void *, void *);
    int (*ClientWaitSync)(void *, void *, int, uint64_t);
    void *(*CurrentDisplay)(void);
    void (*ImageTexture)(unsigned, void *);
    void (*GenTextures)(int, unsigned *);
    void (*DeleteTextures)(int, const unsigned *);
    void (*BindTexture)(unsigned, unsigned);
    void (*TexParameteri)(unsigned, unsigned, int);
    void (*GenFramebuffers)(int, unsigned *);
    void (*DeleteFramebuffers)(int, const unsigned *);
    void (*BindFramebuffer)(unsigned, unsigned);
    void (*FramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    unsigned (*CheckFramebufferStatus)(unsigned);
    unsigned (*CreateShader)(unsigned);
    void (*ShaderSource)(unsigned, int, const char *const *, const int *);
    void (*CompileShader)(unsigned);
    void (*DeleteShader)(unsigned);
    unsigned (*CreateProgram)(void);
    void (*AttachShader)(unsigned, unsigned);
    void (*LinkProgram)(unsigned);
    void (*GetProgramiv)(unsigned, unsigned, int *);
    void (*DeleteProgram)(unsigned);
    void (*UseProgram)(unsigned);
    int  (*GetUniformLocation)(unsigned, const char *);
    void (*Uniform2f)(int, float, float);
    void (*Uniform1f)(int, float);
    void (*ActiveTexture)(unsigned);
    void (*Viewport)(int, int, int, int);
    void (*Disable)(unsigned);
    void (*ClearColor)(float, float, float, float);
    void (*Clear)(unsigned);
    void (*DrawArrays)(unsigned, int, int);
    void (*Flush)(void);
    unsigned (*GetError)(void);
    void (*GetIntegerv)(unsigned, int *);
} gl;

static int load(void) {
    #define F(f, name) if (!(*(void **)(&gl.f) = ra_hw_proc(name))) return -1
    F(CreateImage, "eglCreateImageKHR"); F(DestroyImage, "eglDestroyImageKHR"); F(CreateSync, "eglCreateSyncKHR");
    F(DestroySync, "eglDestroySyncKHR"); F(ClientWaitSync, "eglClientWaitSyncKHR"); F(CurrentDisplay, "eglGetCurrentDisplay");
    F(ImageTexture, "glEGLImageTargetTexture2DOES");
    #define G(f) F(f, "gl" #f)
    G(GenTextures); G(DeleteTextures); G(BindTexture); G(TexParameteri); G(GenFramebuffers); G(DeleteFramebuffers);
    G(BindFramebuffer); G(FramebufferTexture2D); G(CheckFramebufferStatus); G(CreateShader); G(ShaderSource); G(CompileShader);
    G(DeleteShader); G(CreateProgram); G(AttachShader); G(LinkProgram); G(GetProgramiv); G(DeleteProgram); G(UseProgram);
    G(GetUniformLocation); G(Uniform2f); G(Uniform1f); G(ActiveTexture); G(Viewport); G(Disable); G(ClearColor);
    G(Clear); G(DrawArrays); G(Flush); G(GetError); G(GetIntegerv);
    #undef G
    #undef F
    return 0;
}

static int program(void) {
    static const char *const vs =
        "#version 300 es\nuniform vec2 scale; uniform float flip; out vec2 uv;\n"
        "void main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
        " uv = vec2(p.x, mix(p.y, 1.0 - p.y, flip)) * scale; }\n";
    static const char *const fs =
        "#version 300 es\nprecision highp float; uniform sampler2D pic; in vec2 uv; out vec4 c;\n"
        "void main() { c = vec4(texture(pic, uv).rgb, 1.0); }\n";   /* the panel shows alpha 0 as black */
    unsigned v = gl.CreateShader(0x8B31), f = gl.CreateShader(0x8B30);
    gl.ShaderSource(v, 1, &vs, NULL); gl.CompileShader(v);
    gl.ShaderSource(f, 1, &fs, NULL); gl.CompileShader(f);
    S.prog = gl.CreateProgram();
    gl.AttachShader(S.prog, v); gl.AttachShader(S.prog, f);
    gl.LinkProgram(S.prog);
    gl.DeleteShader(v); gl.DeleteShader(f);
    int ok = 0;
    gl.GetProgramiv(S.prog, 0x8B82, &ok);
    S.u_scale = gl.GetUniformLocation(S.prog, "scale");
    S.u_flip = gl.GetUniformLocation(S.prog, "flip");
    return ok ? 0 : -1;
}

static void begin(void *arg) {
    (void)arg;
    S.dpy = gl.CurrentDisplay();
    if (S.bufs < 0) S.bufs = plat_fb_dmabuf();
    S.ok = S.dpy && S.bufs >= 0 && program() == 0;
}

int ra_show_can(void) {
    if (!ra_hw_on()) return 0;
    if (S.tried) return S.ok;
    S.tried = 1;
    if (getenv("POCKETOS_GPU_READBACK") || load() != 0) return 0;
    ra_hw_job(begin, NULL);
    ra_hw_job_done();
    fprintf(stderr, "[games] gpu: %s\n", S.ok ? "draws on the screen itself" : "pictures are read back");
    return S.ok;
}

void ra_show_target(long off) { S.target = off; if (off < 0) ra_hw_into(0); }
int  ra_show_on(void) { return S.ok && S.target >= 0; }

static void page_free(page_t *p) {
    if (p->fbo) gl.DeleteFramebuffers(1, &p->fbo);
    if (p->tex) gl.DeleteTextures(1, &p->tex);
    if (p->img) gl.DestroyImage(S.dpy, p->img);
    memset(p, 0, sizeof(*p));
}

static page_t *known(page_t *list, long off, int w, int h, int stride) {
    for (int i = 0; i < PAGES; ++i) {
        page_t *p = &list[i];
        if (p->tex && p->off == off && p->w == w && p->h == h && p->stride == stride) return p;
    }
    return NULL;
}

/* A piece of the framebuffer as a texture. */
static int page_make(page_t *p, long off, int w, int h, int stride) {
    const int at[] = {0x3057, w, 0x3056, h, 0x3271, 0x34325241 /* AR24 */, 0x3272, S.bufs, 0x3273, (int)off, 0x3274, stride, NONE};
    p->img = gl.CreateImage(S.dpy, NULL, DMA_BUF, NULL, at);
    if (!p->img) return -1;
    int was = 0;
    gl.GetIntegerv(0x8069, &was);
    gl.GenTextures(1, &p->tex);
    gl.BindTexture(TEX2D, p->tex);
    gl.ImageTexture(TEX2D, p->img);
    gl.TexParameteri(TEX2D, 0x2801, 0x2600);
    gl.BindTexture(TEX2D, (unsigned)was);
    p->off = off; p->w = w; p->h = h; p->stride = stride;
    return 0;
}

/* The rows of a page as something to draw into; made once per page and place. */
static page_t *page_at(long off, int w, int h, int stride) {
    page_t *p = known(S.page, off, w, h, stride);
    if (p) return p;
    p = &S.page[S.turn];
    S.turn = (S.turn + 1) % PAGES;
    page_free(p);
    if (page_make(p, off, w, h, stride) != 0) return NULL;
    gl.GenFramebuffers(1, &p->fbo);
    gl.BindFramebuffer(FBO, p->fbo);
    gl.FramebufferTexture2D(FBO, 0x8CE0, TEX2D, p->tex, 0);
    if (gl.CheckFramebufferStatus(FBO) != 0x8CD5) { page_free(p); return NULL; }
    return p;
}

/* On the core's thread and context, like all of these three. */
void ra_show_forget(void) {
    for (int i = 0; i < PAGES; ++i) if (S.own[i].tex) page_free(&S.own[i]);
}

int ra_show_into(long off, int w, int h, int stride) {
    int tw, th;
    ra_hw_size(&tw, &th);
    if (!ra_show_on() || w != tw || h > th || !ra_hw_top_down()) return 0;   /* the panel would show it upside down (N64) */
    h = th;
    page_t *p = known(S.own, off, w, h, stride);
    if (!p) {
        p = &S.own[S.own_turn];
        if (p->tex) return 0;   /* there are as many as pages */
        if (page_make(p, off, w, h, stride) != 0) { page_free(p); return 0; }
        S.own_turn = (S.own_turn + 1) % PAGES;
    }
    return ra_hw_into(p->tex) == 0;
}

static void *draw(const draw_t *j) {
    const ra_hw_pic_t *pic = &j->pic;
    SDL_Rect d = j->d;
    gl.ActiveTexture(0x84C0);
    page_t *p = page_at(j->off, j->fw, d.h, j->stride);
    if (!p) { S.ok = 0; fprintf(stderr, "[games] gpu: no way to the screen (0x%x)\n", gl.GetError()); return NULL; }
    gl.Disable(0x0BD0);   /* dither; all else is off in a context nobody else draws with */
    gl.BindFramebuffer(FBO, p->fbo);
    gl.ClearColor(0, 0, 0, 1);
    gl.Clear(0x4000);   /* the page's old picture is not wanted */
    gl.Viewport(d.x, 0, d.w, d.h);
    gl.UseProgram(S.prog);
    gl.BindTexture(TEX2D, pic->tex);
    gl.TexParameteri(TEX2D, 0x2800, j->soft ? 0x2601 : 0x2600);
    gl.TexParameteri(TEX2D, 0x2801, j->soft ? 0x2601 : 0x2600);
    gl.TexParameteri(TEX2D, 0x2802, 0x812F); gl.TexParameteri(TEX2D, 0x2803, 0x812F);
    gl.Uniform2f(S.u_scale, (float)pic->w / (float)pic->tw, (float)pic->h / (float)pic->th);
    gl.Uniform1f(S.u_flip, pic->bottom_up ? 1.0f : 0.0f);
    gl.DrawArrays(5, 0, 4);
    gl.BindTexture(TEX2D, 0);
    gl.BindFramebuffer(FBO, 0);
    void *fence = gl.CreateSync(S.dpy, FENCE, NULL);
    gl.Flush();
    return fence;
}

static void draw_job(void *arg) {
    const draw_t *j = arg;
    void *fence = draw(j);
    pthread_mutex_lock(&g_lock);
    j->t->fence = fence;
    j->t->done = 1;
    pthread_cond_broadcast(&g_cond);
    pthread_mutex_unlock(&g_lock);
}

static ticket_t *ticket(void) {
    if (S.last) ra_show_wait(ra_show_fence());
    ticket_t *t = NULL;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < TICKETS && !t; ++i) if (!g_ticket[i].taken) t = &g_ticket[i];
    if (t) *t = (ticket_t){.taken = 1};
    pthread_mutex_unlock(&g_lock);
    return t;
}

int ra_show_drawn(void) {
    ra_hw_pic_t pic;
    ticket_t *t = NULL;
    if (!ra_hw_kept(&pic) || !pic.page || !(t = ticket())) return -1;
    t->fence = gl.CreateSync(S.dpy, FENCE, NULL);
    gl.Flush();
    t->done = 1;   /* nobody else knows this ticket yet */
    S.last = t;
    return 0;
}

int ra_show_draw(int stride, int fw, SDL_Rect d, int soft) {
    ra_hw_pic_t pic;
    ticket_t *t = NULL;
    if (!ra_show_on() || !ra_hw_kept(&pic) || pic.page || !(t = ticket())) return -1;
    ra_hw_job_done();   /* S.job is free again */
    S.job = (draw_t){pic, S.target + (long)d.y * stride, stride, fw, soft, d, t};
    ra_hw_job(draw_job, &S.job);
    S.last = t;
    return 0;
}

void *ra_show_fence(void) { void *t = S.last; S.last = NULL; return t; }

void ra_show_wait(void *ticket) {
    ticket_t *t = ticket;
    if (!t) return;
    pthread_mutex_lock(&g_lock);
    while (!t->done) pthread_cond_wait(&g_cond, &g_lock);
    void *fence = t->fence;
    t->taken = 0;
    pthread_mutex_unlock(&g_lock);
    if (!fence) return;
    gl.ClientWaitSync(S.dpy, fence, 0, 200000000ull);
    gl.DestroySync(S.dpy, fence);
}

static void end(void *arg) {
    (void)arg;
    for (int i = 0; i < PAGES; ++i) page_free(&S.page[i]);
    if (S.prog) gl.DeleteProgram(S.prog);
}

void ra_show_end(void) {
    if (!S.tried) return;
    ra_show_wait(ra_show_fence());
    ra_hw_job(end, NULL);
    ra_hw_job_done();
    S.prog = 0; S.tried = S.ok = 0; S.target = -1;   /* the dma-buf stays for the next game */
}
