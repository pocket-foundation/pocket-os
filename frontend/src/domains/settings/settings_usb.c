/* SPDX-License-Identifier: AGPL-3.0-only */
/* USB debugging UI state: reads /run/pocketos/usb-debug.status on the UI
 * thread, runs the lifecycle helper and diagnostics on a worker thread, and
 * emits global state toasts (the top-bar indicator lives in settings_usb_view.c). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_usb.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
enum { JOB_NONE = 0, JOB_TOGGLE, JOB_DIAG };

typedef struct {
    int kind;
    char arg[24];
    char *out;
    size_t len;
    int rc;
} usb_job_t;

static usb_debug_status_t g_st;
static int g_panel, g_view, g_sel, g_details;
static int g_have_prev, g_prev_enabled, g_prev_state;
static Uint32 g_last_read;
static int g_busy, g_toggle_to;
static usb_job_t *g_done;
static SDL_mutex *g_mu;
static usb_diag_check_t g_checks[24];
static usb_diag_info_t g_infos[24];
static int g_nchecks, g_ninfos, g_diag_loaded, g_diag_loading;

static const char *status_path(void) {
    const char *e = getenv("POCKET_USB_STATUS");
    return (e && e[0]) ? e : "/run/pocketos/usb-debug.status";
}

static const char *root_dir(void) {
    const char *e = getenv("POCKET_FILES_ROOT");
    return (e && e[0]) ? e : "/mnt/SD1";
}

static const char *helper_path(void) {
    static char path[512];
    static int init;
    if (!init) {
        const char *e = getenv("POCKET_USB_HELPER");
        if (e && e[0]) snprintf(path, sizeof(path), "%s", e);
        else if (access("/usr/libexec/pocketos/pocket-usbdebug", X_OK) == 0)
            snprintf(path, sizeof(path), "/usr/libexec/pocketos/pocket-usbdebug");
        else
            snprintf(path, sizeof(path), "os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-usbdebug");
        init = 1;
    }
    return path;
}

static int helper_live(void) {
    const char *h = helper_path();
    if (access(h, X_OK) != 0) return 0;
    /* The repo overlay exists on desktop too, but the target binary does not. */
    return getenv("POCKET_USB_HELPER") != NULL || access("/usr/bin/pocket-usbnet", X_OK) == 0;
}

static void copyval(char *dst, size_t cap, const char *v) {
    if (!cap) return;
    while (*v == ' ' || *v == '\t') v++;
    size_t n = strcspn(v, "\r\n");
    while (n > 0 && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    if (n >= cap) n = cap - 1;
    memcpy(dst, v, n);
    dst[n] = '\0';
}

static void load_status(usb_debug_status_t *s) {
    memset(s, 0, sizeof(*s));
    s->state = USB_ST_DISABLED;
    int had_file = 0;
    FILE *fp = fopen(status_path(), "r");
    if (fp) {
        had_file = 1;
        s->state = USB_ST_WAITING;
        s->enabled = 1;
        char line[768];
        while (fgets(line, sizeof(line), fp)) {
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq++ = '\0';
            const char *k = line, *v = eq;
            if (!strcmp(k, "state")) {
                copyval(s->state_raw, sizeof(s->state_raw), v);
                if (!strcmp(s->state_raw, "disabled")) s->state = USB_ST_DISABLED;
                else if (!strcmp(s->state_raw, "waiting")) s->state = USB_ST_WAITING;
                else if (!strcmp(s->state_raw, "connected")) s->state = USB_ST_CONNECTED;
                else if (!strcmp(s->state_raw, "ready")) s->state = USB_ST_READY;
                else if (!strcmp(s->state_raw, "error")) s->state = USB_ST_ERROR;
            } else if (!strcmp(k, "enabled")) s->enabled = atoi(v);
            else if (!strcmp(k, "interface")) copyval(s->interface, sizeof(s->interface), v);
            else if (!strcmp(k, "ip")) copyval(s->ip, sizeof(s->ip), v);
            else if (!strcmp(k, "host_ip")) copyval(s->host_ip, sizeof(s->host_ip), v);
            else if (!strcmp(k, "udc")) copyval(s->udc, sizeof(s->udc), v);
            else if (!strcmp(k, "udc_state")) copyval(s->udc_state, sizeof(s->udc_state), v);
            else if (!strcmp(k, "ssh_listening")) copyval(s->ssh_listening, sizeof(s->ssh_listening), v);
            else if (!strcmp(k, "error_class")) copyval(s->error_class, sizeof(s->error_class), v);
            else if (!strcmp(k, "error")) { copyval(s->error, sizeof(s->error), v); if (s->error[0] >= 'a' && s->error[0] <= 'z') s->error[0] = (char)(s->error[0] - 32); }
            else if (!strcmp(k, "hint")) copyval(s->hint, sizeof(s->hint), v);
            else if (!strcmp(k, "last_event")) copyval(s->last_event, sizeof(s->last_event), v);
            else if (!strcmp(k, "kernel_support")) copyval(s->kernel_support, sizeof(s->kernel_support), v);
            else if (!strcmp(k, "cable_online")) s->cable_online = atoi(v);
            else if (!strcmp(k, "host_detected")) s->host_detected = atoi(v);
            else if (!strcmp(k, "usb_link")) s->usb_link = atoi(v);
            else if (!strcmp(k, "iface_up")) s->iface_up = atoi(v);
            else if (!strcmp(k, "ip_ok")) s->ip_ok = atoi(v);
            else if (!strcmp(k, "dhcp_ok")) s->dhcp_ok = atoi(v);
            else if (!strcmp(k, "ssh_ready")) s->ssh_ready = atoi(v);
            else if (!strcmp(k, "ssh_owned")) s->ssh_owned = atoi(v);
            else if (!strcmp(k, "connected_since")) s->connected_since = atol(v);
        }
        fclose(fp);
        if (s->state == USB_ST_DISABLED) s->enabled = 0;
        else s->enabled = 1;
    } else {
        char flag[768];
        snprintf(flag, sizeof(flag), "%s/.pocketos/usb-debug-enabled", root_dir());
        if (access(flag, F_OK) == 0) {
            s->enabled = 1;
            s->state = USB_ST_WAITING;
            snprintf(s->state_raw, sizeof(s->state_raw), "waiting");
        }
    }
    if (!had_file && !s->enabled) {
        s->state = USB_ST_DISABLED;
        snprintf(s->state_raw, sizeof(s->state_raw), "disabled");
    }
    if (!s->interface[0]) snprintf(s->interface, sizeof(s->interface), "usb0");
    if (!s->ip[0]) snprintf(s->ip, sizeof(s->ip), "192.168.7.2");
    if (!s->host_ip[0]) snprintf(s->host_ip, sizeof(s->host_ip), "192.168.7.1");
    s->loaded = 1;
}

const char *settings_usb_state_label(int st) {
    switch (st) {
    case USB_ST_WAITING: return "Waiting for computer";
    case USB_ST_CONNECTED: return "Connected";
    case USB_ST_READY: return "Ready";
    case USB_ST_ERROR: return "Error";
    default: return "Off";
    }
}

static void apply_status(app_ctx_t *ctx, int notify) {
    usb_debug_status_t s;
    load_status(&s);
    if (notify) {
        if (!g_have_prev || s.state != g_prev_state || s.enabled != g_prev_enabled) {
            char msg[96];
            if (!g_have_prev && s.state != USB_ST_ERROR) {
                /* first read: only a pre-existing error is worth surfacing */
            } else if (s.state == USB_ST_DISABLED) {
                snprintf(msg, sizeof(msg), "Login over USB off");
                shell_toast(ctx, msg, 0);
            } else if (s.state == USB_ST_WAITING) {
                snprintf(msg, sizeof(msg), "Login over USB on \xC2\xB7 waiting for computer");
                shell_toast(ctx, msg, 0);
            } else if (s.state == USB_ST_CONNECTED) {
                snprintf(msg, sizeof(msg), "Login over USB connected");
                shell_toast(ctx, msg, 0);
            } else if (s.state == USB_ST_READY) {
                snprintf(msg, sizeof(msg), "USB SSH ready \xC2\xB7 ssh root@192.168.7.2");
                shell_toast(ctx, msg, 0);
            } else {
                snprintf(msg, sizeof(msg), "Login over USB error \xC2\xB7 %.44s",
                         s.error[0] ? s.error : "Couldn't start");
                shell_toast(ctx, msg, 1);
            }
        }
    }
    g_st = s;
    g_have_prev = 1;
    g_prev_enabled = s.enabled;
    g_prev_state = s.state;
}

void settings_usb_sync(void) { apply_status(NULL, 0); }
const usb_debug_status_t *settings_usb_status(void) { return &g_st; }
int settings_usb_is_open(void) { return g_panel; }
int settings_usb_view(void) { return g_view; }
int settings_usb_sel(void) { return g_sel; }
int settings_usb_diag_details(void) { return g_details; }
int settings_usb_diag_loading(void) { return g_diag_loading; }
int settings_usb_busy(void) { return g_busy != JOB_NONE; }
int settings_usb_toggle_pending(void) { return g_busy == JOB_TOGGLE ? g_toggle_to : 0; }
int settings_usb_animating(void) { return g_busy != JOB_NONE; }   /* a still panel redraws on input and the idle tick */
int settings_usb_state_code(void) { return g_st.loaded && g_st.enabled ? 1 + g_st.state : 0; }

const char *settings_usb_summary(void) {
    if (!g_st.loaded) return "Off";
    switch (g_st.state) {
    case USB_ST_WAITING: return "Waiting for a computer";
    case USB_ST_CONNECTED: return "Connected";
    case USB_ST_READY: return "Ready";
    case USB_ST_ERROR: return "Error";
    default: return "Off";
    }
}

const usb_diag_check_t *settings_usb_checks(int *n) { if (n) *n = g_nchecks; return g_checks; }
const usb_diag_info_t *settings_usb_infos(int *n) { if (n) *n = g_ninfos; return g_infos; }

static int job_thread(void *p) {
    usb_job_t *jb = p;
    char out[8192];
    size_t len = 0;
    out[0] = '\0';
    int fds[2];
    if (pipe(fds) != 0) {
        jb->rc = -1;
    } else {
        for (int i = 0; i < 2; ++i) fcntl(fds[i], F_SETFD, FD_CLOEXEC);   /* not for other helpers */
        pid_t pid = fork();
        if (pid == 0) {
            close(fds[0]);
            dup2(fds[1], 1);
            close(fds[1]);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) { dup2(dn, 2); close(dn); }
            const char *h = helper_path();
            execl(h, h, jb->arg, (char *)NULL);
            _exit(127);
        } else if (pid > 0) {
            close(fds[1]);
            ssize_t got;
            while ((got = read(fds[0], out + len, sizeof(out) - 1 - len)) > 0) {
                len += (size_t)got;
                if (len >= sizeof(out) - 1) {
                    char sink[128];
                    while (read(fds[0], sink, sizeof(sink)) > 0) {}
                    break;
                }
            }
            close(fds[0]);
            int st = 0;
            while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
            jb->rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
        } else {
            close(fds[0]);
            close(fds[1]);
            jb->rc = -1;
        }
    }
    out[len] = '\0';
    jb->out = strdup(out);
    jb->len = len;
    SDL_LockMutex(g_mu);
    g_done = jb;
    SDL_UnlockMutex(g_mu);
    return 0;
}

static void start_job(int kind, const char *arg) {
    if (g_busy != JOB_NONE || !helper_live()) return;
    if (!g_mu) g_mu = SDL_CreateMutex();
    if (!g_mu) return;
    usb_job_t *jb = calloc(1, sizeof(*jb));
    if (!jb) return;
    jb->kind = kind;
    snprintf(jb->arg, sizeof(jb->arg), "%s", arg);
    g_busy = kind;
    SDL_Thread *t = SDL_CreateThread(job_thread, "pocket-usbdebug", jb);
    if (!t) { g_busy = JOB_NONE; free(jb); return; }
    SDL_DetachThread(t);
}

static void parse_diag(const char *out) {
    g_nchecks = g_ninfos = 0;
    char buf[8192];
    snprintf(buf, sizeof(buf), "%s", out ? out : "");
    char *sv = NULL;
    for (char *line = strtok_r(buf, "\n", &sv); line; line = strtok_r(NULL, "\n", &sv)) {
        line[strcspn(line, "\r")] = '\0';
        char *p1 = strchr(line, '|');
        if (!p1) continue;
        *p1 = '\0';
        char *p2 = strchr(p1 + 1, '|');
        if (!p2) continue;
        *p2 = '\0';
        char *p3 = strchr(p2 + 1, '|');
        if (p3) *p3 = '\0';
        const char *kind = line, *a = p1 + 1, *b = p2 + 1, *c = p3 ? p3 + 1 : "";
        if (!strcmp(kind, "check") && g_nchecks < 24) {
            usb_diag_check_t *ck = &g_checks[g_nchecks++];
            copyval(ck->name, sizeof(ck->name), a);
            copyval(ck->result, sizeof(ck->result), b);
            copyval(ck->detail, sizeof(ck->detail), c);
        } else if (!strcmp(kind, "info") && g_ninfos < 24) {
            usb_diag_info_t *in = &g_infos[g_ninfos++];
            copyval(in->key, sizeof(in->key), a);
            copyval(in->val, sizeof(in->val), b);
        }
    }
}

static void poll_job(app_ctx_t *ctx) {
    usb_job_t *jb = NULL;
    if (!g_mu) return;
    SDL_LockMutex(g_mu);
    jb = g_done;
    g_done = NULL;
    SDL_UnlockMutex(g_mu);
    if (!jb) return;
    int kind = jb->kind, rc = jb->rc;
    g_busy = JOB_NONE;
    if (kind == JOB_TOGGLE) {
        int ok = rc == 0 && jb->out && strstr(jb->out, "result=ok") != NULL;
        if (!ok) shell_toast(ctx, "Couldn't change login over USB", 1);
        g_last_read = 0;
        apply_status(ctx, 1);
        if (!g_st.enabled && g_view == 1) g_view = 0;
    } else if (kind == JOB_DIAG) {
        parse_diag(jb->out ? jb->out : "");
        g_diag_loaded = 1;
        g_diag_loading = 0;
    }
    free(jb->out);
    free(jb);
}

void settings_usb_tick(app_ctx_t *ctx) {
    poll_job(ctx); if (shell_current(ctx) != DOMAIN_SETTINGS) g_panel = 0;   /* left with HOME */
    Uint32 now = SDL_GetTicks();
    Uint32 every = g_panel ? 300u : (g_st.enabled ? 1000u : 2000u);
    if (g_last_read && now - g_last_read < every) return;
    g_last_read = now ? now : 1;
    apply_status(ctx, 1);
}

void settings_usb_open(app_ctx_t *ctx) {
    (void)ctx;
    g_panel = 1;
    g_view = 0;
    g_sel = 0;
    g_details = 0;
    g_last_read = 0;
    apply_status(ctx, 0);
}

static void toggle_usb(app_ctx_t *ctx) {
    if (!helper_live()) {
        shell_toast(ctx, "Only available on the handheld", 0);
        return;
    }
    if (g_busy != JOB_NONE) return;
    int turn_on = !g_st.enabled;
    g_toggle_to = turn_on ? 1 : -1;
    start_job(JOB_TOGGLE, turn_on ? "on" : "off");
}

static void open_diag(void) {
    g_view = 1;
    g_details = 0;
    if (!g_diag_loaded && !g_diag_loading) {
        g_diag_loading = 1;
        start_job(JOB_DIAG, "diagnostics");
    }
}

void settings_usb_on_action(app_ctx_t *ctx, input_action_t act) {
    if (!g_panel) return;
    if (g_view == 1) {
        if (act == ACT_BACK) { g_view = 0; return; }
        if (act == ACT_QUICK) { g_panel = 0; return; }
        if (act == ACT_CTX || act == ACT_SEC) { g_details = !g_details; return; }
        if (act == ACT_CONFIRM && g_busy == JOB_NONE) {
            g_diag_loading = 1;
            start_job(JOB_DIAG, "diagnostics");
        }
        return;
    }
    if (act == ACT_BACK || act == ACT_QUICK) { g_panel = 0; return; }
    if (act == ACT_UP) { g_sel = 0; return; }
    if (act == ACT_DOWN) { g_sel = 1; return; }
    if ((act == ACT_LEFT || act == ACT_RIGHT) && g_sel == 0) { toggle_usb(ctx); return; }
    if (act == ACT_CONFIRM) {
        if (g_sel == 0) toggle_usb(ctx);
        else open_diag();
    }
}
const char *settings_usb_hint(void) {
    if (!g_panel) return NULL;
    if (g_view == 1) {
        return g_details ? "[A] rerun  [X] checks  [B] back" : "[A] rerun  [X] details  [B] back";
    }
    if (g_sel == 0) {
        if (g_busy == JOB_TOGGLE) return "[B] back";
        return g_st.enabled ? "[A] turn off  [B] back" : "[A] turn on  [B] back";
    }
    return "[A] run checks  [B] back";
}
