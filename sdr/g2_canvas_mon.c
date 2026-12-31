/*
 * g2_canvas_mon.c — On-G2 E3T canvas monitor for the live analog bench.
 *
 * Reads /data/local/tmp/odji/sdr-canvas.shm with the canvas seqlock, scans
 * every published frame for luma/dark statistics and black top/bottom bands,
 * and prints a one-line summary plus anomaly rows.  Freestanding AArch64,
 * no libc; built by sdr/build.sh for the G2 host.
 *
 * With a static scene in front of the camera it also checks that every
 * published frame is drawn at the same rows as the ones before it (see
 * g2_canvas_disp.h): disp_frames counts frames with a block of rows that
 * matches the running reference better at another vertical offset,
 * corrupt_frames those with a block that changed without such a match.
 * disp_valid_min is the smallest number of blocks (of 15) with enough
 * vertical detail to show a displacement; the check says nothing when it is
 * low, and nothing about a moving scene (disp_reprime counts restarts).
 *
 * Usage:
 *   g2_canvas_mon [duration_ms=30000] [max_frames=0]
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;
typedef long i64;

#ifndef G2_CANVAS_SHM_PATH
#define G2_CANVAS_SHM_PATH "/data/local/tmp/odji/sdr-canvas.shm"
#endif

#define SYS_openat 56
#define SYS_close 57
#define SYS_write 64
#define SYS_nanosleep 101
#define SYS_clock_gettime 113
#define SYS_mmap 222
#define AT_FDCWD (-100)
#define O_RDONLY 0
#define PROT_READ 1
#define MAP_SHARED 1

struct timespec { i64 tv_sec, tv_nsec; };

static inline i64 sc1(i64 n, i64 a0) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory");
    return x0;
}
static inline i64 sc2(i64 n, i64 a0, i64 a1) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory");
    return x0;
}
static inline i64 sc3(i64 n, i64 a0, i64 a1, i64 a2) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}
static inline i64 sc4(i64 n, i64 a0, i64 a1, i64 a2, i64 a3) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
    return x0;
}
static inline i64 sc6(i64 n, i64 a0, i64 a1, i64 a2, i64 a3, i64 a4, i64 a5) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    register i64 x4 __asm__("x4") = a4;
    register i64 x5 __asm__("x5") = a5;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}

static char out[32768];
static u32 op;

static void putc_(char c) { if (op < sizeof(out)) out[op++] = c; }
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void putu(u32 v) {
    char t[12];
    int k = 0;
    if (v == 0U) { putc_('0'); return; }
    while (v) { t[k++] = (char)('0' + (v % 10U)); v /= 10U; }
    while (k) putc_(t[--k]);
}
static void flush(void) {
    if (op) { sc3(SYS_write, 1, (i64)out, (i64)op); op = 0U; }
}

static u64 now_us(void) {
    struct timespec t = {0, 0};
    register i64 x8 __asm__("x8") = SYS_clock_gettime;
    register i64 x0 __asm__("x0") = 1;
    register i64 x1 __asm__("x1") = (i64)&t;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory");
    return (u64)t.tv_sec * 1000000ULL + (u64)(t.tv_nsec / 1000ULL);
}

static u32 parse_u32(const char *s) {
    u32 v = 0U;
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}

static u32 load_seq(const volatile u32 *p) {
    u32 v = *p;
    __asm__ volatile("dmb ish" ::: "memory");
    return v;
}

#include "g2_canvas_disp.h"

static void puti(int v) {
    if (v < 0) { putc_('-'); putu((u32)(-v)); }
    else putu((u32)v);
}

static u8 row_black[360];
static u32 gap_hist[500]; /* 1 ms buckets; last bucket overflow */
static g2_disp_t g_disp;

int c_main(int argc, char **argv) {
    u32 dur_ms = argc > 1 ? parse_u32(argv[1]) : 30000U;
    u32 max_frames = argc > 2 ? parse_u32(argv[2]) : 0U;
    if (dur_ms == 0U) dur_ms = 30000U;

    const char *src = G2_CANVAS_SHM_PATH;
    i64 fd = sc4(SYS_openat, AT_FDCWD, (i64)src, O_RDONLY, 0);
    if (fd < 0) {
        puts_("open sdr-canvas.shm failed\n");
        flush();
        return 2;
    }
    const i64 map_len = 64 + 640 * 360 * 4;
    i64 m = sc6(SYS_mmap, 0, map_len, PROT_READ, MAP_SHARED, fd, 0);
    sc1(SYS_close, fd);
    if (m < 0 && m > -4096) {
        puts_("mmap failed\n");
        flush();
        return 3;
    }
    const volatile u32 *hdr = (const volatile u32 *)(u64)m;
    const volatile u32 *px = (const volatile u32 *)(u64)(m + 64);

    u32 frames = 0U, anomalies = 0U;
    u32 last_seq = 0U, last_fid = 0U, first_fid = 0U;
    u32 epoch = 0U, epoch_changes = 0U, fid_rewinds = 0U;
    u64 t0 = now_us();
    u64 first_t = 0U, last_t = 0U;
    u64 span_us = 0U, dt_max_us = 0U;
    u32 mean_min = 255U, dark_max_pct = 0U;
    u32 top_black_max = 0U, bottom_black_max = 0U;
    u32 noise_max_x10 = 0U;
    u32 gaps100 = 0U, gaps250 = 0U;
    u32 dur_us = dur_ms * 1000U;
    u32 disp_frames = 0U, corrupt_frames = 0U, disp_judged = 0U;
    u32 disp_rows_max = 0U, disp_valid_min = 99U, disp_lines = 0U;

    while (now_us() - t0 < dur_us) {
        if (max_frames && frames >= max_frames) break;
        u32 s0 = load_seq(&hdr[3]);
        if ((s0 & 1U) || s0 == last_seq) {
            struct timespec ts = {0, 1000000};
            sc2(SYS_nanosleep, (i64)&ts, 0);
            continue;
        }
        u32 fid = hdr[10]; /* reserved[1] = field_id at byte offset 40 */
        u32 current_epoch = hdr[12]; /* reserved[3] = daemon instance */
        if (fid == last_fid && frames > 0U) {
            struct timespec ts = {0, 1000000};
            sc2(SYS_nanosleep, (i64)&ts, 0);
            continue;
        }
        u32 sum = 0U, dark = 0U, grad = 0U;
        for (u32 y = 0; y < 360U; y++) {
            u32 rsum = 0U, rdark = 0U, prev_l = 999U;
            u32 bins[G2D_BINS];
            const volatile u32 *row = px + y * 640U;
            for (u32 bi = 0; bi < G2D_BINS; bi++) {
                u32 bsum = 0U;
                for (u32 x = bi * G2D_BIN_PX; x < (bi + 1U) * G2D_BIN_PX; x++) {
                    u32 v = row[x];
                    u32 r = (v >> 16) & 255U;
                    u32 g = (v >> 8) & 255U;
                    u32 b = v & 255U;
                    u32 lum = (r * 77U + g * 150U + b * 29U) >> 8;
                    bsum += lum;
                    if (prev_l != 999U) grad += (lum > prev_l) ? (lum - prev_l) : (prev_l - lum);
                    prev_l = lum;
                    if (lum < 24U) { dark++; rdark++; }
                }
                bins[bi] = bsum;
                rsum += bsum;
            }
            g2_disp_row(&g_disp, y, bins);
            sum += rsum;
            u32 row_mean = rsum / 640U;
            row_black[y] = (u8)((row_mean < 16U || rdark > 576U) ? 1U : 0U);
        }
        /* Finish all pixel reads before the final seqlock check. */
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        u32 s1 = load_seq(&hdr[3]);
        if (s0 != s1 || (s1 & 1U)) continue;
        u64 now = now_us();
        if (!first_t) first_t = now;
        u64 dt = last_t ? (now - last_t) : 0U;
        if (dt) {
            u32 dt_ms = (u32)(dt / 1000ULL);
            gap_hist[dt_ms < 499U ? dt_ms : 499U]++;
            if (dt > dt_max_us) dt_max_us = dt;
            if (dt >= 100000ULL) gaps100++;
            if (dt >= 250000ULL) gaps250++;
            span_us += dt;
        }
        last_t = now;
        last_seq = s1;
        if (frames && current_epoch != epoch) epoch_changes++;
        if (frames && fid - last_fid >= 0x80000000U) fid_rewinds++;
        epoch = current_epoch;
        if (!frames) first_fid = fid;
        last_fid = fid;
        frames++;

        g2_disp_res_t dr;
        g2_disp_frame(&g_disp, &dr);
        if (dr.primed) {
            disp_judged++;
            if (dr.valid_blocks < disp_valid_min) disp_valid_min = dr.valid_blocks;
            if (dr.disp_blocks) {
                /* One field row is 1.5 canvas rows. */
                u32 rows = (u32)(dr.shift < 0 ? -dr.shift : dr.shift);
                rows = (rows * 2U + 1U) / 3U;
                disp_frames++;
                if (rows > disp_rows_max) disp_rows_max = rows;
            } else if (dr.corrupt_blocks) {
                corrupt_frames++;
            }
            if ((dr.disp_blocks || dr.corrupt_blocks) && disp_lines < 50U) {
                disp_lines++;
                puts_(dr.disp_blocks ? "DISP fid=" : "CORRUPT fid="); putu(fid);
                puts_(" t_ms="); putu((u32)((now - t0) / 1000ULL));
                puts_(" disp_blocks="); putu(dr.disp_blocks);
                puts_(" corrupt_blocks="); putu(dr.corrupt_blocks);
                puts_(" first_row="); putu(dr.first_row);
                puts_(" shift_canvas_rows="); puti(dr.shift);
                puts_(" valid_blocks="); putu(dr.valid_blocks);
                putc_('\n');
                if (op > sizeof(out) - 512U) flush();
            }
        }

        u32 mean = sum / (640U * 360U);
        u32 dark_pct = (dark * 100U) / (640U * 360U);
        u32 noise_x10 = (grad * 10U) / ((640U - 1U) * 360U);
        u32 topb = 0U, botb = 0U, allb = 0U;
        for (u32 y = 0; y < 360U; y++) {
            allb += row_black[y];
            if (y == topb && row_black[y]) topb++;
        }
        for (u32 y = 360U; y > 0U; y--) {
            if (row_black[y - 1U]) botb++;
            else break;
        }
        if (mean < mean_min) mean_min = mean;
        if (dark_pct > dark_max_pct) dark_max_pct = dark_pct;
        if (topb > top_black_max) top_black_max = topb;
        if (botb > bottom_black_max) bottom_black_max = botb;
        if (noise_x10 > noise_max_x10) noise_max_x10 = noise_x10;
        if (mean < 118U || dark_pct > 10U || topb >= 8U || botb >= 8U) {
            anomalies++;
            if (anomalies <= 50U) {
                puts_("ANOM fid="); putu(fid);
                puts_(" t_ms="); putu((u32)((now - t0) / 1000ULL));
                puts_(" mean="); putu(mean);
                puts_(" dark_pct="); putu(dark_pct);
                puts_(" top_black="); putu(topb);
                puts_(" bottom_black="); putu(botb);
                puts_(" black_rows="); putu(allb);
                puts_(" noise_x10="); putu(noise_x10);
                putc_('\n');
                if (op > sizeof(out) - 512U) flush();
            }
        }
    }

    u32 dt_med_us = 0U, dt_p95_us = 0U;
    if (frames > 1U) {
        u32 total = frames - 1U;
        u32 need50 = (total + 1U) / 2U;
        u32 need95 = (total * 95U + 99U) / 100U;
        u32 acc = 0U;
        for (u32 i = 0; i < 500U; i++) {
            acc += gap_hist[i];
            if (!dt_med_us && acc >= need50) dt_med_us = (i + 1U) * 1000U;
            if (!dt_p95_us && acc >= need95) { dt_p95_us = (i + 1U) * 1000U; break; }
        }
    }
    u32 fps_x100 = 0U;
    if (frames > 1U && span_us > 0U)
        fps_x100 = (u32)(((u64)(frames - 1U) * 100000000ULL) / span_us);
    /* Field-ID interval rate counts fields published while a shared-memory
     * seqlock retry skipped their pixels; frames/anomaly/placement checks
     * still only use cleanly read samples. */
    u32 fid_span = (frames > 1U) ? (last_fid - first_fid) : 0U;
    u32 fps_fid_x100 = 0U;
    if (frames > 1U && span_us > 0U && last_fid >= first_fid)
        fps_fid_x100 = (u32)(((u64)fid_span * 100000000ULL) / span_us);
    puts_("SUMMARY frames="); putu(frames);
    puts_(" epoch="); putu(epoch);
    puts_(" epoch_changes="); putu(epoch_changes);
    puts_(" fid_rewinds="); putu(fid_rewinds);
    puts_(" span_ms="); putu((u32)(span_us / 1000ULL));
    puts_(" fps_x100="); putu(fps_x100);
    puts_(" fps_fid_x100="); putu(fps_fid_x100);
    puts_(" fid_span="); putu(fid_span);
    puts_(" dt_med_us="); putu(dt_med_us);
    puts_(" dt_p95_us="); putu(dt_p95_us);
    puts_(" dt_max_us="); putu((u32)dt_max_us);
    puts_(" gaps100="); putu(gaps100);
    puts_(" gaps250="); putu(gaps250);
    puts_(" anomalies="); putu(anomalies);
    puts_(" mean_min="); putu(frames ? mean_min : 0U);
    puts_(" dark_max_pct="); putu(dark_max_pct);
    puts_(" top_black_max="); putu(top_black_max);
    puts_(" bottom_black_max="); putu(bottom_black_max);
    puts_(" noise_x10_max="); putu(noise_max_x10);
    puts_(" disp_judged="); putu(disp_judged);
    puts_(" disp_frames="); putu(disp_frames);
    puts_(" disp_rows_max="); putu(disp_rows_max);
    puts_(" corrupt_frames="); putu(corrupt_frames);
    puts_(" disp_valid_min="); putu(disp_judged ? disp_valid_min : 0U);
    puts_(" disp_reprime="); putu(g_disp.reprimes);
    puts_("\n");
    flush();
    return frames ? 0 : 6;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "mov x0, sp\n"
        "ldr x0, [x0]\n"
        "add x1, sp, #8\n"
        "bl c_main\n"
        "mov x8, #94\n"
        "svc #0\n"
    );
}
