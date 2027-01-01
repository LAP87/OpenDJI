/*
 * g2_canvas_mon.c — On-G2 E3T canvas monitor for the live analog bench.
 *
 * Reads /data/local/tmp/odji/sdr-canvas.shm and supports both canvas formats:
 *
 *   - legacy full-frame: header seq even for a completed field, pixels copied
 *     under the full-canvas seqlock;
 *   - rolling strips: hdr.reserved[4] == ODJI_CANVAS_STRIP_FEATURE, per-band
 *     descriptors in the appended strip extension.  Bands are copied under
 *     their per-band seqlock into a shadow canvas and a field is judged when
 *     the next field's first band arrives.  This is the format the daemon
 *     publishes for --strips; the legacy seqlock is only released for a few
 *     milliseconds between fields and cannot be sampled reliably.
 *
 * Every completed field is scanned for luma/dark statistics and black top/
 * bottom bands, and the static-scene row placement check (g2_canvas_disp.h)
 * judges whether rows moved or changed without a matching vertical offset.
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
#define SYS_sched_yield 124
#define SYS_mmap 222
#define AT_FDCWD (-100)
#define O_RDONLY 0
#define PROT_READ 1
#define MAP_SHARED 1

#define SHM_BASE_BYTES (64u + 640u * 360u * 4u)
#define STRIP_EXT_FROM_PX (640u * 360u * 4u)
#define STRIP_HDR_BYTES 64u
#define STRIP_BAND_BYTES 64u
#define STRIP_MAX_BANDS 16u
#define STRIP_MAX_ROWS 128u
#define STRIP_FEATURE 1u
#define STRIP_MAGIC 0x50525453u /* "STRP" */
#define STRIP_VERSION 1u
#define STRIP_FLAG_REPAIR 0x0002u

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
static u32 shadow[640u * 360u];
static u32 stage[STRIP_MAX_ROWS * 640u];

typedef struct {
    u32 frames, anomalies;
    u32 first_fid, last_fid, epoch, epoch_changes, fid_rewinds;
    u64 t0, first_t, last_t, span_us, dt_max_us;
    u32 mean_min, dark_max_pct, top_black_max, bottom_black_max, noise_max_x10;
    u32 gaps100, gaps250;
    u32 disp_frames, corrupt_frames, disp_judged;
    u32 disp_rows_max, disp_valid_min, disp_lines;
    u32 mode, strip_bands, strip_events, strip_reads, strip_retries;
    u32 strip_repairs, strip_missing, strip_incomplete;
} mon_state_t;

static mon_state_t st;

/* Judge one complete field already laid out in px[640*360]. */
static void judge_frame(u32 fid, u32 cur_epoch, const u32 *px, u64 now) {
    u32 sum = 0U, dark = 0U, grad = 0U;
    for (u32 y = 0; y < 360U; y++) {
        u32 rsum = 0U, rdark = 0U, prev_l = 999U;
        u32 bins[G2D_BINS];
        const u32 *row = px + y * 640U;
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

    if (!st.first_t) st.first_t = now;
    u64 dt = st.last_t ? (now - st.last_t) : 0U;
    if (dt) {
        u32 dt_ms = (u32)(dt / 1000ULL);
        gap_hist[dt_ms < 499U ? dt_ms : 499U]++;
        if (dt > st.dt_max_us) st.dt_max_us = dt;
        if (dt >= 100000ULL) st.gaps100++;
        if (dt >= 250000ULL) st.gaps250++;
        st.span_us += dt;
    }
    st.last_t = now;
    if (st.frames && cur_epoch != st.epoch) st.epoch_changes++;
    if (st.frames && fid - st.last_fid >= 0x80000000U) st.fid_rewinds++;
    st.epoch = cur_epoch;
    if (!st.frames) st.first_fid = fid;
    st.last_fid = fid;
    st.frames++;

    g2_disp_res_t dr;
    g2_disp_frame(&g_disp, &dr);
    if (dr.primed) {
        st.disp_judged++;
        if (dr.valid_blocks < st.disp_valid_min) st.disp_valid_min = dr.valid_blocks;
        if (dr.disp_blocks) {
            /* One field row is 1.5 canvas rows. */
            u32 rows = (u32)(dr.shift < 0 ? -dr.shift : dr.shift);
            rows = (rows * 2U + 1U) / 3U;
            st.disp_frames++;
            if (rows > st.disp_rows_max) st.disp_rows_max = rows;
        } else if (dr.corrupt_blocks) {
            st.corrupt_frames++;
        }
        if ((dr.disp_blocks || dr.corrupt_blocks) && st.disp_lines < 50U) {
            st.disp_lines++;
            puts_(dr.disp_blocks ? "DISP fid=" : "CORRUPT fid="); putu(fid);
            puts_(" t_ms="); putu((u32)((now - st.t0) / 1000ULL));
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
    if (mean < st.mean_min) st.mean_min = mean;
    if (dark_pct > st.dark_max_pct) st.dark_max_pct = dark_pct;
    if (topb > st.top_black_max) st.top_black_max = topb;
    if (botb > st.bottom_black_max) st.bottom_black_max = botb;
    if (noise_x10 > st.noise_max_x10) st.noise_max_x10 = noise_x10;
    if (mean < 118U || dark_pct > 10U || topb >= 8U || botb >= 8U) {
        st.anomalies++;
        if (st.anomalies <= 50U) {
            puts_("ANOM fid="); putu(fid);
            puts_(" t_ms="); putu((u32)((now - st.t0) / 1000ULL));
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

/* Compact band descriptor used by the strip reader. */
typedef struct {
    u32 seq, epoch, field_id, revision;
    u32 row0, row1, flags, geometry;
    u32 ready_us, src_rows;
    u32 coverage[4];
} band_desc_t;

static int strip_peek(const volatile u32 *ext, u32 idx, band_desc_t *d) {
    const volatile u32 *b = ext + 16u + idx * 16u;
    for (int a = 0; a < 3; a++) {
        u32 s0 = load_seq(&b[0]);
        if (s0 & 1u) return -1;
        d->seq = s0;
        d->epoch = b[1]; d->field_id = b[2]; d->revision = b[3];
        d->row0 = b[4]; d->row1 = b[5]; d->flags = b[6]; d->geometry = b[7];
        d->ready_us = b[8]; d->src_rows = b[9];
        for (int k = 0; k < 4; k++) d->coverage[k] = b[10 + k];
        if (d->row0 >= d->row1 || d->row1 > 360u ||
            d->row1 - d->row0 > STRIP_MAX_ROWS) return -1;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        u32 s1 = load_seq(&b[0]);
        if (s1 == s0 && !(s1 & 1u)) return 0;
    }
    return -1;
}

/* Read one band and commit its covered rows into shadow under the band seqlock. */
static int strip_read_commit(const volatile u32 *ext, const volatile u32 *px,
                             u32 idx, band_desc_t *d) {
    const volatile u32 *b = ext + 16u + idx * 16u;
    for (int a = 0; a < 4; a++) {
        band_desc_t t;
        if (strip_peek(ext, idx, &t) != 0) continue;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        for (u32 r = t.row0; r < t.row1; r++) {
            u32 bit = r - t.row0;
            if (!(t.coverage[bit >> 5] & (1u << (bit & 31u)))) continue;
            const volatile u32 *src = px + r * 640u;
            u32 *dst = stage + bit * 640u;
            for (u32 x = 0; x < 640u; x++) dst[x] = src[x];
        }
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        u32 s1 = load_seq(&b[0]);
        if (s1 != t.seq || (s1 & 1u)) continue;
        for (u32 r = t.row0; r < t.row1; r++) {
            u32 bit = r - t.row0;
            if (!(t.coverage[bit >> 5] & (1u << (bit & 31u)))) continue;
            u32 *dst = shadow + r * 640u;
            const u32 *src = stage + bit * 640u;
            for (u32 x = 0; x < 640u; x++) dst[x] = src[x];
        }
        *d = t;
        return 0;
    }
    return -1;
}

static void emit_summary(void) {
    u32 dt_med_us = 0U, dt_p95_us = 0U;
    if (st.frames > 1U) {
        u32 total = st.frames - 1U;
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
    if (st.frames > 1U && st.span_us > 0U)
        fps_x100 = (u32)(((u64)(st.frames - 1U) * 100000000ULL) / st.span_us);
    u32 fid_span = (st.frames > 1U) ? (st.last_fid - st.first_fid) : 0U;
    u32 fps_fid_x100 = 0U;
    if (st.frames > 1U && st.span_us > 0U && st.last_fid >= st.first_fid)
        fps_fid_x100 = (u32)(((u64)fid_span * 100000000ULL) / st.span_us);
    puts_("SUMMARY mode="); putu(st.mode);
    puts_(" frames="); putu(st.frames);
    puts_(" epoch="); putu(st.epoch);
    puts_(" epoch_changes="); putu(st.epoch_changes);
    puts_(" fid_rewinds="); putu(st.fid_rewinds);
    puts_(" span_ms="); putu((u32)(st.span_us / 1000ULL));
    puts_(" fps_x100="); putu(fps_x100);
    puts_(" fps_fid_x100="); putu(fps_fid_x100);
    puts_(" fid_span="); putu(fid_span);
    puts_(" dt_med_us="); putu(dt_med_us);
    puts_(" dt_p95_us="); putu(dt_p95_us);
    puts_(" dt_max_us="); putu((u32)st.dt_max_us);
    puts_(" gaps100="); putu(st.gaps100);
    puts_(" gaps250="); putu(st.gaps250);
    puts_(" anomalies="); putu(st.anomalies);
    puts_(" mean_min="); putu(st.frames ? st.mean_min : 0U);
    puts_(" dark_max_pct="); putu(st.dark_max_pct);
    puts_(" top_black_max="); putu(st.top_black_max);
    puts_(" bottom_black_max="); putu(st.bottom_black_max);
    puts_(" noise_x10_max="); putu(st.noise_max_x10);
    puts_(" disp_judged="); putu(st.disp_judged);
    puts_(" disp_frames="); putu(st.disp_frames);
    puts_(" disp_rows_max="); putu(st.disp_rows_max);
    puts_(" corrupt_frames="); putu(st.corrupt_frames);
    puts_(" disp_valid_min="); putu(st.disp_judged ? st.disp_valid_min : 0U);
    puts_(" disp_reprime="); putu(g_disp.reprimes);
    puts_(" strip_bands="); putu(st.strip_bands);
    puts_(" strip_events="); putu(st.strip_events);
    puts_(" strip_reads="); putu(st.strip_reads);
    puts_(" strip_retries="); putu(st.strip_retries);
    puts_(" strip_repairs="); putu(st.strip_repairs);
    puts_(" strip_missing="); putu(st.strip_missing);
    puts_(" strip_incomplete="); putu(st.strip_incomplete);
    puts_("\n");
    flush();
}

/* Rolling-strip reader: assemble every field into shadow, judge on field
 * transition.  Polls the strip event serial and spins with sched_yield so
 * band changes are never sampled at the 1 ms sleep granularity on a HZ=100
 * kernel. */
static int run_strip_mon(const volatile u32 *hdr, const volatile u32 *px,
                         u64 t0, u64 dur_us, u32 max_frames) {
    const volatile u32 *ext = (const volatile u32 *)((u64)px + STRIP_EXT_FROM_PX);
    u32 band_count = load_seq(&ext[2]);
    if (band_count < 4u) band_count = 4u;
    if (band_count > STRIP_MAX_BANDS) band_count = STRIP_MAX_BANDS;
    u32 full_mask = (band_count >= 32u) ? 0xffffffffu : ((1u << band_count) - 1u);
    st.mode = 1u;
    st.strip_bands = band_count;
    st.mean_min = 255U;
    st.disp_valid_min = 99U;

    u32 saved_seq[STRIP_MAX_BANDS];
    u32 saved_epoch[STRIP_MAX_BANDS];
    u8 saved_valid[STRIP_MAX_BANDS];
    for (u32 i = 0; i < STRIP_MAX_BANDS; i++) {
        saved_seq[i] = 0U; saved_epoch[i] = 0U; saved_valid[i] = 0U;
    }
    u32 cur_fid = 0U, cur_epoch = 0U, cur_mask = 0U;
    u32 last_ev = load_seq(&hdr[14]);
    u32 first_scan = 1U;
    u32 retry = 0U;

    while (now_us() - t0 < dur_us) {
        if (max_frames && st.frames >= max_frames) break;
        u32 ev = load_seq(&hdr[14]);
        if (first_scan || ev != last_ev || retry) {
            if (first_scan) first_scan = 0U;
            else if (ev != last_ev) st.strip_events++;
            last_ev = ev;
            retry = 0U;
            int progress = 1;
            while (progress) {
                progress = 0;
                int saw_new = 0;
                int read_fail = 0;
                u32 new_fid = 0xffffffffu, new_epoch = 0U;
                for (u32 i = 0; i < band_count; i++) {
                    const volatile u32 *b = ext + 16u + i * 16u;
                    u32 s0 = load_seq(&b[0]);
                    if (s0 & 1u) { read_fail = 1; continue; }
                    u32 ep = load_seq(&b[1]);
                    if (saved_valid[i] && saved_seq[i] == s0 && saved_epoch[i] == ep)
                        continue;
                    band_desc_t d;
                    if (strip_peek(ext, i, &d) != 0) {
                        st.strip_retries++;
                        read_fail = 1;
                        continue;
                    }
                    if (d.epoch == 0U || d.field_id == 0U) continue;
                    if (cur_epoch == 0U) {
                        cur_epoch = d.epoch;
                        cur_fid = d.field_id;
                        cur_mask = 0U;
                    } else if (d.epoch != cur_epoch) {
                        /* Daemon restarted with a new epoch: flush old state. */
                        if (cur_fid && cur_mask == full_mask)
                            judge_frame(cur_fid, cur_epoch, shadow, now_us());
                        cur_epoch = d.epoch;
                        cur_fid = d.field_id;
                        cur_mask = 0U;
                        for (u32 k = 0; k < STRIP_MAX_BANDS; k++) saved_valid[k] = 0U;
                        progress = 1;
                        break;
                    }
                    if (d.field_id < cur_fid) {
                        saved_valid[i] = 1U; saved_seq[i] = d.seq; saved_epoch[i] = d.epoch;
                        continue;
                    }
                    if (d.field_id > cur_fid) {
                        if (!saw_new || d.field_id < new_fid) {
                            new_fid = d.field_id; new_epoch = d.epoch;
                        }
                        saw_new = 1;
                        continue;
                    }
                    band_desc_t d2;
                    if (strip_read_commit(ext, px, i, &d2) != 0) {
                        st.strip_retries++;
                        read_fail = 1;
                        continue;
                    }
                    saved_valid[i] = 1U; saved_seq[i] = d2.seq; saved_epoch[i] = d2.epoch;
                    cur_mask |= (1u << i);
                    st.strip_reads++;
                    if (d2.revision > 0U || (d2.flags & STRIP_FLAG_REPAIR))
                        st.strip_repairs++;
                    progress = 1;
                }
                if (read_fail) {
                    /* Retry before closing the field: a torn band of the
                     * current field must be read before a new field's band
                     * can advance cur_fid. */
                    retry = 1U;
                    break;
                }
                if (saw_new) {
                    if (cur_fid && cur_mask == full_mask) {
                        judge_frame(cur_fid, cur_epoch, shadow, now_us());
                    } else if (cur_fid && st.frames > 0U) {
                        st.strip_incomplete++;
                    }
                    if (cur_fid && st.frames > 0U && new_fid > cur_fid + 1U)
                        st.strip_missing += new_fid - cur_fid - 1U;
                    cur_fid = new_fid;
                    cur_epoch = new_epoch;
                    cur_mask = 0U;
                    progress = 1;
                }
            }
        }
        if (now_us() - t0 >= dur_us) break;
        if (!retry && ev == last_ev) {
            struct timespec ts = {0, 100000};
            sc2(SYS_nanosleep, (i64)&ts, 0);
        }
    }
    return 0;
}

int c_main(int argc, char **argv) {
    /* Keep the observer on CPU3 below the display worker's FIFO 50:
     * CPU0 carries the FIFO 40 USB reaper and USB IRQs (a normal/nice
     * poller there was once starved past a 16.7 ms strip field and marked
     * a complete field incomplete), CPU1/CPU2 carry the daemon pixel
     * worker/demod.  FIFO 45 on CPU3 is preempted by the display worker but
     * above background tasks, so it observes every strip event. */
    {
        u64 mask = 8ULL;
        struct { int prio; } sp;
        sp.prio = 45;
        sc3(122, 0, 8, (i64)&mask); /* sched_setaffinity(0, 8, &mask): CPU3 */
        sc3(119, 0, 1, (i64)&sp);   /* sched_setscheduler(0, SCHED_FIFO, 45) */
        sc3(140, 0, 0, -20);        /* nice -20 fallback if FIFO is denied */
    }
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
    const i64 map_len = SHM_BASE_BYTES + STRIP_HDR_BYTES + STRIP_MAX_BANDS * STRIP_BAND_BYTES;
    i64 m = sc6(SYS_mmap, 0, map_len, PROT_READ, MAP_SHARED, fd, 0);
    sc1(SYS_close, fd);
    if (m < 0 && m > -4096) {
        puts_("mmap failed\n");
        flush();
        return 3;
    }
    const volatile u32 *hdr = (const volatile u32 *)(u64)m;
    const volatile u32 *px = (const volatile u32 *)(u64)(m + 64);

    st.t0 = now_us();
    u64 dur_us = (u64)dur_ms * 1000ULL;

    u32 feature = load_seq(&hdr[13]);
    int strip_mode = 0;
    if (feature == STRIP_FEATURE) {
        const volatile u32 *ext = (const volatile u32 *)((u64)px + STRIP_EXT_FROM_PX);
        u32 magic = load_seq(&ext[0]);
        u32 version = load_seq(&ext[1]);
        u32 bc = load_seq(&ext[2]);
        if (magic == STRIP_MAGIC && version == STRIP_VERSION &&
            bc >= 4u && bc <= STRIP_MAX_BANDS)
            strip_mode = 1;
    }
    if (strip_mode) {
        run_strip_mon(hdr, px, st.t0, dur_us, max_frames);
        emit_summary();
        return st.frames ? 0 : 6;
    }

    u32 frames = 0U, anomalies = 0U;
    u32 last_seq = 0U, last_fid = 0U, first_fid = 0U;
    u32 epoch = 0U, epoch_changes = 0U, fid_rewinds = 0U;
    u32 mean_min = 255U, dark_max_pct = 0U;
    u32 top_black_max = 0U, bottom_black_max = 0U;
    u32 noise_max_x10 = 0U;
    u32 disp_frames = 0U, corrupt_frames = 0U, disp_judged = 0U;
    u32 disp_rows_max = 0U, disp_valid_min = 99U, disp_lines = 0U;
    u64 first_t = 0U, last_t = 0U;
    u64 span_us = 0U, dt_max_us = 0U;
    u32 gaps100 = 0U, gaps250 = 0U;

    while (now_us() - st.t0 < dur_us) {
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
                puts_(" t_ms="); putu((u32)((now - st.t0) / 1000ULL));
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
                puts_(" t_ms="); putu((u32)((now - st.t0) / 1000ULL));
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

    st.frames = frames; st.anomalies = anomalies;
    st.first_fid = first_fid; st.last_fid = last_fid; st.epoch = epoch;
    st.epoch_changes = epoch_changes; st.fid_rewinds = fid_rewinds;
    st.span_us = span_us; st.dt_max_us = dt_max_us;
    st.mean_min = mean_min; st.dark_max_pct = dark_max_pct;
    st.top_black_max = top_black_max; st.bottom_black_max = bottom_black_max;
    st.noise_max_x10 = noise_max_x10; st.gaps100 = gaps100; st.gaps250 = gaps250;
    st.disp_frames = disp_frames; st.corrupt_frames = corrupt_frames;
    st.disp_judged = disp_judged; st.disp_rows_max = disp_rows_max;
    st.disp_valid_min = disp_valid_min; st.mode = 0U;
    emit_summary();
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
