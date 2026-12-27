/*
 * mod_neo2-rc-spoof — Gate 1 observer for Jumper Bumblebee USB-HID on DJI goggles.
 *
 * Reads the Bumblebee evdev node (name contains "Bumblebee"), maps the axes
 * with rc_core, enforces SB=N/S/M and SF=ARM interlock, and injects 13-byte
 * DUSS 0x01/0x02 frames to Sparrow2 host 0x0e00 (air control path). The old
 * local SpecialManager path was UI-only and has been removed.
 * No RF, no vendor code, no /system writes. MIT, original code.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <linux/input.h>
#include <dlfcn.h>

#include "../../api.h"
#include "rc_core.h"

#define N2_LOG   "/data/local/tmp/odji/neo2-rc-spoof.log"
#define N2_STATE "/data/local/tmp/odji/neo2-rc-spoof.state"
#define N2_KILL  "/data/local/tmp/odji/rc-kill"
#define N2_SPOOF "/data/local/tmp/odji/neo2-rc-spoof-spoof"

static volatile int g_run;
static pthread_t g_thread;
static rc_core_t g_core;
static int g_log_fd = -1;
static int g_injected;
static unsigned long g_inj_ok, g_inj_err;
static float g_aux; /* centered -1..1 from Bumblebee S1/S2 dial (CH7/CH8) */

static int spoof_active(void)
{
    return access(N2_SPOOF, F_OK) == 0 && access(N2_KILL, F_OK) != 0;
}

/* --- B1 identity spoof: interpose exported libapp_util getters ---------- */
/* These run in LD_PRELOAD context inside dji_glasses. When the spoof flag is
 * absent (or rc-kill exists) every wrapper forwards to the real symbol. */

static int call_next_int(const char *sym, void *self, int fallback)
{
    int (*fn)(void *) = (int (*)(void *))dlsym(RTLD_NEXT, sym);
    return fn ? fn(self) : fallback;
}

__attribute__((visibility("default")))
int n2_rc_get_type(void *self) __asm__("_ZN20RCProductTypeManager9getRCTypeEv");
__attribute__((visibility("default")))
int n2_rc_get_type(void *self)
{
    if (spoof_active()) return 6; /* rc171 = FPV RC3 */
    return call_next_int("_ZN20RCProductTypeManager9getRCTypeEv", self, 0);
}

__attribute__((visibility("default")))
int n2_rc_type_valid(void *self) __asm__("_ZN20RCProductTypeManager13isRCTypeValidEv");
__attribute__((visibility("default")))
int n2_rc_type_valid(void *self)
{
    if (spoof_active()) return 1;
    return call_next_int("_ZN20RCProductTypeManager13isRCTypeValidEv", self, 0);
}

__attribute__((visibility("default")))
int n2_rc_is_standard(void *self) __asm__("_ZN20RCProductTypeManager20isStandardControllerEv");
__attribute__((visibility("default")))
int n2_rc_is_standard(void *self)
{
    if (spoof_active()) return 0;
    return call_next_int("_ZN20RCProductTypeManager20isStandardControllerEv", self, 0);
}

__attribute__((visibility("default")))
int n2_rc_link_status(void *self) __asm__("_ZN19RCConnectionHandler15getRcLinkStatusEv");
__attribute__((visibility("default")))
int n2_rc_link_status(void *self)
{
    if (spoof_active()) return 1;
    return call_next_int("_ZN19RCConnectionHandler15getRcLinkStatusEv", self, 0);
}

/* SpecialManager::specialRemoteControl calls setRCLinkStatus(false) when the
 * incoming stick mode changes from 255 to our synthetic mode 3.  That makes
 * the goggles OSD show "remote controller not connected" even though our
 * getRcLinkStatus() hook says connected.  Keep the link true while spoofing. */
__attribute__((visibility("default")))
void n2_rc_set_link(void *self, int connected) __asm__("_ZN19RCConnectionHandler15setRCLinkStatusEb");
__attribute__((visibility("default")))
void n2_rc_set_link(void *self, int connected)
{
    if (spoof_active()) connected = 1;
    void (*fn)(void *, int) = (void (*)(void *, int))dlsym(RTLD_NEXT,
        "_ZN19RCConnectionHandler15setRCLinkStatusEb");
    if (fn) fn(self, connected);
}

__attribute__((visibility("default")))
int n2_gfsk_state(const void *self) __asm__("_ZNK11GfskManager12getGfskStateEv");
__attribute__((visibility("default")))
int n2_gfsk_state(const void *self)
{
    if (spoof_active()) return 4; /* connected/rf-up state */
    return call_next_int("_ZNK11GfskManager12getGfskStateEv", (void *)self, 0);
}

static void n2_log(const char *fmt, ...);

/* Force the internal product type + push DeviceRCInfo once the spoof is
 * active. updateRCInfo() invokes all ~18 registered RC-type callbacks and
 * rebuilds the RC product object, so calling it every second churns the
 * UI/EW forever; once is enough because our getters keep returning type 6.
 * At constructor time pushRCInfo()/CommandManager may not be ready yet, so
 * retry at 1 Hz until updateRCProductType() stored type 6 at +0x12c. */
static void force_identity(uint32_t now_ms)
{
    static int done;
    static uint32_t last_try;
    if (done) return;
    if (last_try && now_ms - last_try < 1000) return;
    last_try = now_ms;
    void *(*get_inst)(void) = (void *(*)(void))dlsym(RTLD_DEFAULT,
        "_ZN20RCProductTypeManager11getInstanceEv");
    void (*upd)(void *, int) = (void (*)(void *, int))dlsym(RTLD_DEFAULT,
        "_ZN20RCProductTypeManager12updateRCInfoE7RC_TYPE");
    if (!get_inst || !upd) return;
    void *inst = get_inst();
    if (!inst) return;
    if (*(volatile int *)((char *)inst + 0x12c) == 6) { done = 1; return; }
    upd(inst, 6);
    if (*(volatile int *)((char *)inst + 0x12c) == 6) {
        done = 1;
        n2_log("identity pushed (type 6)");
    }
}

/* Live-verified 2026-12-27 air path: send DUSS 0x01/0x02 (13-byte RC payload)
 * to host 0x0e00 (vt_gnd:0 / Sparrow2 AP). The stock Sparrow2 firmware accepts
 * cmd_type push on 0x01/0x02 without auth, stamps the live SSFN and writes a
 * 26-byte DUML frame (0x0e -> 0xc3 = flight:6) into the HIGH_TRA O4 ring.
 * The goggles local host 0x1c00 path is UI/OSD only and does not move the
 * aircraft. Use the already-connected GimbalManager DUSS client from
 * dji_glasses; duss_event_send is exported by libduml_frwk.so. */
struct n2_duss_ev {
    uint32_t msg_id;
    uint16_t machine;
    uint16_t host;
    uint32_t attr;
    uint16_t seq;
    uint16_t pad;
    uint32_t len;
    uint8_t payload[0x3f0];
};

static int n2_duss_client(void **out)
{
    static void **gm_inst;
    if (!gm_inst)
        gm_inst = (void **)dlsym(RTLD_DEFAULT, "_ZN13GimbalManager9mInstanceE");
    if (!gm_inst || !*gm_inst) return 0;
    void **slot = (void **)((char *)*gm_inst + 0x10);
    if (!*slot) return 0;
    *out = *slot;
    return 1;
}

static int inject_stick(const uint8_t payload[13])
{
    static int (*send_fn)(void *, void *);
    static int logged_ready;
    static uint16_t seq;
    if (!send_fn)
        send_fn = (int (*)(void *, void *))dlsym(RTLD_DEFAULT, "duss_event_send");
    void *client = NULL;
    if (!send_fn || !n2_duss_client(&client)) return -1;
    if (!logged_ready) {
        n2_log("Sparrow2 air client ready host=%x",
               (unsigned)*(uint16_t *)client);
        logged_ready = 1;
    }
    struct n2_duss_ev ev;
    memset(&ev, 0, sizeof ev);
    ev.msg_id = 0x00010002u; /* cmd_set 0x01, cmd_id 0x02 */
    ev.machine = 0;
    ev.host = 0x0e00;        /* Sparrow2/vt_gnd:0 HIGH_TRA injector */
    ev.attr = 0;             /* push, no ack */
    ev.seq = ++seq;
    ev.len = 13;
    memcpy(ev.payload, payload, 13);
    int r = send_fn(client, &ev);
    if (r == 0) g_inj_ok++;
    else g_inj_err++;
    return r;
}

static uint32_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

static void n2_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    if (g_log_fd < 0)
        g_log_fd = open(N2_LOG, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (g_log_fd < 0) return;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof buf) n = (int)sizeof buf - 1;
    if (n > 0 && buf[n - 1] != '\n') buf[n++] = '\n';
    (void)!write(g_log_fd, buf, (size_t)n);
}

static uint32_t key_to_mask(uint32_t code)
{
    if (code >= 0x130 && code <= 0x13f) return 1u << (code - 0x130);
    if (code >= 0x2c0 && code <= 0x2c7) return 1u << (15u + (code - 0x2c0));
    return 0;
}

static int open_bumblebee(char *name_out, size_t name_len)
{
    char path[64], name[256];
    for (int i = 0; i < 32; i++) {
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        memset(name, 0, sizeof name);
        if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) >= 0 &&
            strstr(name, "Bumblebee")) {
            if (name_out) snprintf(name_out, name_len, "%s", name);
            n2_log("opened %s name=%s", path, name);
            return fd;
        }
        close(fd);
    }
    return -1;
}

static void write_state_file(const rc_state_t *st)
{
    char buf[512];
    int n = snprintf(buf, sizeof buf,
        "valid=%d failsafe=%d armed=%d arm_switch=%d mode=%d "
        "roll=%.3f pitch=%.3f throttle=%.3f yaw=%.3f aux=%.3f buttons=%08x\n",
        st->valid, st->failsafe, st->armed, st->arm_switch, st->mode,
        st->roll, st->pitch, st->throttle, st->yaw, st->aux, st->buttons);
    if (n <= 0) return;
    int fd = open(N2_STATE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { (void)!write(fd, buf, (size_t)n); close(fd); }
}

static void *worker(void *arg)
{
    (void)arg;
    /* Android applies large timer slack to UI threads; without this a 2-5 ms
     * usleep() can sleep ~80-100 ms and cap injection at ~10 Hz. */
    prctl(PR_SET_TIMERSLACK, 1000UL, 0, 0, 0);
    rc_config_t cfg;
    rc_config_default(&cfg);
    rc_core_init(&g_core, &cfg);
    n2_log("neo2-rc-spoof observer init; waiting for Bumblebee");
    int fd = open_bumblebee(NULL, 0);
    char devname[256] = "";
    if (fd >= 0) {
        /* name already logged; reopen not needed */
    }
    uint32_t last_state_log = 0, last_scan = 0, last_inject = 0;
    rc_state_t prev;
    memset(&prev, 0, sizeof prev);
    prev.mode = -1;
    while (g_run) {
        uint32_t now = mono_ms();
        if (access(N2_KILL, F_OK) == 0) {
            rc_core_set_kill(&g_core, 1);
        } else {
            rc_core_set_kill(&g_core, 0);
        }
        if (fd < 0 && now - last_scan >= 500) {
            last_scan = now;
            fd = open_bumblebee(devname, sizeof devname);
        }
        if (fd >= 0) {
            struct pollfd pfd = { .fd = fd, .events = POLLIN };
            int pr = poll(&pfd, 1, 0);
            if (pr < 0 || (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                n2_log("poll error/hangup; closing evdev");
                close(fd); fd = -1;
            }
        }
        if (fd >= 0) {
            struct input_event evs[32];
            ssize_t nr = read(fd, evs, sizeof evs);
            if (nr < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                n2_log("read error/ENODEV; closing evdev");
                close(fd); fd = -1;
            } else if (nr > 0) {
                int n = (int)(nr / (ssize_t)sizeof(struct input_event));
                for (int i = 0; i < n; i++) {
                    struct input_event *ev = &evs[i];
                    if (ev->type == EV_ABS) {
                        /* CH7/CH8 (ABS_THROTTLE/RUDDER) are the aux/dial inputs.
                         * Do NOT map SB (RC_AXIS_RZ) or stick axes to aux. */
                        if (ev->code == RC_AXIS_THROTTLE ||
                            ev->code == RC_AXIS_RUDDER) {
                            g_aux = rc_norm_centered(ev->value, 0.03f);
                        }
                        if (ev->code == RC_AXIS_RZ)
                            rc_core_set_abs(&g_core, ev->code, ev->value, now);
                        else if (ev->code != RC_AXIS_THROTTLE &&
                                 ev->code != RC_AXIS_RUDDER)
                            rc_core_set_abs(&g_core, ev->code, ev->value, now);
                    } else if (ev->type == EV_KEY) {
                        uint32_t m = key_to_mask((uint32_t)ev->code);
                        if (m) rc_core_set_key(&g_core, m, ev->value ? 1 : 0);
                    }
                }
            }
        }
        rc_core_set_link(&g_core, fd >= 0);
        rc_core_update(&g_core, now, &prev);
        prev.aux = prev.failsafe ? 0.0f : g_aux;
        /* log on change (~100 ms rate) or 1 s heartbeat */
        static rc_state_t last;
        static int have_last;
        static uint32_t last_heartbeat;
        int diff = !have_last ||
            last.mode != prev.mode || last.armed != prev.armed ||
            last.arm_switch != prev.arm_switch ||
            last.failsafe != prev.failsafe ||
            last.valid != prev.valid ||
            last.buttons != prev.buttons ||
            last.roll != prev.roll || last.pitch != prev.pitch ||
            last.throttle != prev.throttle || last.yaw != prev.yaw ||
            last.aux != prev.aux;
        int log_changed = diff && now - last_state_log >= 100;
        int log_beat = now - last_heartbeat >= 1000;
        if (log_changed || log_beat) {
            if (diff) last_state_log = now;
            if (log_beat) last_heartbeat = now;
            n2_log("st valid=%d fs=%d armed=%d sw=%d mode=%d "
                   "r=%.3f p=%.3f t=%.3f y=%.3f g=%.3f btn=%08x "
                   "inj=%lu err=%lu",
                   prev.valid, prev.failsafe, prev.armed, prev.arm_switch,
                   prev.mode, prev.roll, prev.pitch, prev.throttle, prev.yaw,
                   prev.aux, prev.buttons, g_inj_ok, g_inj_err);
            write_state_file(&prev);
            last = prev;
            have_last = 1;
        }

        if (spoof_active()) {
            force_identity(now);
            if (fd >= 0 && now - last_inject >= 20) {
                uint8_t payload[13];
                rc_build_stick_payload(&prev, payload);
                inject_stick(payload);
                if (!g_injected) n2_log("spoof injection started");
                g_injected = 1;
                last_inject = now;
            } else if (fd < 0 && g_injected) {
                /* HID link lost: send one neutral frame (throttle low), then
                 * stop injecting instead of churning SpecialManager forever. */
                rc_state_t zero;
                memset(&zero, 0, sizeof zero);
                zero.mode = prev.mode;
                uint8_t payload[13];
                rc_build_stick_payload(&zero, payload);
                inject_stick(payload);
                g_injected = 0;
                n2_log("HID lost; sent neutral and stopped injection");
            }
        } else if (g_injected) {
            /* Spoof disabled or rc-kill: send one neutral frame (throttle low). */
            rc_state_t zero;
            memset(&zero, 0, sizeof zero);
            zero.mode = prev.mode;
            uint8_t payload[13];
            rc_build_stick_payload(&zero, payload);
            inject_stick(payload);
            g_injected = 0;
            n2_log("spoof disabled; sent neutral");
        }
        usleep(5 * 1000);
    }
    if (fd >= 0) close(fd);
    n2_log("neo2-rc-spoof observer exit");
    return NULL;
}

static int mod_init(void)
{
    if (g_run) return 0;
    g_run = 1;
    if (pthread_create(&g_thread, NULL, worker, NULL) != 0) {
        g_run = 0;
        n2_log("pthread_create failed");
        return 1;
    }
    return 0;
}

static void mod_exit(void)
{
    g_run = 0;
}

static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb; (void)ud;
    n2_log("menu register requested (%s)", label ? label : "?");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "neo2-rc-spoof",
    .version = "0.2.0-sparrow",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_register_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}
