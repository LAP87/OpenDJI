/*
 * mod_headtrack_probe — G2 (ZV900) head-tracking probe for the odji mod loader.
 *
 * Hooks duss_event_handle_one / duss_event_send in libduml_frwk.so and
 * records DUSS 0x15/0x02 (glass IMU status) samples and 0x15/0x08
 * (head-track condition) writes.
 *
 * 0x15/0x02 payload (from dji_sys:sys_event_cb_gls_imu_status):
 *   <int16 yaw, int16 pitch, uint8 mode> (5 bytes; mode 1/2 accepted)
 *
 * Outputs (under /data/local/tmp/odji/):
 *   headtrack-probe.log          text log: hook lines + first 16 samples/summary
 *   headtrack-0x150002.bin       packed records of every 0x15/0x02 sample:
 *                                <uint64 monotonic_ns, int16 yaw, int16 pitch, uint8 mode>
 *
 * Optional opt-in (only if the flag files exist, otherwise completely passive):
 *   headtrack-enable             after hooks attach, call
 *                                HeadTrackManager::updateHeadTrackStatus(true)
 *                                when libapp_util.so is loaded; otherwise send
 *                                a raw DUSS 0x15/0x08 type 2=1 event through the
 *                                captured DUSS client
 *   headtrack-enable-force       also send 0x15/0x08 condition types 3=1, 1=1
 *                                before type 2=1 (emulates link/motor support)
 *
 * Load into a process that owns the local DUSS host (dji_sys for 0x15/0x02 RX
 * and raw condition TX; dji_glasses for 0x15/0x08 TX via libapp_util).  No
 * firmware or /system writes.  MIT, original code.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>

#include "api.h"
#include "hookkit.h"

#define HT_LOG_PATH  "/data/local/tmp/odji/headtrack-probe.log"
#define HT_BIN_PATH  "/data/local/tmp/odji/headtrack-0x150002.bin"
#define HT_ENABLE_FLAG       "/data/local/tmp/odji/headtrack-enable"
#define HT_ENABLE_FORCE_FLAG "/data/local/tmp/odji/headtrack-enable-force"
#define HT_HDR 20
#define HT_MAX 0x4000

#define HT_MSG_GLASS_IMU 0x00150002u
#define HT_MSG_HT_COND   0x00150008u

typedef struct {
    uint32_t msg_id;
    uint16_t field4, field6;
    uint16_t attrib, seq;
    uint32_t len;
    const uint8_t *payload;
    uint32_t payload_len;
} ht_msg_t;

/* Pure parser (host-tested): 20-byte DUSS header + payload. */
int ht_parse(const uint8_t *m, size_t n, ht_msg_t *out)
{
    if (!m || !out || n < HT_HDR) return -1;
    memset(out, 0, sizeof *out);
    memcpy(&out->msg_id, m, 4);
    memcpy(&out->field4, m + 4, 2);
    memcpy(&out->field6, m + 6, 2);
    memcpy(&out->attrib, m + 8, 2);
    memcpy(&out->seq, m + 0xc, 2);
    memcpy(&out->len, m + 0x10, 4);
    out->payload = m + HT_HDR;
    uint32_t avail = (uint32_t)(n - HT_HDR);
    out->payload_len = out->len < avail ? out->len : avail;
    return 0;
}

int ht_is_glass_imu(const ht_msg_t *m)
{
    return m && m->msg_id == HT_MSG_GLASS_IMU;
}

int ht_is_ht_condition(const ht_msg_t *m)
{
    return m && m->msg_id == HT_MSG_HT_COND;
}

/* Pure decoder (host-tested). Returns 0 on a >=5-byte payload. */
int ht_decode_imu(const ht_msg_t *m, int16_t *yaw, int16_t *pitch, uint8_t *mode)
{
    if (!m || !m->payload || m->payload_len < 5) return -1;
    if (yaw) memcpy(yaw, m->payload, 2);
    if (pitch) memcpy(pitch, m->payload + 2, 2);
    if (mode) *mode = m->payload[4];
    return 0;
}

int ht_decode_condition(const ht_msg_t *m, uint8_t *type, uint8_t *value)
{
    if (!m || !m->payload || m->payload_len < 2) return -1;
    if (type) *type = m->payload[0];
    if (value) *value = m->payload[1];
    return 0;
}

/* Pure builder for a raw app->imu:2 condition event (host-tested). */
int ht_build_condition_event(uint8_t *out, size_t n, uint8_t type, uint8_t value)
{
    if (!out || n < HT_HDR + 2) return -1;
    memset(out, 0, HT_HDR + 2);
    uint16_t f6 = 0x1902;
    uint16_t attr = 0x0040;
    uint32_t len = 2;
    memcpy(out + 0, &(uint32_t){HT_MSG_HT_COND}, 4);
    memcpy(out + 6, &f6, 2);
    memcpy(out + 8, &attr, 2);
    memcpy(out + 0x10, &len, 4);
    out[HT_HDR] = type;
    out[HT_HDR + 1] = value;
    return HT_HDR + 2;
}

#ifndef ODJI_HT_TEST

typedef int (*ht_handle_fn)(void *, void *);
typedef unsigned long (*ht_send_fn)(void *, void *);
static ht_handle_fn g_tramp;
static ht_send_fn g_send_tramp;
static volatile unsigned long g_seen;
static volatile unsigned long g_match;
static volatile unsigned long g_cond;
static volatile int g_started;
static volatile int g_enable_sent;
static void *g_client;
static pthread_t g_thread;
static int g_log_fd = -1;
static int g_bin_fd = -1;

struct __attribute__((packed)) ht_record {
    uint64_t t_ns;
    int16_t yaw;
    int16_t pitch;
    uint8_t mode;
};

static void ht_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    int n;
    if (g_log_fd < 0) {
        g_log_fd = open(HT_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
        if (g_log_fd < 0) return;
    }
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof buf) n = (int)sizeof buf - 1;
    if (n > 0 && buf[n - 1] != '\n') buf[n++] = '\n';
    (void)!write(g_log_fd, buf, (size_t)n);
}

static void ht_capture(const char *where, void *msg)
{
    ht_msg_t m;
    if (ht_parse((const uint8_t *)msg, HT_MAX, &m) != 0) return;
    __atomic_add_fetch(&g_seen, 1, __ATOMIC_RELAXED);

    if (ht_is_glass_imu(&m)) {
        int16_t yaw = 0, pitch = 0;
        uint8_t mode = 0;
        if (ht_decode_imu(&m, &yaw, &pitch, &mode) != 0) return;
        unsigned long n = __atomic_add_fetch(&g_match, 1, __ATOMIC_RELAXED);
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint64_t t_ns = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
        if (g_bin_fd < 0) {
            g_bin_fd = open(HT_BIN_PATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
        }
        if (g_bin_fd >= 0) {
            struct ht_record rec = { .t_ns = t_ns, .yaw = yaw, .pitch = pitch, .mode = mode };
            (void)!write(g_bin_fd, &rec, sizeof rec);
        }
        if (n <= 16 || (n % 100) == 0) {
            ht_log("%s imu n=%lu t_ns=%llu yaw=%d pitch=%d mode=%u f4=%04x f6=%04x",
                   where, n, (unsigned long long)t_ns, yaw, pitch, mode,
                   m.field4, m.field6);
        }
        return;
    }

    if (ht_is_ht_condition(&m)) {
        uint8_t type = 0, value = 0;
        if (ht_decode_condition(&m, &type, &value) != 0) return;
        unsigned long n = __atomic_add_fetch(&g_cond, 1, __ATOMIC_RELAXED);
        if (n <= 16 || (n % 100) == 0) {
            ht_log("%s cond n=%lu type=%u value=%u f4=%04x f6=%04x attr=%04x",
                   where, n, type, value, m.field4, m.field6, m.attrib);
        }
    }
}

/* LD_PRELOAD fallback for the sender side (dji_glasses). */
__attribute__((visibility("default")))
unsigned long duss_event_send(void *client, void *msg)
{
    if (client) __atomic_store_n(&g_client, client, __ATOMIC_RELAXED);
    ht_capture("send", msg);
    if (g_send_tramp)
        return g_send_tramp(client, msg);
    static ht_send_fn real;
    if (!real) *(void **)(&real) = dlsym(RTLD_NEXT, "duss_event_send");
    return real ? real(client, msg) : 0;
}

static int ht_hook_recv(void *client, void *msg)
{
    if (client) __atomic_store_n(&g_client, client, __ATOMIC_RELAXED);
    ht_capture("recv", msg);
    return g_tramp ? g_tramp(client, msg) : 0;
}

static unsigned long ht_hook_send(void *client, void *msg)
{
    if (client) __atomic_store_n(&g_client, client, __ATOMIC_RELAXED);
    ht_capture("send", msg);
    return g_send_tramp ? g_send_tramp(client, msg) : 0;
}

static unsigned long ht_send_raw_condition(void *client, uint8_t type, uint8_t value)
{
    uint8_t ev[HT_HDR + 2];
    if (ht_build_condition_event(ev, sizeof ev, type, value) < 0) return (unsigned long)-1;
    unsigned long ret = g_send_tramp ? g_send_tramp(client, ev) : (unsigned long)-1;
    ht_log("enable: raw 0x15/0x08 type=%u value=%u client=%p ret=%lu",
           type, value, client, ret);
    return ret;
}

static void ht_maybe_enable(void)
{
    int force = access(HT_ENABLE_FORCE_FLAG, F_OK) == 0;
    int enable = access(HT_ENABLE_FLAG, F_OK) == 0;
    if (!force && !enable) {
        __atomic_store_n(&g_enable_sent, 0, __ATOMIC_RELAXED);
        return;
    }
    if (__atomic_load_n(&g_enable_sent, __ATOMIC_RELAXED)) return;

    void *lib = odji_hk_resolve_lib("libapp_util.so", "/system/lib64/libapp_util.so");
    if (lib) {
        void *(*get_instance)(void) =
            (void *(*)(void))odji_hk_resolve(lib, "_ZN16HeadTrackManager11getInstanceEv");
        void (*update_status)(void *, int) =
            (void (*)(void *, int))odji_hk_resolve(lib, "_ZN16HeadTrackManager21updateHeadTrackStatusEb");
        void (*send_cond)(void *, int, unsigned short) =
            (void (*)(void *, int, unsigned short))odji_hk_resolve(
                lib, "_ZN16HeadTrackManager26sendHeadTrackConditionToM7E27HEAD_TRACK_CONDITION_TYPE_Eh");
        if (get_instance && update_status) {
            void *inst = get_instance();
            if (force) {
                if (send_cond) {
                    send_cond(inst, 3, 1);
                    usleep(10000);
                    send_cond(inst, 1, 1);
                    usleep(10000);
                    ht_log("enable: sent force condition types 3=1, 1=1");
                } else {
                    ht_log("enable: sendHeadTrackConditionToM7 symbol missing");
                }
            }
            update_status(inst, 1);
            ht_log("enable: called updateHeadTrackStatus(true) inst=%p", inst);
            __atomic_store_n(&g_enable_sent, 1, __ATOMIC_RELAXED);
            return;
        }
    }

    void *client = __atomic_load_n(&g_client, __ATOMIC_RELAXED);
    if (!client || !g_send_tramp) {
        ht_log("enable: waiting for DUSS client (client=%p send_tramp=%p)", client, g_send_tramp);
        return;
    }
    if (force) {
        ht_send_raw_condition(client, 3, 1);
        usleep(10000);
        ht_send_raw_condition(client, 1, 1);
        usleep(10000);
    }
    ht_send_raw_condition(client, 2, 1);
    ht_log("enable: sent raw condition type 2=1 via DUSS client %p", client);
    __atomic_store_n(&g_enable_sent, 1, __ATOMIC_RELAXED);
}

static void *ht_worker(void *arg)
{
    (void)arg;
    for (int i = 0; i < 200; i++) {
        void *lib = odji_hk_resolve_lib("libduml_frwk.so",
                                        "/system/lib64/libduml_frwk.so");
        void *recv = lib ? odji_hk_resolve(lib, "duss_event_handle_one") : NULL;
        void *send = lib ? odji_hk_resolve(lib, "duss_event_send") : NULL;
        int ok = 0;
        if (recv && !g_tramp) {
            void *tr = odji_hk_install_forward(recv, (void *)ht_hook_recv);
            if (tr) {
                g_tramp = (ht_handle_fn)tr;
                ht_log("hooked duss_event_handle_one @ %p tramp=%p", recv, tr);
                ok++;
            } else {
                ht_log("hook failed recv @ %p: %s", recv, strerror(errno));
            }
        }
        if (send && !g_send_tramp) {
            void *tr = odji_hk_install_forward(send, (void *)ht_hook_send);
            if (tr) {
                g_send_tramp = (ht_send_fn)tr;
                ht_log("hooked duss_event_send @ %p tramp=%p", send, tr);
                ok++;
            } else {
                ht_log("hook failed send @ %p: %s", send, strerror(errno));
            }
        }
        if (ok && g_tramp && g_send_tramp) break;
        if (ok && !recv) break; /* sender-only process */
        usleep(200 * 1000);
    }
    usleep(500 * 1000);
    while (g_started) {
        ht_maybe_enable();
        for (int j = 0; j < 10 && g_started; j++) usleep(500 * 1000);
        ht_log("stats seen=%lu imu=%lu cond=%lu", g_seen, g_match, g_cond);
    }
    return NULL;
}

static int ht_start(void)
{
    if (g_started) return 0;
    g_started = 1;
    ht_log("init");
    if (pthread_create(&g_thread, NULL, ht_worker, NULL) != 0) {
        g_started = 0;
        ht_log("pthread_create failed");
        return 1;
    }
    return 0;
}

static int mod_init(void) { return ht_start(); }
static void mod_exit(void) { g_started = 0; }

static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb; (void)ud;
    ht_log("menu register requested (%s)", label ? label : "?");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "headtrack-probe",
    .version = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_register_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}

#endif /* !ODJI_HT_TEST */
