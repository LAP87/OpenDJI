/*
 * pigeon_iq_tx.c — Overlapped L1-LUT on-die FM_S8 discriminator + threaded
 * USB 3.0 bulk10 streamer on Pigeon AP0 (ARMv7 Cortex-A7 @ 800 MHz).
 *
 * Pipeline (bounded stream chunks, default 120 halves = 180 ms, max 600):
 *   1. Arms RTA7 CMD_STREAM (mb[2]=4, 15.36 MSPS) or CMD_STREAM_7M68 (mb[2]=6,
 *      7.68 MSPS 2x-decimated when passed "7m"/"--7m") so RTA7 captures contiguous
 *      1.5 ms IQ8 halves into the 128-slot ring at DDR 0x0F000000 without
 *      tripping the CP heartbeat watchdog.
 *   2. AP0 chases mb[8] (wr_seq) slot-by-slot in real time, burst-copies each
 *      half from uncached /dev/mem via ldmia/stmia, runs a 4-sample/iter direct
 *      64 KiB (u16 IQ8 -> u8 phase) LUT, and queues 92,160 B batches into an
 *      8-slot ring drained by a dedicated SYS_clone USB writer thread targeting
 *      /dev/usb-ffs/bulk10/ep2 (falls back to sync write if clone fails or
 *      --sync-usb is passed).
 *   3. Polls /tmp/pigeon_stop for clean exit and /tmp/pigeon_nf for CMD_SET_NF.
 *
 * Usage on Pigeon:
 *   /tmp/pigeon_iq_tx [halves_per_chunk|cont] [7m] [ch0|ch1|0xADDR] [wake]
 *                    [budget=N] [wakecont=MS] [wakecredit credits=N]
 *                    [nice=N] [wnice=N] [idlenap] [--sync-usb]
 *
 * `cont` programs a 0x7fffffff-half limit (requires the raised hook limit);
 * with `budget=N` and `wake`, a 10 ms wake continuation is enabled by default.
 * `wakecredit credits=N` bounds the local_cmd wake frames in flight and
 * returns credits from the hook's wake-entry counter (mb[28]); ACK bytes are
 * parsed across read boundaries for wake-latency telemetry only.
 */

#include "fm_s8_ap.h"

typedef signed char i8;
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;

#define SYS_exit          1
#define SYS_read          3
#define SYS_write         4
#define SYS_open          5
#define SYS_close         6
#define SYS_ioctl         54
#define SYS_clone         120
#define SYS_nanosleep     162
#define SYS_mmap2         192
#define SYS_futex         240
#define SYS_sched_yield   158
#define SYS_exit_group    248
#define SYS_clock_gettime 263
#define SYS_setpriority   97

#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_NONBLOCK 04000
#define O_SYNC     04010000
#define PROT_RW    3
#define MAP_SHARED 1
#define CLOCK_MONOTONIC 1

#define CLONE_THREAD_FLAGS 0x00050F00U /* VM|FS|FILES|SIGHAND|THREAD|SYSVSEM */
#define FUTEX_WAIT_PRIVATE 128U
#define FUTEX_WAKE_PRIVATE 129U

#define MB_PHYS         0x0F800000U
#define MB_SIZE         0x00001000U
#define RING_PHYS       0x0F000000U
#define RING_SIZE       0x005A0000U
#define RING_SLOTS      128U
#define HALF_SAMPS_15M  23040U
#define HALF_IQ8_15M    46080U
#define HALF_FMS8_15M   23040U
#define HALF_SAMPS_7M   11520U
#define HALF_IQ8_7M     23040U
#define HALF_FMS8_7M    11520U
#define MB_MAGIC        0x50494732U
#define CMD_STREAM      4U
#define CMD_SET_NF      5U
#define CMD_STREAM_7M68 6U
#define SRC_CH0         0xFAD40000U
#define SRC_CH1         0xFAD9A000U

#define USB_BATCH_BYTES 92160U
#define USB_RING_SLOTS  4U

struct timespec { i32 tv_sec; i32 tv_nsec; };

static inline i32 sc1(i32 n, i32 a0) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory");
    return r0;
}

static inline i32 sc2(i32 n, i32 a0, i32 a1) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1) : "memory");
    return r0;
}

static inline i32 sc3(i32 n, i32 a0, i32 a1, i32 a2) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
    return r0;
}

static inline i32 sc4(i32 n, i32 a0, i32 a1, i32 a2, i32 a3) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    register i32 r3 __asm__("r3") = a3;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3) : "memory");
    return r0;
}

static inline i32 sc6(i32 n, i32 a0, i32 a1, i32 a2, i32 a3, i32 a4, i32 a5) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    register i32 r3 __asm__("r3") = a3;
    register i32 r4 __asm__("r4") = a4;
    register i32 r5 __asm__("r5") = a5;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}

static int streq(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}

static int starts_with(const char *a, const char *b) {
    while (*b) { if (*a++ != *b++) return 0; }
    return 1;
}

static u32 parse_u32_auto(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        for (;;) {
            char c = *s++;
            if (c >= '0' && c <= '9') v = (v << 4) | (u32)(c - '0');
            else if (c >= 'a' && c <= 'f') v = (v << 4) | (u32)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v = (v << 4) | (u32)(c - 'A' + 10);
            else break;
        }
        return v;
    }
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}

static i32 parse_i32_auto(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    u32 v = parse_u32_auto(s);
    return neg ? -(i32)v : (i32)v;
}

static u8  g_phase_lut[65536];
static u32 g_iq_cached[HALF_IQ8_15M / 4U];
static i8  g_usb_ring[USB_RING_SLOTS][USB_BATCH_BYTES] __attribute__((aligned(64)));
static u32 g_usb_ring_len[USB_RING_SLOTS];
/* Duplicate-half guard: the RXDFE/hook path can repeat the exact previous
 * 1.5 ms half (same phase samples, only sample 0 differs because prev_ph rolls
 * over the half boundary).  Re-emitting it stretches fields by 1.5 ms and
 * causes tearing/stutter.  Compare each converted half against the last
 * emitted one and skip exact repeats before USB. */
static i8  g_prev_phase[HALF_FMS8_15M] __attribute__((aligned(4)));
static u32 g_prev_phase_bytes;
static u32 g_prev_phase_valid;
static u32 g_dup_halves;
/* Most 1.5 ms halves waiting in the hook ring at once in this log window.
 * The sender only skips ahead above 100 (150 ms), so a backlog below that
 * is carried as latency with ovr=0; this is the one place it shows. */
static u32 g_backlog_max;
static u32 g_last_hook_tick;
static u32 g_last_total_wait;

static u32 g_usb_wr __attribute__((aligned(64)));
static u32 g_usb_rd __attribute__((aligned(64)));
static u32 g_usb_stop;
static u32 g_usb_err;
static u32 g_usb_done;
static u32 g_usb_sleeping;
static u32 g_usb_writer_us;
static int g_poll_spin;
static int g_writer_nice;
static int g_writer_nice_set;
static i32 g_usb_fd = -1;
static u8  g_usb_stack[16384] __attribute__((aligned(16)));

static void init_phase_lut(void) {
    for (i32 iq = -128; iq < 128; iq++) {
        u32 hi = ((u32)(iq & 0xFF)) << 8;
        u32 ay = (u32)(iq < 0 ? -iq : iq);
        for (i32 ii = -128; ii < 128; ii++) {
            u32 lo = (u32)(ii & 0xFF);
            u32 ax = (u32)(ii < 0 ? -ii : ii);
            u8 ph;
            if ((ax | ay) == 0U) {
                ph = 0U;
            } else {
                u32 a;
                if (ay <= ax) {
                    u32 r = ((ay << 8) + (ax >> 1)) / ax;
                    if (r > 255U) r = 255U;
                    a = odji_atan_q8[r];
                } else {
                    u32 r = ((ax << 8) + (ay >> 1)) / ay;
                    if (r > 255U) r = 255U;
                    a = 64U - odji_atan_q8[r];
                }
                if (ii < 0) a = 128U - a;
                if (iq < 0) a = (256U - a) & 0xFFU;
                ph = (u8)a;
            }
            g_phase_lut[hi | lo] = ph;
        }
    }
}

__attribute__((naked))
static void burst_copy_46k(const u32 *src, u32 *dst) {
    (void)src; (void)dst;
    __asm__ volatile(
        "push {r4-r10, lr}\n"
        "mov  r2, #1440\n"
        "1:\n"
        "ldmia r0!, {r3-r10}\n"
        "stmia r1!, {r3-r10}\n"
        "subs  r2, r2, #1\n"
        "bne   1b\n"
        "pop  {r4-r10, pc}\n"
    );
}

__attribute__((naked))
static void burst_copy_23k(const u32 *src, u32 *dst) {
    (void)src; (void)dst;
    __asm__ volatile(
        "push {r4-r10, lr}\n"
        "mov  r2, #720\n"
        "1:\n"
        "ldmia r0!, {r3-r10}\n"
        "stmia r1!, {r3-r10}\n"
        "subs  r2, r2, #1\n"
        "bne   1b\n"
        "pop  {r4-r10, pc}\n"
    );
}

static inline u32 now_us(void) {
    struct timespec ts = {0, 0};
    sc2(SYS_clock_gettime, CLOCK_MONOTONIC, (i32)&ts);
    return (u32)ts.tv_sec * 1000000U + (u32)(ts.tv_nsec / 1000);
}

static inline void futex_wait(u32 *addr, u32 expected) {
    sc4(SYS_futex, (i32)addr, (i32)FUTEX_WAIT_PRIVATE, (i32)expected, 0);
}

static inline void futex_wake(u32 *addr, u32 count) {
    sc4(SYS_futex, (i32)addr, (i32)FUTEX_WAKE_PRIVATE, (i32)count, 0);
}

static int stop_file_exists(void) {
    i32 sfd = sc3(SYS_open, (i32)"/tmp/pigeon_stop", O_RDONLY, 0);
    if (sfd >= 0) { sc1(SYS_close, sfd); return 1; }
    return 0;
}

static u32 g_wake_err;
static u32 g_wake_pending;
static u32 g_wake_credit_target = 4U;
static u32 g_wake_last_ack_us;
static u32 g_wake_last_progress_us;
static u32 g_wake_last_credit_us;
static u32 g_wake_resyncs;
static u32 g_wake_send_us[64];
static u32 g_wake_sent_n;
static u32 g_wake_acked_n;
static u32 g_wake_wc_base;
static u32 g_wake_last_wc;
static u32 g_wake_last_sc;
static u32 g_wake_reclaim;
static u32 g_wake_ack_state;
static u32 g_wlat_max_us;
static u32 g_wlat_sum_us;
static u32 g_wlat_n;
static u32 g_wake_write_us;
static u8 g_wake_drain_buf[1024];
static int g_wake_credit_enabled;
static i32 g_wake_fd = -1;
/* Wake the CP DMI_10_TX task after a chunk rearm.  This task is the hook
 * caller (0x10078674), blocked in its message queue when the chunk ends.
 * Set-1 commands are ACKed back to task 0x87 (DMI_10_TX); id 0x2e is the
 * log-only SET_ANALOG_MODE stub (no RF/TX side effects).  The 0x0d query is
 * log-only and produces no ACK, so it cannot wake the hook task.
 *
 * Keep the local_cmd descriptor open across chunks: open+close cost ~19 ms
 * per chunk, leaving a gap between 180 ms hook chunks that made the host
 * demod see discontinuities.  Drain stale replies only when poll(2) reports
 * data ready; a bare O_NONBLOCK read on this node still blocks ~700 ms while
 * waiting for a CP reply. */
static void cp_wake_stream(void) {
    if (g_wake_fd < 0) {
        g_wake_fd = sc3(SYS_open, (i32)"/dev/dmi_msg_local_cmd", O_RDWR | O_NONBLOCK, 0);
        if (g_wake_fd < 0) { g_wake_err++; return; }
    }
    i32 fd = g_wake_fd;
    char drain[128];
    struct { i32 fd; short events; short revents; } pfd;
    for (i32 i = 0; i < 16; i++) {
        pfd.fd = fd; pfd.events = 1; pfd.revents = 0; /* POLLIN */
        i32 pr = sc3(168, (i32)&pfd, 1, 0);           /* poll(fd, 1, 0) */
        if (pr <= 0 || !(pfd.revents & 1)) break;
        i32 r = sc3(SYS_read, fd, (i32)drain, (i32)sizeof(drain));
        if (r <= 0) break;
    }
    static const u8 wake_frame[7] = { 0xCE, 0xFA, 0xED, 0xFE, 0x01, 0x40, 0x2E };
    i32 wr = sc3(SYS_write, fd, (i32)wake_frame, 7);
    if (wr != 7) g_wake_err++;
}

/* Bounded wake-credit pacing for continuous mode.  Each 7-byte wake frame
 * makes CP's DMI_10_TX run one budgeted hook call and return one 8-byte ACK
 * frame (CE FA ED FE 02 40 2E 00).  Keeping at most `credits` wake frames
 * outstanding feeds DMI_10_TX continuously without letting its message queue
 * grow without bound (which reset Pigeon in earlier wakecont tests).  Credit
 * return is derived from the hook's wake-entry counter (mb[28]), not from
 * ACK packets: a split or dropped local_cmd reply must not strand a credit
 * slot and collapse streaming to stock-only wake traffic. */
static const u8 wake_ack_pat[8] = {
    0xCE, 0xFA, 0xED, 0xFE, 0x02, 0x40, 0x2E, 0x00
};

static u32 wake_ack_scan(const u8 *b, i32 r) {
    u32 n = 0U;
    u32 k = g_wake_ack_state;
    for (i32 i = 0; i < r; i++) {
        u8 c = b[i];
        if (c == wake_ack_pat[k]) {
            k++;
            if (k == 8U) { n++; k = 0U; }
        } else {
            k = (c == wake_ack_pat[0]) ? 1U : 0U;
        }
    }
    g_wake_ack_state = k;
    return n;
}

static void cp_wake_send_credit(void) {
    if (g_wake_fd < 0) {
        g_wake_fd = sc3(SYS_open, (i32)"/dev/dmi_msg_local_cmd", O_RDWR | O_NONBLOCK, 0);
        if (g_wake_fd < 0) { g_wake_err++; return; }
    }
    static const u8 wake_frame[7] = { 0xCE, 0xFA, 0xED, 0xFE, 0x01, 0x40, 0x2E };
    u32 t0 = now_us();
    i32 wr = sc3(SYS_write, g_wake_fd, (i32)wake_frame, 7);
    g_wake_write_us += now_us() - t0;
    if (wr == 7) {
        g_wake_send_us[g_wake_sent_n & 63U] = t0;
        g_wake_sent_n++;
        g_wake_pending++;
    } else g_wake_err++;
}

static void cp_wake_drain_credit(void) {
    if (g_wake_fd < 0) return;
    for (i32 i = 0; i < 64; i++) {
        struct { i32 fd; short events; short revents; } pfd;
        pfd.fd = g_wake_fd; pfd.events = 1; pfd.revents = 0;
        i32 pr = sc3(168, (i32)&pfd, 1, 0);
        if (pr <= 0 || !(pfd.revents & 1)) break;
        i32 r = sc3(SYS_read, g_wake_fd, (i32)g_wake_drain_buf, (i32)sizeof(g_wake_drain_buf));
        if (r <= 0) break;
        u32 nn = wake_ack_scan(g_wake_drain_buf, r);
        if (nn > 0U) {
            u32 ak = now_us();
            for (u32 i = 0U; i < nn; i++) {
                if (g_wake_acked_n < g_wake_sent_n) {
                    u32 ts = g_wake_send_us[g_wake_acked_n & 63U];
                    u32 lat = ak - ts;
                    if (lat > g_wlat_max_us) g_wlat_max_us = lat;
                    g_wlat_sum_us += lat;
                    g_wlat_n++;
                    g_wake_acked_n++;
                }
            }
            g_wake_last_ack_us = ak;
        }
    }
}

static void cp_wake_credit_step(volatile u32 *mb, unsigned target) {
    cp_wake_drain_credit();
    u32 now = now_us();
    u32 wc = mb[28] - g_wake_wc_base;
    if (wc > g_wake_sent_n) {
        /* Wake entries from before the quiesce reset or an unexpected 0x2E
         * message: rebase so the hook can never return more credits than were
         * sent. */
        g_wake_wc_base += wc - g_wake_sent_n;
        wc = g_wake_sent_n;
    }
    u32 sc = mb[29];
    /* Either signal can advance a credit: the hook wake-entry counter
     * survives lost ACKs, and parsed ACKs cover a missed is_wake detect. */
    u32 done = (g_wake_acked_n > wc) ? g_wake_acked_n : wc;
    if (done > g_wake_sent_n) done = g_wake_sent_n;
    if (done != g_wake_last_wc) {
        g_wake_last_wc = done;
        g_wake_last_credit_us = now;
        g_wake_last_sc = sc;
    }
    u32 returned = done + g_wake_reclaim;
    if (returned > g_wake_sent_n) returned = g_wake_sent_n;
    u32 pending = g_wake_sent_n - returned;
    /* Safety net for a wake message lost inside CP (mb[28] never counts it).
     * Reclaim at most one credit per second, and only while non-wake
     * DMI_10_TX hook calls advanced over that whole second: a transient CP
     * stall or a stalled hook must not inflate the message queue depth. */
    if (pending >= target &&
        (u32)(now - g_wake_last_credit_us) > 1000000U &&
        sc != g_wake_last_sc && g_wake_reclaim < target) {
        g_wake_reclaim++;
        g_wake_resyncs++;
        g_wake_last_credit_us = now;
        g_wake_last_sc = sc;
        returned = done + g_wake_reclaim;
        if (returned > g_wake_sent_n) returned = g_wake_sent_n;
        pending = g_wake_sent_n - returned;
    }
    g_wake_pending = pending;
    unsigned guard = 0U;
    while (g_wake_pending < target && guard++ < 16U) {
        cp_wake_send_credit();
    }
}

static void log_str_err(const char *s) {
    u32 n = 0; while (s[n]) n++;
    sc3(SYS_write, 2, (i32)s, (i32)n);
}

static void log_u32_err(u32 v) {
    char b[12], t[12]; int i = 0, k = 0;
    if (v == 0) { b[i++] = '0'; }
    else {
        while (v > 0) { t[k++] = (char)('0' + (v % 10U)); v /= 10U; }
        while (k > 0) b[i++] = t[--k];
    }
    sc3(SYS_write, 2, (i32)b, i);
}

static void log_i32_err(i32 v) {
    if (v < 0) {
        log_str_err("-");
        log_u32_err((u32)(-v));
    } else {
        log_u32_err((u32)v);
    }
}

/* IQ8 magnitude below 30 % of the half's peak component is treated as the
 * clipped FM sync tip.  The Pigeon RXDFE 10 MHz channel filter attenuates the
 * most-negative sync-tip deviation (~5 MHz below blanking), leaving near-zero
 * IQ samples whose atan2 phase is pure noise.  The host FM-S8 demod therefore
 * loses H-sync pulses even though active video and blanking are clean.  When
 * the sample is low-amplitude, extrapolate the absolute phase with a fixed
 * negative phase step (-110 Q8 units, about -2.72 rad/sample) so the host sees
 * a well-formed sync pulse.  The threshold is relative to each half's peak so
 * the hook's per-half auto-shift tier changes do not move it. */
#define SYNC_AMP_NUM  3U
#define SYNC_AMP_DEN  10U
#define SYNC_REF_MIN  16U
#define SYNC_DIFF_Q8  146U  /* (u8)(-110): 146 == -110 phase-diff code */
/* The C5/G2 R1 sync tip sits well inside the +-5 MHz channel (-3.7 MHz from
 * the carrier).  Rewriting low-envelope samples with a synthetic sync ramp
 * misfires on the RXDFE DC notch near 0 Hz deviation (about 28 IRE, the red
 * bar / gray step 1) and paints black zebra stripes over valid video, so keep
 * the phase LUT path unconditional. */
#define IQ_TX_SYNC_REPAIR 0U

static inline u32 iq8_abs(u32 b) {
    b &= 0xFFU;
    return (b & 0x80U) ? (256U - b) : b;
}

static inline u32 lut_or_sync(const u8 *lut, u32 iq16, u32 *prev,
                              u32 *in_drop, u32 thr, u32 use_sync) {
    u32 p;
    if (use_sync) {
        u32 ai = iq8_abs(iq16);
        u32 aq = iq8_abs(iq16 >> 8);
        if (ai < thr && aq < thr) {
            *in_drop = 1U;
            p = (*prev + SYNC_DIFF_Q8) & 0xFFU;
        } else {
            p = lut[iq16];
            if (*in_drop) {
                /* Rising edge out of a clipped sync tip: do not
                 * difference the real phase against the synthetic ramp
                 * (that produced a random +/-pi click on every line). */
                *prev = p;
                *in_drop = 0U;
                return SYNC_DIFF_Q8;
            }
        }
    } else {
        p = lut[iq16];
        *in_drop = 0U;
    }
    u32 d = (p - *prev) & 0xFFU;
    *prev = p;
    return d;
}

static void convert_half_to_fms8(const u32 *uncached_iq32, i8 *dst_fms8,
                                 u32 half_samps, int is_7m,
                                 u32 *prev_ph,
                                 u32 *copy_us, u32 *lut_us) {
    u32 t0 = now_us();
    if (is_7m) burst_copy_23k(uncached_iq32, g_iq_cached);
    else       burst_copy_46k(uncached_iq32, g_iq_cached);
    u32 t1 = now_us();

    const u32 *iq32 = g_iq_cached;
    u32 *dst32 = (u32 *)dst_fms8;
    const u8 *lut = g_phase_lut;
    u32 prev = *prev_ph;
    u32 in_drop = 0U;
    u32 n4 = half_samps >> 2;

    u32 ref = 0U;
    u32 nwords = half_samps >> 1;
    for (u32 w = 0U; w < nwords; w += 8U) {
        u32 ww = iq32[w];
        u32 a;
        a = iq8_abs(ww);       if (a > ref) ref = a;
        a = iq8_abs(ww >> 8);  if (a > ref) ref = a;
        a = iq8_abs(ww >> 16); if (a > ref) ref = a;
        a = iq8_abs(ww >> 24); if (a > ref) ref = a;
    }
    u32 use_sync = (IQ_TX_SYNC_REPAIR && ref >= SYNC_REF_MIN) ? 1U : 0U;
    u32 thr = (ref * SYNC_AMP_NUM) / SYNC_AMP_DEN;

    for (u32 i = 0; i < n4; i++) {
        u32 w0 = iq32[i * 2U];
        u32 w1 = iq32[i * 2U + 1U];
        u32 d0 = lut_or_sync(lut, w0 & 0xFFFFU, &prev, &in_drop, thr, use_sync);
        u32 d1 = lut_or_sync(lut, w0 >> 16,    &prev, &in_drop, thr, use_sync);
        u32 d2 = lut_or_sync(lut, w1 & 0xFFFFU, &prev, &in_drop, thr, use_sync);
        u32 d3 = lut_or_sync(lut, w1 >> 16,    &prev, &in_drop, thr, use_sync);
        dst32[i] = d0 | (d1 << 8) | (d2 << 16) | (d3 << 24);
    }
    *prev_ph = prev;
    u32 t2 = now_us();

    *copy_us += (t1 - t0);
    *lut_us  += (t2 - t1);
}

static int phase_half_is_dup_and_save(const i8 *half, u32 len) {
    const u32 n = len >> 2;
    const u32 *cur = (const u32 *)half;
    u32 *prev = (u32 *)g_prev_phase;
    int same = (g_prev_phase_valid && g_prev_phase_bytes == len && n > 0U);
    if (same) {
        /* Byte 0 is the phase difference against the previous half's last
         * sample and legitimately differs for a repeated half; samples 1..end
         * are identical for an exact repeat.  Little-endian ARM puts bytes
         * 1..3 in bits 8..31 of word 0. */
        if ((cur[0] & 0xFFFFFF00U) != (prev[0] & 0xFFFFFF00U)) {
            same = 0;
        } else {
            for (u32 i = 1U; i < n; i++) {
                if (cur[i] != prev[i]) { same = 0; break; }
            }
        }
    }
    if (!same) {
        for (u32 i = 0U; i < n; i++) prev[i] = cur[i];
        g_prev_phase_bytes = len;
        g_prev_phase_valid = 1U;
        return 0;
    }
    return 1;
}

static i32 write_all_usb(i32 ufd, const i8 *buf, u32 total, u32 *usb_us) {
    if (total == 0U) return 0;
    u32 t0 = now_us();
    u32 done = 0U;
    while (done < total) {
        i32 wr = sc3(SYS_write, ufd, (i32)(buf + done), (i32)(total - done));
        if (wr <= 0) return wr;
        done += (u32)wr;
    }
    *usb_us += (now_us() - t0);
    return (i32)done;
}

static __attribute__((used, noreturn)) void usb_writer_entry(void) {
    if (g_writer_nice_set)
        sc3(SYS_setpriority, 0, 0, g_writer_nice);
    for (;;) {
        u32 rd = __atomic_load_n(&g_usb_rd, __ATOMIC_RELAXED);
        u32 wr = __atomic_load_n(&g_usb_wr, __ATOMIC_ACQUIRE);
        if (rd == wr) {
            if (__atomic_load_n(&g_usb_stop, __ATOMIC_ACQUIRE)) break;
            __atomic_store_n(&g_usb_sleeping, 1U, __ATOMIC_SEQ_CST);
            wr = __atomic_load_n(&g_usb_wr, __ATOMIC_ACQUIRE);
            if (rd == wr && !__atomic_load_n(&g_usb_stop, __ATOMIC_ACQUIRE)) {
                futex_wait(&g_usb_wr, rd);
            }
            __atomic_store_n(&g_usb_sleeping, 0U, __ATOMIC_RELAXED);
            continue;
        }
        u32 slot = rd & (USB_RING_SLOTS - 1U);
        u32 len = g_usb_ring_len[slot];
        u32 wus = 0U;
        if (write_all_usb(g_usb_fd, g_usb_ring[slot], len, &wus) <= 0) {
            __atomic_store_n(&g_usb_err, 1U, __ATOMIC_RELEASE);
            break;
        }
        __atomic_fetch_add(&g_usb_writer_us, wus, __ATOMIC_RELAXED);
        __atomic_store_n(&g_usb_rd, rd + 1U, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&g_usb_done, 1U, __ATOMIC_RELEASE);
    sc1(SYS_exit, 0);
    __builtin_unreachable();
}

__attribute__((naked))
static i32 spawn_usb_writer(u32 flags, void *stack_top) {
    (void)flags; (void)stack_top;
    __asm__ volatile(
        "mov r7, #120\n"
        "svc #0\n"
        "cmp r0, #0\n"
        "beq usb_writer_entry\n"
        "bx  lr\n"
    );
}

static i32 acquire_usb_slot(int threaded, u32 *slot_out, u32 *wait_us) {
    if (!threaded) {
        *slot_out = 0U;
        return 0;
    }
    if (__atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) return -1;
    u32 wr = __atomic_load_n(&g_usb_wr, __ATOMIC_RELAXED);
    u32 rd = __atomic_load_n(&g_usb_rd, __ATOMIC_ACQUIRE);
    if ((wr - rd) >= USB_RING_SLOTS) {
        u32 t0 = now_us();
        struct timespec ts = {0, 200000};
        while ((wr - rd) >= USB_RING_SLOTS) {
            if (__atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) return -1;
            /* Do not feed more CP wake credits while the USB writer is
             * backpressured.  Each credit lets RTA7 produce up to another
             * budgeted hook chunk; feeding them here grew the RTA7 ring past
             * 100 halves while the AP0 loop was blocked on USB, and the
             * resulting catch-up burst overflowed the host phase ring and
             * dropped halves (ovr / capture gaps). */
            if (g_poll_spin) sc1(SYS_sched_yield, 0);
            else sc2(SYS_nanosleep, (i32)&ts, 0);
            rd = __atomic_load_n(&g_usb_rd, __ATOMIC_ACQUIRE);
        }
        *wait_us += (now_us() - t0);
    }
    *slot_out = wr & (USB_RING_SLOTS - 1U);
    return 0;
}

static i32 submit_usb_batch(int threaded, i32 ufd, u32 slot, u32 n_halves,
                            u32 half_fms8_b, u32 *usb_us) {
    if (n_halves == 0U) return 0;
    u32 total = n_halves * half_fms8_b;
    if (!threaded) {
        return write_all_usb(ufd, g_usb_ring[0], total, usb_us);
    }
    if (__atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) return -1;
    g_usb_ring_len[slot] = total;
    u32 next_wr = __atomic_load_n(&g_usb_wr, __ATOMIC_RELAXED) + 1U;
    __atomic_store_n(&g_usb_wr, next_wr, __ATOMIC_RELEASE);
    if (__atomic_load_n(&g_usb_sleeping, __ATOMIC_SEQ_CST)) {
        futex_wake(&g_usb_wr, 1U);
    }
    return (i32)total;
}

static void stop_usb_writer(int threaded) {
    if (!threaded) return;
    __atomic_store_n(&g_usb_stop, 1U, __ATOMIC_RELEASE);
    futex_wake(&g_usb_wr, 1U);
    struct timespec ts = {0, 1000000};
    for (int i = 0; i < 200; i++) {
        if (__atomic_load_n(&g_usb_done, __ATOMIC_ACQUIRE)) break;
        sc2(SYS_nanosleep, (i32)&ts, 0);
    }
}

static void maybe_apply_nf(volatile u32 *mb, u32 *cur_nf) {
    i32 nfd = sc3(SYS_open, (i32)"/tmp/pigeon_nf", O_RDONLY, 0);
    if (nfd < 0) return;
    char buf[32];
    i32 n = sc3(SYS_read, nfd, (i32)buf, (i32)(sizeof(buf) - 1U));
    sc1(SYS_close, nfd);
    if (n <= 0) return;
    buf[n] = '\0';
    u32 nf = parse_u32_auto(buf);
    if (nf < 0x08ECU || nf > 0x0ADFU || nf == *cur_nf) return;

    mb[3] = nf;
    mb[4] = 0U;
    mb[5] = 0U;
    __asm__ volatile("dsb sy" ::: "memory");
    mb[2] = CMD_SET_NF;
    __asm__ volatile("dsb sy" ::: "memory");
    struct timespec ts = {0, 1000000};
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        if (mb[2] == 0U) { ok = 1; break; }
        sc2(SYS_nanosleep, (i32)&ts, 0);
    }
    if (ok) {
        *cur_nf = nf;
        log_str_err("[pigeon_iq_tx] set_nf="); log_u32_err(nf);
        log_str_err(" faults="); log_u32_err(mb[5]);
        log_str_err(" mb9="); log_u32_err(mb[9]);
        log_str_err("\n");
    } else {
        mb[2] = 0U;
        log_str_err("[pigeon_iq_tx] set_nf timeout\n");
    }
}

static void emit_tx_log(u32 sent_halves, u32 out_half_b, u32 overruns,
                        volatile u32 *mb, u32 acc_gap, u32 acc_copy,
                        u32 acc_lut, u32 acc_usb, u32 acc_wake, int use_wake,
                        u32 *last_wr_us, int threaded, u32 *win_t0) {
    u32 now = now_us();
    u32 dt_ms = (now - *win_t0) / 1000U;
    if (dt_ms == 0U) dt_ms = 1U;
    u32 kbps = (sent_halves * out_half_b) / dt_ms;
    log_str_err("[pigeon_iq_tx] halves="); log_u32_err(sent_halves);
    log_str_err(" dt_ms="); log_u32_err(dt_ms);
    log_str_err(" kBps="); log_u32_err(kbps);
    log_str_err(" ovr="); log_u32_err(overruns);
    log_str_err(" sh="); log_i32_err((i32)mb[10]);
    log_str_err(" to="); log_u32_err(mb[7]);
    log_str_err(" pk="); log_u32_err(mb[11]);
    log_str_err(" zw="); log_u32_err(mb[12]);
    log_str_err(" zf="); log_u32_err(mb[13]);
    log_str_err(" zi="); log_u32_err(mb[14]);
    log_str_err(" tor="); log_u32_err(mb[23]);
    log_str_err(" rs="); log_u32_err(mb[24]);
    log_str_err(" wc="); log_u32_err(mb[28]);
    log_str_err(" sc="); log_u32_err(mb[29]);
    log_str_err(" zfw="); log_u32_err(mb[30]);
    log_str_err(" zfs="); log_u32_err(mb[31]);
    log_str_err(" wp="); log_u32_err(g_wake_pending);
    log_str_err(" wrs="); log_u32_err(g_wake_resyncs);
    log_str_err(" wlm="); log_u32_err(g_wlat_max_us);
    log_str_err(" wla="); log_u32_err(g_wlat_n ? (g_wlat_sum_us / g_wlat_n) : 0U);
    log_str_err(" ww="); log_u32_err(g_wake_write_us);
    g_wlat_max_us = 0U; g_wlat_sum_us = 0U; g_wlat_n = 0U; g_wake_write_us = 0U;
    log_str_err(" dup="); log_u32_err(g_dup_halves);
    log_str_err(" bk="); log_u32_err(g_backlog_max);
    g_backlog_max = 0U;
    {
        u32 ht = mb[0] - g_last_hook_tick;
        u32 wt = mb[6] - g_last_total_wait;
        g_last_hook_tick = mb[0];
        g_last_total_wait = mb[6];
        log_str_err(" ht="); log_u32_err(ht);
        log_str_err(" wt="); log_u32_err(wt);
    }
    log_str_err(" gap_ms="); log_u32_err(acc_gap / 1000U);
    log_str_err(" copy_ms="); log_u32_err(acc_copy / 1000U);
    log_str_err(" lut_ms="); log_u32_err(acc_lut / 1000U);
    log_str_err(" wake_ms="); log_u32_err(acc_wake / 1000U);
    if (threaded) {
        u32 wr_us = __atomic_load_n(&g_usb_writer_us, __ATOMIC_RELAXED);
        log_str_err(" usb_wait_ms="); log_u32_err(acc_usb / 1000U);
        log_str_err(" usb_wr_ms="); log_u32_err((wr_us - *last_wr_us) / 1000U);
        *last_wr_us = wr_us;
    } else {
        log_str_err(" usb_ms="); log_u32_err(acc_usb / 1000U);
    }
    if (use_wake) { log_str_err(" wake_err="); log_u32_err(g_wake_err); }
    log_str_err("\n");
    *win_t0 = now;
}


/* ---- Kmod raw IQ16 source (/dev/analog_iq follow-slot) -------------------
 * Load sdr/pigeon_kmod/pigeon_analog_dma.ko on Pigeon AP0 first; this mode
 * bypasses the RTA7 hook mailbox entirely:
 *   - slot geometry 2 x 92,160 B @ 15.36 MSPS (1.5 ms halves)
 *   - userspace read() follows completed DMA halves while the kernel flushes
 *     the cached SRAM view to userspace
 *   - IQ16 -> IQ8 auto-shift -> phase-I8 LUT -> existing USB writer path
 */
#define KMOD_SLOT_BYTES 92160U
#define KMOD_HALF_SAMPS 23040U
#define KMOD_IOC_SET_SLOT_BYTES 0x5003U
#define KMOD_IOC_SET_SLOT_COUNT 0x5004U
#define KMOD_IOC_FOLLOW_SLOTS   0x500CU

static u32 g_kmod_raw[KMOD_HALF_SAMPS] __attribute__((aligned(64)));
static u32 g_kmod_iq8[KMOD_HALF_SAMPS / 2U] __attribute__((aligned(64)));

static int kmod_pick_shift(const u32 *raw, u32 *peak_out) {
    u32 peak = 0U;
    for (u32 i = 0U; i < 256U; i++) {
        u32 w = raw[i * 90U];
        int vi = (short)(w & 0xffffU);
        int vq = (short)(w >> 16);
        u32 ai = (u32)(vi < 0 ? -vi : vi);
        u32 aq = (u32)(vq < 0 ? -vq : vq);
        if (ai > peak) peak = ai;
        if (aq > peak) peak = aq;
    }
    *peak_out = peak;
    if (peak < 16U) return 0;
    if (peak <= 31U) return -2;
    if (peak <= 63U) return -1;
    if (peak <= 127U) return 0;
    if (peak <= 254U) return 1;
    if (peak <= 508U) return 2;
    if (peak <= 1016U) return 3;
    if (peak <= 2032U) return 4;
    if (peak <= 4064U) return 5;
    return 6;
}

__attribute__((naked))
static void kmod_copy_iq8_sh(u32 src_addr, u32 dst_addr, int neg_sh) {
    __asm__ volatile(
        ".fpu neon\n"
        "push {lr}\n"
        "vpush {d0-d13}\n"
        "vdup.16 q6, r2\n"
        "mov  r2, #1440\n"
        "1:\n"
        "vldmia r0!, {d0-d7}\n"
        "vqshl.s16 q0, q0, q6\n"
        "vqshl.s16 q1, q1, q6\n"
        "vqshl.s16 q2, q2, q6\n"
        "vqshl.s16 q3, q3, q6\n"
        "vqmovn.s16 d8, q0\n"
        "vqmovn.s16 d9, q1\n"
        "vqmovn.s16 d10, q2\n"
        "vqmovn.s16 d11, q3\n"
        "vstmia r1!, {d8-d11}\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        "vpop {d0-d13}\n"
        "pop  {pc}\n"
    );
}

static void kmod_convert_iq8_to_fms8(const u32 *iq32, i8 *dst_fms8,
                                     u32 half_samps, u32 *prev_ph,
                                     u32 *lut_us) {
    u32 t0 = now_us();
    u32 *dst32 = (u32 *)dst_fms8;
    const u8 *lut = g_phase_lut;
    u32 prev = *prev_ph;
    u32 in_drop = 0U;
    u32 n4 = half_samps >> 2;
    for (u32 i = 0U; i < n4; i++) {
        u32 w0 = iq32[i * 2U];
        u32 w1 = iq32[i * 2U + 1U];
        u32 d0 = lut_or_sync(lut, w0 & 0xFFFFU, &prev, &in_drop, 0U, 0U);
        u32 d1 = lut_or_sync(lut, w0 >> 16,    &prev, &in_drop, 0U, 0U);
        u32 d2 = lut_or_sync(lut, w1 & 0xFFFFU, &prev, &in_drop, 0U, 0U);
        u32 d3 = lut_or_sync(lut, w1 >> 16,    &prev, &in_drop, 0U, 0U);
        dst32[i] = d0 | (d1 << 8) | (d2 << 16) | (d3 << 24);
    }
    *prev_ph = prev;
    *lut_us += now_us() - t0;
}

static int run_kmod_mode(int sync_usb) {
    i32 ifd = sc3(SYS_open, (i32)"/dev/analog_iq", O_RDWR, 0);
    if (ifd < 0) {
        log_str_err("[pigeon_iq_tx] open /dev/analog_iq failed\n");
        return 7;
    }
    i32 r1 = sc3(SYS_ioctl, ifd, (i32)KMOD_IOC_SET_SLOT_BYTES, (i32)KMOD_SLOT_BYTES);
    i32 r2 = sc3(SYS_ioctl, ifd, (i32)KMOD_IOC_SET_SLOT_COUNT, 2);
    i32 r3 = sc3(SYS_ioctl, ifd, (i32)KMOD_IOC_FOLLOW_SLOTS, 0);
    log_str_err("[pigeon_iq_tx] kmod setup sb="); log_i32_err(r1);
    log_str_err(" sc="); log_i32_err(r2);
    log_str_err(" follow="); log_i32_err(r3); log_str_err("\n");
    if (r3 < 0) {
        sc1(SYS_close, ifd);
        return 8;
    }
    i32 ufd = sc3(SYS_open, (i32)"/dev/usb-ffs/bulk10/ep2", O_WRONLY, 0);
    if (ufd < 0) {
        log_str_err("[pigeon_iq_tx] open usb ep failed\n");
        sc1(SYS_close, ifd);
        return 6;
    }
    int threaded = 0;
    if (!sync_usb) {
        g_usb_fd = ufd;
        g_usb_wr = 0U; g_usb_rd = 0U; g_usb_stop = 0U;
        g_usb_err = 0U; g_usb_done = 0U; g_usb_sleeping = 0U;
        g_usb_writer_us = 0U;
        if (spawn_usb_writer(CLONE_THREAD_FLAGS, g_usb_stack + sizeof(g_usb_stack)) > 0)
            threaded = 1;
        else
            log_str_err("[pigeon_iq_tx] USB writer clone failed, sync fallback\n");
    }
    g_poll_spin = 1;
    init_phase_lut();
    u32 prev_ph = 0U;
    u32 batch_n = 0U, usb_slot = 0U, sent_halves = 0U;
    int slot_held = 0;
    u32 acc_copy = 0U, acc_lut = 0U, acc_usb = 0U, last_wr_us = 0U;
    u32 win_t0 = now_us();
    u32 eagain = 0U, stop_checks = 0U;
    u32 last_peak = 0U; int last_sh = 0;
    for (;;) {
        if (threaded && __atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) break;
        if ((++stop_checks & 63U) == 0U && stop_file_exists()) break;
        if (!slot_held) {
            if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) break;
            slot_held = 1;
        }
        i32 n = sc3(SYS_read, ifd, (i32)g_kmod_raw, (i32)KMOD_SLOT_BYTES);
        if (n == -11) {
            eagain++;
            sc1(SYS_sched_yield, 0);
            continue;
        }
        if (n <= 0) {
            log_str_err("[pigeon_iq_tx] kmod read err="); log_i32_err(n); log_str_err("\n");
            break;
        }
        if ((u32)n != KMOD_SLOT_BYTES) continue;
        u32 tc = now_us();
        u32 peak = 0U;
        int sh = kmod_pick_shift(g_kmod_raw, &peak);
        kmod_copy_iq8_sh((u32)g_kmod_raw, (u32)g_kmod_iq8, -sh);
        acc_copy += now_us() - tc;
        i8 *dst = g_usb_ring[usb_slot] + batch_n * HALF_FMS8_15M;
        kmod_convert_iq8_to_fms8(g_kmod_iq8, dst, KMOD_HALF_SAMPS, &prev_ph, &acc_lut);
        last_peak = peak; last_sh = sh;
        sent_halves++;
        batch_n++;
        if (batch_n >= 2U) {
            if (submit_usb_batch(threaded, ufd, usb_slot, batch_n, HALF_FMS8_15M, &acc_usb) <= 0) {
                slot_held = 0;
                break;
            }
            batch_n = 0U;
            slot_held = 0;
        }
        if ((sent_halves & 63U) == 0U && (u32)(now_us() - win_t0) >= 2500000U) {
            u32 dt_ms = (now_us() - win_t0) / 1000U;
            if (dt_ms == 0U) dt_ms = 1U;
            log_str_err("[pigeon_iq_tx] halves="); log_u32_err(sent_halves);
            log_str_err(" dt_ms="); log_u32_err(dt_ms);
            log_str_err(" kBps="); log_u32_err((sent_halves * HALF_FMS8_15M) / dt_ms);
            log_str_err(" ovr=0 sh="); log_i32_err(last_sh);
            log_str_err(" pk="); log_u32_err(last_peak);
            log_str_err(" zw="); log_u32_err(eagain);
            log_str_err(" dup=0 gap_ms=0 wake_err=0 copy_ms="); log_u32_err(acc_copy / 1000U);
            log_str_err(" lut_ms="); log_u32_err(acc_lut / 1000U);
            if (threaded) {
                u32 wr_us = __atomic_load_n(&g_usb_writer_us, __ATOMIC_RELAXED);
                log_str_err(" usb_wait_ms="); log_u32_err(acc_usb / 1000U);
                log_str_err(" usb_wr_ms="); log_u32_err((wr_us - last_wr_us) / 1000U);
                last_wr_us = wr_us;
            } else {
                log_str_err(" usb_ms="); log_u32_err(acc_usb / 1000U);
            }
            log_str_err("\n");
            sent_halves = 0U; acc_copy = acc_lut = acc_usb = 0U; eagain = 0U;
            win_t0 = now_us();
        }
    }
    stop_usb_writer(threaded);
    log_str_err("[pigeon_iq_tx] kmod stopped cleanly\n");
    sc1(SYS_close, ifd);
    sc1(SYS_close, ufd);
    return 0;
}

int c_main(int argc, char **argv) {
    u32 chunk_halves = 120U;
    u32 call_budget = 0U;
    u32 wake_cont_ms = 0U;
    u32 src_addr = SRC_CH0;
    int is_7m = 0;
    int sync_usb = 0;
    int raw_mode = 0;
    int use_wake = 0;
    int chunk_set = 0;
    int budget_set = 0;
    int wakecont_set = 0;
    int wake_pace = 0;
    int wake_credit = 0;
    int idle_nap = 0;
    int kmod_mode = 0;
    int poll_spin = 0;
    int poll_sleep = 0;
    int main_nice = 0;
    int main_nice_set = 0;
    for (int i = 1; i < argc; i++) {
        if (streq(argv[i], "7m") || streq(argv[i], "--7m")) {
            is_7m = 1;
        } else if (streq(argv[i], "raw") || streq(argv[i], "--raw")) {
            raw_mode = 1;
        } else if (streq(argv[i], "wake") || streq(argv[i], "--wake")) {
            use_wake = 1;
        } else if (streq(argv[i], "nowake") || streq(argv[i], "--nowake")) {
            use_wake = -1;
        } else if (streq(argv[i], "sleep") || streq(argv[i], "--sleep")) {
            poll_sleep = 1;
            raw_mode = 1;
        } else if (streq(argv[i], "ch0")) {
            src_addr = SRC_CH0;
        } else if (streq(argv[i], "ch1")) {
            src_addr = SRC_CH1;
        } else if (streq(argv[i], "--sync-usb")) {
            sync_usb = 1;
        } else if (starts_with(argv[i], "budget=")) {
            u32 v = parse_u32_auto(argv[i] + 7);
            if (v <= 64U) { call_budget = v; budget_set = 1; }
        } else if (starts_with(argv[i], "wakecont=")) {
            wake_cont_ms = parse_u32_auto(argv[i] + 9);
            wakecont_set = 1;
        } else if (streq(argv[i], "wakepace")) {
            wake_pace = 1;
        } else if (streq(argv[i], "wakecredit")) {
            wake_credit = 1;
        } else if (streq(argv[i], "idlenap")) {
            idle_nap = 1;
        } else if (starts_with(argv[i], "credits=")) {
            u32 v = parse_u32_auto(argv[i] + 8);
            if (v >= 1U && v <= 64U) g_wake_credit_target = v;
        } else if (starts_with(argv[i], "nice=")) {
            main_nice = parse_i32_auto(argv[i] + 5);
            if (main_nice < -20) main_nice = -20;
            if (main_nice > 19) main_nice = 19;
            main_nice_set = 1;
        } else if (starts_with(argv[i], "wnice=")) {
            g_writer_nice = parse_i32_auto(argv[i] + 6);
            if (g_writer_nice < -20) g_writer_nice = -20;
            if (g_writer_nice > 19) g_writer_nice = 19;
            g_writer_nice_set = 1;
        } else if (streq(argv[i], "kmod")) {
            kmod_mode = 1;
        } else if (streq(argv[i], "cont")) {
            chunk_halves = 0x7FFFFFFFU;
            chunk_set = 1;
        } else if (argv[i][0] == '0' && (argv[i][1] == 'x' || argv[i][1] == 'X')) {
            src_addr = parse_u32_auto(argv[i]) & ~3U;
        } else if (argv[i][0] >= '0' && argv[i][0] <= '9') {
            u32 v = parse_u32_auto(argv[i]);
            if (v >= 4U && v <= 0x7FFFFFFFU) { chunk_halves = v; chunk_set = 1; }
        }
    }
    if (kmod_mode) return run_kmod_mode(sync_usb);
    if (main_nice_set)
        sc3(SYS_setpriority, 0, 0, main_nice);
    if (raw_mode) {
        if (!chunk_set) chunk_halves = 200U;
        if (!budget_set) call_budget = 0U;
        if (use_wake == 0) use_wake = 1; /* corrected DMI_10_TX wake by default */
    }
    /* Pigeon Linux is HZ=100: a 200 us nanosleep actually sleeps ~10 ms,
     * which stalls ring draining and adds an ~8-10 ms hole at every chunk
     * rearm.  Spin/yield in phase mode too unless --sleep is explicit. */
    poll_spin = poll_sleep ? 0 : 1;
    g_poll_spin = poll_spin;
    if (use_wake < 0) use_wake = 0;
    /* With a per-call hook budget the DMI_10_TX task returns to its message
     * loop every budget halves; keep it fed with wake frames so the next
     * budgeted hook call runs immediately instead of waiting for unrelated
     * messages.  10 ms matches the measured chunk-600/budget-8 session;
     * wakecont=0 keeps the old single-wake-per-chunk behaviour. */
    if (!wakecont_set && call_budget != 0U && use_wake && !wake_pace && !wake_credit) wake_cont_ms = 10U;
    if (wake_pace || wake_credit) wake_cont_ms = 0U;
    g_wake_credit_enabled = wake_credit && use_wake;

    u32 half_samps   = is_7m ? HALF_SAMPS_7M : HALF_SAMPS_15M;
    u32 half_iq8_b   = is_7m ? HALF_IQ8_7M   : HALF_IQ8_15M;
    u32 half_fms8_b  = is_7m ? HALF_FMS8_7M  : HALF_FMS8_15M;
    u32 out_half_b   = raw_mode ? half_iq8_b : half_fms8_b;
    /* Raw mode sends one 46,080 B half per USB request (1.5 ms) instead of
     * two halves (3 ms); phase mode at 15.36 MSPS sends one 23,040 B phase
     * half per request so USB latency stays under 2 ms instead of waiting
     * for a 4-half (6 ms) batch.  The 4-slot writer ring bounds queueing to
     * 6 ms while the dedicated writer thread drains continuously.  The
     * 7.68 MSPS phase path keeps larger 8-half writes (same 92 KB request). */
    u32 batch_halves = raw_mode ? (is_7m ? 2U : 1U) : (is_7m ? 8U : 2U);
    if (batch_halves == 0U) batch_halves = 1U;
    u32 stream_cmd   = is_7m ? CMD_STREAM_7M68 : CMD_STREAM;

    if (!raw_mode) init_phase_lut();

    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return 2;
    i32 mb_map = sc6(SYS_mmap2, 0, (i32)MB_SIZE, PROT_RW, MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    if (mb_map < 0 && mb_map > -4096) return 3;
    i32 ring_map = sc6(SYS_mmap2, 0, (i32)RING_SIZE, PROT_RW, MAP_SHARED, fd, (i32)(RING_PHYS >> 12));
    if (ring_map < 0 && ring_map > -4096) return 4;

    volatile u32 *mb = (volatile u32 *)(u32)mb_map;
    if (mb[1] != MB_MAGIC) return 5;

    i32 ufd = sc3(SYS_open, (i32)"/dev/usb-ffs/bulk10/ep2", O_WRONLY, 0);
    if (ufd < 0) return 6;


    int threaded = 0;
    if (!sync_usb) {
        g_usb_fd = ufd;
        g_usb_wr = 0U;
        g_usb_rd = 0U;
        g_usb_stop = 0U;
        g_usb_err = 0U;
        g_usb_done = 0U;
        g_usb_sleeping = 0U;
        g_usb_writer_us = 0U;
        if (spawn_usb_writer(CLONE_THREAD_FLAGS, g_usb_stack + sizeof(g_usb_stack)) > 0) {
            threaded = 1;
        } else {
            log_str_err("[pigeon_iq_tx] USB writer clone failed, falling back to sync write\n");
        }
    }

    struct timespec poll_ts = {0, 200000};
    u32 cur_nf = 0U, chunks = 0U, sent_halves = 0U, overruns = 0U;
    u32 acc_copy = 0U, acc_lut = 0U, acc_usb = 0U, acc_wake = 0U, last_wr_us = 0U;
    /* Quiesce any hook stream left over from a previous sender run (the
     * CP message block persists across restarts) before resetting counters,
     * otherwise a mid-chunk hook can overwrite mb[8] with its old seq and the
     * first log window reports a bogus ovr/backlog spike. */
    mb[2] = 0U;
    mb[20] = 0U;
    __asm__ volatile("dsb sy" ::: "memory");
    {
        struct timespec qts = {0, 250000000};
        sc2(SYS_nanosleep, (i32)&qts, 0);
    }
    if (g_wake_credit_enabled && g_wake_fd < 0) {
        g_wake_fd = sc3(SYS_open, (i32)"/dev/dmi_msg_local_cmd", O_RDWR | O_NONBLOCK, 0);
    }
    g_wake_sent_n = 0U;
    g_wake_acked_n = 0U;
    g_wake_pending = 0U;
    g_wake_wc_base = 0U;
    g_wake_last_wc = 0U;
    g_wake_last_sc = 0U;
    g_wake_reclaim = 0U;
    g_wake_ack_state = 0U;
    g_wake_resyncs = 0U;
    g_wake_last_credit_us = now_us();
    mb[5] = 0U;
    mb[6] = 0U;
    mb[7] = 0U;
    mb[8] = 0U;
    mb[12] = 0U;
    mb[13] = 0U;
    mb[14] = 0U;
    mb[20] = 0U;
    mb[23] = 0U;
    mb[24] = 0U;
    mb[28] = 0U;
    mb[29] = 0U;
    mb[30] = 0U;
    mb[31] = 0U;
    __asm__ volatile("dsb sy" ::: "memory");
    if (g_wake_credit_enabled) cp_wake_drain_credit();
    u32 prev_ph = 0U; /* persist the FM phase reference across stream chunks */
    /* Keep a partially filled USB batch across hook chunks: duplicate-half
     * skipping can leave an odd half at a chunk boundary, and bulk writes
     * must stay full 46,080/92,160-byte (1024-byte packet aligned) batches. */
    u32 batch_n = 0U, usb_slot = 0U;
    int slot_held = 0;
    u32 win_t0 = now_us();
    u32 t_chunk_end = 0U, acc_gap = 0U, gap_n = 0U;
    u32 last_wake_us = 0U;

    for (;;) {
        if (stop_file_exists()) {
            mb[2] = 0U;
            stop_usb_writer(threaded);
            log_str_err("[pigeon_iq_tx] stopped cleanly\n");
            sc1(SYS_close, ufd);
            return 0;
        }
        maybe_apply_nf(mb, &cur_nf);

        mb[8] = 0U;
        mb[5] = 0U;
        mb[6] = 0U;
        mb[7] = 0U;
        mb[12] = 0U;
        mb[13] = 0U;
        mb[14] = 0U;
        mb[20] = 0U;
        mb[23] = 0U;
        mb[24] = 0U;
        mb[25] = call_budget;
        mb[30] = 0U;
        mb[31] = 0U;
        mb[3] = src_addr;
        mb[4] = chunk_halves;
        __asm__ volatile("dsb sy" ::: "memory");
        mb[2] = stream_cmd;
        __asm__ volatile("dsb sy" ::: "memory");
        u32 hook_tick = mb[0];
        if (use_wake) {
            if (wake_credit) {
                cp_wake_drain_credit();
                g_wake_last_ack_us = now_us();
                g_wake_last_progress_us = g_wake_last_ack_us;
                g_wake_last_credit_us = g_wake_last_ack_us;
                cp_wake_credit_step(mb, g_wake_credit_target);
            } else {
                cp_wake_stream();
            }
        }

        u32 rd = 0U;
        if (!slot_held) {
            if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) {
                mb[2] = 0U;
                stop_usb_writer(threaded);
                return 0;
            }
            slot_held = 1;
        }

        if (chunk_halves <= 64U) {
            /* Contiguous burst mode (<=64 halves < 128 ring slots): wait for RTA7
             * to finish the entire burst first so ovr==0 is guaranteed, and drop
             * empty/off-channel noise bursts (pk < 20) before they hit USB/demod. */
            while (mb[2] == stream_cmd) {
                sc2(SYS_nanosleep, (i32)&poll_ts, 0);
            }
            u32 wr = mb[8];
            if (wr > RING_SLOTS) wr = RING_SLOTS;
            if (wr > 0U) {
                for (rd = 0U; rd < wr; rd++) {
                    const u32 *src = (const u32 *)(ring_map + (i32)(rd * half_iq8_b));
                    if (raw_mode) {
                        u32 tc = now_us();
                        if (is_7m) burst_copy_23k(src, (u32 *)(g_usb_ring[usb_slot] + batch_n * half_iq8_b));
                        else burst_copy_46k(src, (u32 *)(g_usb_ring[usb_slot] + batch_n * half_iq8_b));
                        acc_copy += (now_us() - tc);
                    } else {
                        i8 *dst = g_usb_ring[usb_slot] + batch_n * half_fms8_b;
                        convert_half_to_fms8(src, dst, half_samps, is_7m, &prev_ph,
                                             &acc_copy, &acc_lut);
                        if (phase_half_is_dup_and_save(dst, half_fms8_b)) {
                            g_dup_halves++;
                            continue;
                        }
                    }
                    sent_halves++;
                    batch_n++;
                    if (batch_n >= batch_halves) {
                        if (submit_usb_batch(threaded, ufd, usb_slot, batch_n, out_half_b, &acc_usb) <= 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                        batch_n = 0U;
                        if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                    }
                }
            }
        } else {
            u32 idle_spins = 0U;
            u32 chunk_seen_first = 0U;
            u32 log_tick = 0U;
            u32 credit_ctr = 0U;
            u32 last_seq_seen = 0U;
            for (;;) {
                if (wake_credit && use_wake) {
                    /* Drain ACKs and top up wake credits immediately after
                     * processed halves and every few idle spins: delaying the
                     * replacement wake frame let the CP DMI_10_TX queue empty
                     * and started a late/w=0 hook-call phase episode. */
                    int do_credit = (rd < mb[8])
                        ? ((credit_ctr++ & 1U) == 0U)
                        : ((credit_ctr++ & 15U) == 0U);
                    if (do_credit) {
                        u32 sq = mb[8];
                        if (sq != last_seq_seen) {
                            last_seq_seen = sq;
                            g_wake_last_progress_us = now_us();
                        }
                        u32 wt0 = now_us();
                        cp_wake_credit_step(mb, g_wake_credit_target);
                        acc_wake += now_us() - wt0;
                        if ((u32)(now_us() - g_wake_last_progress_us) > 500000U) {
                            /* Count the outage; never duplicate credits. */
                            g_wake_last_progress_us = now_us();
                        }
                    }
                } else if (wake_pace && use_wake) {
                    u32 tk = mb[0];
                    if (tk != hook_tick) {
                        hook_tick = tk;
                        cp_wake_stream();
                    }
                }
                if ((log_tick++ & 63U) == 0U &&
                    (u32)(now_us() - win_t0) >= 2500000U) {
                    emit_tx_log(sent_halves, out_half_b, overruns, mb,
                                acc_gap, acc_copy, acc_lut, acc_usb, acc_wake,
                                use_wake, &last_wr_us, threaded, &win_t0);
                    sent_halves = overruns = 0U;
                    acc_copy = acc_lut = acc_usb = acc_wake = 0U;
                    acc_gap = gap_n = 0U;
                }
                if (wake_cont_ms != 0U && use_wake) {
                    u32 wn = now_us();
                    if ((u32)(wn - last_wake_us) >= wake_cont_ms * 1000U) {
                        last_wake_us = wn;
                        cp_wake_stream();
                    }
                }
                u32 wr = mb[8];
                if (rd < wr) {
                    if (chunk_seen_first == 0U) {
                        if (t_chunk_end != 0U) {
                            acc_gap += now_us() - t_chunk_end;
                            gap_n++;
                        }
                        chunk_seen_first = 1U;
                    }
                    if ((wr - rd) > g_backlog_max) g_backlog_max = wr - rd;
                    if ((wr - rd) > 100U) {
                        overruns += (wr - rd) - 4U;
                        rd = wr - 4U;
                        prev_ph = 0U;
                        g_prev_phase_valid = 0U;
                    }
                    u32 slot = rd & (RING_SLOTS - 1U);
                    const u32 *src = (const u32 *)(ring_map + (i32)(slot * half_iq8_b));
                    int dup = 0;
                    if (raw_mode) {
                        u32 tc = now_us();
                        if (is_7m) burst_copy_23k(src, (u32 *)(g_usb_ring[usb_slot] + batch_n * half_iq8_b));
                        else burst_copy_46k(src, (u32 *)(g_usb_ring[usb_slot] + batch_n * half_iq8_b));
                        acc_copy += (now_us() - tc);
                    } else {
                        i8 *dst = g_usb_ring[usb_slot] + batch_n * half_fms8_b;
                        convert_half_to_fms8(src, dst, half_samps, is_7m, &prev_ph,
                                             &acc_copy, &acc_lut);
                        if (phase_half_is_dup_and_save(dst, half_fms8_b)) {
                            g_dup_halves++;
                            dup = 1;
                        }
                    }
                    rd++;
                    if ((rd & 63U) == 0U && stop_file_exists()) mb[2] = 0U;
                    if (dup) continue;
                    sent_halves++;
                    batch_n++;
                    if (batch_n >= batch_halves) {
                        if (submit_usb_batch(threaded, ufd, usb_slot, batch_n, out_half_b, &acc_usb) <= 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                        batch_n = 0U;
                        if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                    }
                    continue;
                }
                if (mb[2] != stream_cmd) {
                    wr = mb[8];
                    if (rd < wr) continue;
                    t_chunk_end = now_us();
                    break;
                }
                idle_spins++;
                if ((idle_spins & 63U) == 0U && stop_file_exists()) {
                    mb[2] = 0U;
                    break;
                }
                if (idle_nap) {
                    if (wake_credit && use_wake) cp_wake_credit_step(mb, g_wake_credit_target);
                    struct timespec naps = {0, 1000000};
                    sc2(SYS_nanosleep, (i32)&naps, 0);
                } else if (poll_spin) {
                    sc1(SYS_sched_yield, 0);
                } else {
                    sc2(SYS_nanosleep, (i32)&poll_ts, 0);
                }
            }
        }

        chunks++;
        if (chunks >= 8U) {
            emit_tx_log(sent_halves, out_half_b, overruns, mb,
                        acc_gap, acc_copy, acc_lut, acc_usb, acc_wake, use_wake,
                        &last_wr_us, threaded, &win_t0);
            chunks = sent_halves = overruns = acc_copy = acc_lut = acc_usb = 0U;
            acc_wake = 0U;
            acc_gap = gap_n = 0U;
        }
    }
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr r0, [sp]\n"
        "add r1, sp, #4\n"
        "bl c_main\n"
        "mov r7, #248\n"
        "svc #0\n"
    );
}
