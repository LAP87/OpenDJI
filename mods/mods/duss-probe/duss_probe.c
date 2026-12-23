/*
 * mod_duss_probe — capture the WMS 0x510003 link-state event on the local
 * DUSS bus (original MIT code).
 *
 * wms_start_event creates a DUSS message-bus client and the link-state report
 * is duss_event_send(msg_id=0x510003, to_machine=0x0907, to_host=0). The
 * receiver dispatches through duss_event_handle_one() in libduml_frwk.so.
 * This mod inline-hooks that function with a forwarding trampoline, logs the
 * header and dumps the payload for 0x510003, then calls the original.
 *
 * Load it into the receiving host process with ODJI_DUSS_AUTOSTART=1:
 *   - N3: dji_sys via preload.dji_sys.list (loader + mods in /vendor, state in
 *     /data/local/tmp/odji).
 *   - G3 1400/1600: dji_glasses in the audited root-su UI session (loader +
 *     mod staged under /data/local/odji); stock dji_services cannot map-exec
 *     system_data_file mods.
 * Both symbols are exported by G3 libduml_frwk.so and their first 16 bytes are
 * non-PC-relative stack/setup instructions, so the copied prologue trampoline
 * is safe (symbol/offset independent; no hardcoded addresses).
 *
 * G2 (e3t_zv900, build 19109) STATIC check:
 *   - /system/lib64/libduml_frwk.so is ELF64/AArch64 and exports
 *     duss_event_handle_one (0xc1d74, 864 B) and duss_event_send (0xc43d8,
 *     28 B). The first 16 bytes of both are PC-relative-free, so the same
 *     16-byte branch/trampoline and LD_PRELOAD interposer apply unchanged.
 *   - Header layout is identical: msg_id u32@0, from_machine u16@4,
 *     from_host u16@6, attr u16@8, attr_ext u16@0xa, seq u16@0xc,
 *     reserved u16@0xe, len u32@0x10, payload@0x14 (20-byte header).
 *   - G2 caveat: 0x510003 is built by dji_lte push_link_report_info (service
 *     stopped by default on the pulled unit); G2 dji_wlm link-state sync
 *     builds 0x51000c in build 19109 and is not matched by dp_is_link_state.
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

#include "../../api.h"
#include "../../hookkit.h"

#define DP_LOG  odji_state_file("duss-probe.log")
#define DP_BIN  odji_state_file("duss-0x510003.bin")
#define DP_HDR  20
#define DP_MAX  0x4000

typedef struct {
    uint32_t msg_id;
    uint16_t from_machine, from_host, attr, seq;
    uint32_t len;
    const uint8_t *payload;
    uint32_t payload_len;
} dp_msg_t;

/* Pure parser (host-tested): 20-byte DUSS header + payload.
 * G2 build 19109 duss_event_send_v2 checks payload capacity as
 * (event_handle_buffer_size - 0x14), confirming the same 20-byte header. */
int dp_parse(const uint8_t *m, size_t n, dp_msg_t *out)
{
    if (!m || !out || n < DP_HDR) return -1;
    memset(out, 0, sizeof *out);
    memcpy(&out->msg_id, m, 4);
    memcpy(&out->from_machine, m + 4, 2);
    memcpy(&out->from_host, m + 6, 2);
    memcpy(&out->attr, m + 8, 2);
    memcpy(&out->seq, m + 0xc, 2);
    memcpy(&out->len, m + 0x10, 4);
    out->payload = m + DP_HDR;
    uint32_t avail = (uint32_t)(n - DP_HDR);
    out->payload_len = out->len < avail ? out->len : avail;
    return 0;
}

/* Pure helper (host-tested): is this a WMS link-state report? */
int dp_is_link_state(const dp_msg_t *m)
{
    return m && m->msg_id == 0x510003u;
}

#ifndef ODJI_DUSS_TEST
typedef int (*dp_handle_fn)(void *, void *);
typedef int (*dp_send_fn)(void *, void *);
static dp_handle_fn g_tramp;
static dp_send_fn g_send_tramp;
static volatile unsigned long g_seen;
static volatile unsigned long g_match;
static volatile int g_started;
static pthread_t g_thread;

static void dp_log(const char *fmt, ...)
{
    va_list ap;
    FILE *f = fopen(DP_LOG, "a");
    if (!f) return;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void dp_dump(const uint8_t *m, uint32_t total)
{
    FILE *f = fopen(DP_BIN, "wb");
    if (!f) return;
    fwrite(m, 1, total, f);
    fclose(f);
}

static void dp_capture(const char *where, void *msg)
{
    dp_msg_t m;
    if (dp_parse((const uint8_t *)msg, DP_MAX, &m) == 0) {
        __atomic_add_fetch(&g_seen, 1, __ATOMIC_RELAXED);
        if (dp_is_link_state(&m)) {
            __atomic_add_fetch(&g_match, 1, __ATOMIC_RELAXED);
            char hex[3 * 48 + 1];
            size_t hn = m.payload_len < 48 ? m.payload_len : 48;
            for (size_t i = 0; i < hn; i++)
                snprintf(hex + i * 3, 4, "%02x ", m.payload[i]);
            dp_log("%s 0x510003 from=%04x/%04x attr=%04x seq=%04x len=%u "
                   "payload[%zu]=%s", where, m.from_machine, m.from_host,
                   m.attr, m.seq, m.len, hn, hex);
            dp_dump((const uint8_t *)msg, DP_HDR + m.payload_len);
        } else if ((m.msg_id >> 16) == 0x51) {
            dp_log("%s 0x%08x from=%04x/%04x len=%u", where, m.msg_id,
                   m.from_machine, m.from_host, m.len);
        }
    }
}

/* LD_PRELOAD interposer fallback: in the dji_sys/dji_network domains the
 * inline patch is EACCES, but those processes call duss_event_send through
 * their PLT. This export catches that call, logs, and forwards to the real
 * library symbol. The G3 1400/1600 ABI returns int (w0). */
__attribute__((visibility("default")))
int duss_event_send(void *client, void *msg)
{
    dp_capture("send", msg);
    if (g_send_tramp)
        return g_send_tramp(client, msg);
    static dp_send_fn real;
    if (!real) *(void **)(&real) = dlsym(RTLD_NEXT, "duss_event_send");
    return real ? real(client, msg) : 0;
}

static int dp_hook(void *client, void *msg)
{
    dp_capture("recv", msg);
    return g_tramp ? g_tramp(client, msg) : 0;
}

static int dp_send_hook(void *client, void *msg)
{
    dp_capture("send", msg);
    return g_send_tramp ? g_send_tramp(client, msg) : 0;
}

static void *dp_worker(void *arg)
{
    (void)arg;
    static void *lib;
    for (int i = 0; i < 200; i++) {
        if (!lib) {
            /* Only resolve/load libduml_frwk when it is already mapped in the
             * host (dji_sys/dji_glasses); never pull the DUSS framework into
             * an unrelated preload carrier such as sh/cat. Use the library
             * handle (not RTLD_DEFAULT) so the preloaded interposer export
             * does not shadow the real library symbol. */
            FILE *mf = fopen("/proc/self/maps", "r");
            int mapped = 0;
            char line[512];
            if (mf) {
                while (fgets(line, sizeof line, mf))
                    if (strstr(line, "libduml_frwk.so")) { mapped = 1; break; }
                fclose(mf);
            }
            if (mapped)
                lib = odji_hk_resolve_lib("libduml_frwk.so",
                                          "/system/lib64/libduml_frwk.so");
        }
        void *recv = lib ? odji_hk_resolve(lib, "duss_event_handle_one")
                         : NULL;
        void *send = lib ? odji_hk_resolve(lib, "duss_event_send") : NULL;
        int ok = 0;
        if (recv && !g_tramp) {
            void *tr = odji_hk_install_forward(recv, (void *)dp_hook);
            if (tr) {
                g_tramp = (dp_handle_fn)tr;
                dp_log("hooked duss_event_handle_one @ %p tramp=%p",
                       recv, tr);
                ok++;
            } else {
                dp_log("hook failed recv @ %p: %s", recv, strerror(errno));
            }
        }
        if (send && !g_send_tramp) {
            void *tr = odji_hk_install_forward(send, (void *)dp_send_hook);
            if (tr) {
                g_send_tramp = (dp_send_fn)tr;
                dp_log("hooked duss_event_send @ %p tramp=%p", send, tr);
                ok++;
            } else {
                dp_log("hook failed send @ %p: %s", send, strerror(errno));
            }
        }
        if (ok && g_tramp && g_send_tramp) break;
        if (ok && !recv) break;   /* sender-only process */
        usleep(200 * 1000);
    }
    if (!g_tramp && !g_send_tramp) return NULL; /* no libduml_frwk here */
    while (g_started) {
        dp_log("stats seen=%lu match=%lu", g_seen, g_match);
        sleep(5);
    }
    return NULL;
}

static int dp_start(void)
{
    if (g_started) return 0;
    g_started = 1;
    dp_log("init");
    if (pthread_create(&g_thread, NULL, dp_worker, NULL) != 0) {
        g_started = 0;
        dp_log("pthread_create failed");
        return 1;
    }
    return 0;
}

static int mod_init(void) { return dp_start(); }
static void mod_exit(void) { g_started = 0; }

static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb; (void)ud;
    dp_log("menu register requested (%s)", label ? label : "?");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "duss-probe",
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

__attribute__((constructor)) static void dp_ctor(void)
{
    const char *a = getenv("ODJI_DUSS_AUTOSTART");
    if (a && a[0] == '1') dp_start();
}
#endif /* !ODJI_DUSS_TEST */
