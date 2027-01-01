/* Four independent rows in the SIMD lanes for the AArch64 NEON + worker path.
 * Supports CVBS_PQ_SHARP (legacy comb + causal chroma) as well as CVBS_PQ_AUTO /
 * CVBS_PQ_RESCUE (zero-phase forward/backward chroma LPF, edge-aware vertical
 * chroma blend, luma detail recovery, adaptive 7-tap Gaussian horizontal luma
 * LPF, and edge-preserving vertical luma denoise).
 * Clean-room MIT implementation. */
#include <arm_neon.h>

enum { CVBS_BATCH_MAX = 1024 };

typedef struct {
    fm_cvbs_demod_t *grid;
    unsigned count;
    int pq_mode;
    int pq_level;
    float pq_snr_db;
    uint32_t *dst[4];
    float blank[4], scale[4], bc[4], bs[4], gain[4], flip[4];
    uint8_t use_chroma[4];
    int row_y[4];
    int parity[4];
    uint32_t field_id[4];
    float samples[4][CVBS_BATCH_MAX];
} cvbs_batch;

static inline float32x4_t sample4(const float32x4_t *s, int i, float t)
{
    return vfmaq_n_f32(s[i], s[i + 1] - s[i], t);
}

static inline uint32x4_t byte4(float32x4_t v)
{
    return vminq_u32(vcvtq_u32_f32(vmaxq_f32(v, vdupq_n_f32(0.0f)) * 255.0f + 0.5f),
                     vdupq_n_u32(255));
}

/* Worker-owned static scratch (only one worker runs pixel_batch at a time,
 * keeping stack usage tiny in freestanding -nostdlib builds). */
static float32x4_t g_nb_s[CVBS_BATCH_MAX];
static float32x4_t g_nb_yv[CVBS_OUT_W];
static float32x4_t g_nb_ytmp[CVBS_OUT_W];
static float32x4_t g_nb_csig[CVBS_OUT_W];
static float32x4_t g_nb_ru[CVBS_OUT_W];
static float32x4_t g_nb_rv[CVBS_OUT_W];
static float32x4_t g_nb_ua[CVBS_OUT_W];
static float32x4_t g_nb_va[CVBS_OUT_W];
static uint32x4_t  g_nb_rgba[CVBS_OUT_W];

/* Worker-side 1-row vertical history (synchronized with row_y / field_id). */
static float    g_nb_prev_u[CVBS_OUT_W], g_nb_prev_v[CVBS_OUT_W];
static int      g_nb_prev_c_row = -9;
static uint32_t g_nb_prev_c_field = 0;
static float    g_nb_prev_y[CVBS_OUT_W];
static int      g_nb_prev_y_row = -9;
static uint32_t g_nb_prev_y_field = 0;

static void neon_reset_vert_hist(void)
{
    g_nb_prev_c_row = -9;
    g_nb_prev_y_row = -9;
}

static __attribute__((noinline)) void pixel_batch(const cvbs_batch *job)
{
    fm_cvbs_demod_t *d = job->grid;
    const unsigned cnt = job->count;
    const int pq_mode = job->pq_mode;
    const int pq_level = job->pq_level;
    const int sharp = (pq_mode == (int)CVBS_PQ_SHARP);
    const int rescue = (pq_mode == (int)CVBS_PQ_RESCUE);

    /* Transpose once so all three comb taps load contiguously across 4 rows. */
    const int nlen = ((d->px_min_len + 3) / 4) * 4;
    for (int i = 0; i < nlen; i += 4) {
        float32x4x4_t r;
        for (int k = 0; k < 4; ++k)
            r.val[k] = vld1q_f32(job->samples[k] + i);
        vst4q_f32((float *)(g_nb_s + i), r);
    }

    const float32x4_t blank = vld1q_f32(job->blank);
    const float32x4_t scale = vld1q_f32(job->scale);
    const float32x4_t bc = vld1q_f32(job->bc);
    const float32x4_t bs = vld1q_f32(job->bs);
    const float32x4_t gain = vld1q_f32(job->gain);
    const float32x4_t flip = vld1q_f32(job->flip);
    const float32x4_t zero = vdupq_n_f32(0.0f);

    const float uc_f[4] = {
        job->use_chroma[0] ? 1.0f : 0.0f,
        job->use_chroma[1] ? 1.0f : 0.0f,
        job->use_chroma[2] ? 1.0f : 0.0f,
        job->use_chroma[3] ? 1.0f : 0.0f
    };
    const float32x4_t uc_mask = vld1q_f32(uc_f);
    const float32x4_t eff_gain = gain * uc_mask;

    if (sharp) {
        float32x4_t u = zero, v = zero;
        for (int x = 0; x < CVBS_OUT_W; ++x) {
            float32x4_t c = (sample4(g_nb_s, d->px_idx[x], d->px_frac[x]) - blank) * scale;
            float32x4_t a = (sample4(g_nb_s, d->px_ip[x], d->px_fpf[x]) - blank) * scale;
            float32x4_t b = (sample4(g_nb_s, d->px_in[x], d->px_fnf[x]) - blank) * scale;
            float32x4_t y = 0.5f * c + 0.25f * (a + b);
            float32x4_t ru = vfmaq_n_f32(bs * d->lo_sin[x], bc, d->lo_cos[x]);
            float32x4_t rv = vfmaq_n_f32(-bs * d->lo_cos[x], bc, d->lo_sin[x]);
            float32x4_t chroma = eff_gain * (c - y);
            u = vfmaq_n_f32(0.30f * (chroma * ru), u, 0.70f);
            v = vfmaq_n_f32(0.30f * (-chroma * (rv * flip)), v, 0.70f);
            uint32x4_t red   = byte4(vfmaq_n_f32(y, v, 1.140f));
            uint32x4_t green = byte4(vfmsq_n_f32(vfmsq_n_f32(y, u, 0.395f), v, 0.581f));
            uint32x4_t blue  = byte4(vfmaq_n_f32(y, u, 2.032f));
            g_nb_rgba[x] = vdupq_n_u32(0xff000000u) | (red << 16) | (green << 8) | blue;
        }
        for (int x = 0; x < CVBS_OUT_W; x += 4) {
            uint32x4x4_t out = vld4q_u32((const uint32_t *)(g_nb_rgba + x));
            for (unsigned k = 0; k < cnt; ++k)
                vst1q_u32(job->dst[k] + x, out.val[k]);
        }
        for (unsigned k = 0; k < cnt; ++k)
            temporal_row_apply(d, job->dst[k], job->row_y[k], job->parity[k]);
        return;
    }

    const int any_chroma = (!rescue) && (job->use_chroma[0] || job->use_chroma[1] ||
                                         job->use_chroma[2] || job->use_chroma[3]);
    const float detail_keep = (pq_level < 128) ? (1.0f - (float)pq_level * (1.0f / 128.0f)) : 0.0f;

    /* 1. Comb separation + raw subcarrier demodulation across 4 rows in parallel. */
    for (int x = 0; x < CVBS_OUT_W; ++x) {
        float32x4_t c = (sample4(g_nb_s, d->px_idx[x], d->px_frac[x]) - blank) * scale;
        float32x4_t a = (sample4(g_nb_s, d->px_ip[x], d->px_fpf[x]) - blank) * scale;
        float32x4_t b = (sample4(g_nb_s, d->px_in[x], d->px_fnf[x]) - blank) * scale;
        float32x4_t y = 0.5f * c + 0.25f * (a + b);
        float32x4_t cs = c - y;
        g_nb_yv[x] = y;
        g_nb_csig[x] = cs;
        if (any_chroma) {
            float32x4_t ru = vfmaq_n_f32(bs * d->lo_sin[x], bc, d->lo_cos[x]);
            float32x4_t rv = vfmaq_n_f32(-bs * d->lo_cos[x], bc, d->lo_sin[x]) * flip;
            g_nb_ru[x] = ru;
            g_nb_rv[x] = rv;
            float32x4_t ch = eff_gain * cs;
            g_nb_ua[x] = ch * ru;
            g_nb_va[x] = -(ch * rv);
        } else {
            g_nb_ua[x] = zero;
            g_nb_va[x] = zero;
        }
    }

    if (any_chroma) {
        /* 2. Zero-phase forward + backward chroma LPF (no rightward color shift). */
        const float alpha = (pq_level >= 128) ? 0.38f : 0.32f;
        float32x4_t uf = g_nb_ua[0], vf = g_nb_va[0];
        for (int x = 0; x < CVBS_OUT_W; ++x) {
            uf = vfmaq_n_f32(uf, g_nb_ua[x] - uf, alpha);
            vf = vfmaq_n_f32(vf, g_nb_va[x] - vf, alpha);
            g_nb_ua[x] = uf;
            g_nb_va[x] = vf;
        }
        uf = g_nb_ua[CVBS_OUT_W - 1];
        vf = g_nb_va[CVBS_OUT_W - 1];
        for (int x = CVBS_OUT_W - 1; x >= 0; --x) {
            uf = vfmaq_n_f32(uf, g_nb_ua[x] - uf, alpha);
            vf = vfmaq_n_f32(vf, g_nb_va[x] - vf, alpha);
            g_nb_ua[x] = uf;
            g_nb_va[x] = vf;
        }

        /* 3. Edge-aware vertical chroma blend (sequential over the 4 rows). */
        float *ua_f = (float *)g_nb_ua;
        float *va_f = (float *)g_nb_va;
        for (unsigned k = 0; k < cnt; ++k) {
            if (!job->use_chroma[k]) continue;
            const int follows = (job->row_y[k] == g_nb_prev_c_row + 1 &&
                                 job->field_id[k] == g_nb_prev_c_field);
            if (follows) {
                if (pq_level < 128) {
                    const float lim = 0.12f * job->gain[k];
                    for (int x = 0; x < CVBS_OUT_W; ++x) {
                        float u = ua_f[x * 4 + k], v = va_f[x * 4 + k];
                        float du = g_nb_prev_u[x] - u, dv = g_nb_prev_v[x] - v;
                        float ad = (du < 0.0f ? -du : du) + (dv < 0.0f ? -dv : dv);
                        if (ad < lim) {
                            u += 0.25f * du;
                            v += 0.25f * dv;
                            ua_f[x * 4 + k] = u;
                            va_f[x * 4 + k] = v;
                        }
                    }
                } else {
                    const float keep = 0.78f * ((float)pq_level * (1.0f / 256.0f));
                    const float lim = 0.60f * job->gain[k];
                    for (int x = 0; x < CVBS_OUT_W; ++x) {
                        float u = ua_f[x * 4 + k], v = va_f[x * 4 + k];
                        float du = g_nb_prev_u[x] - u, dv = g_nb_prev_v[x] - v;
                        float ad = (du < 0.0f ? -du : du) + (dv < 0.0f ? -dv : dv);
                        if (ad < lim) {
                            u += keep * du;
                            v += keep * dv;
                            ua_f[x * 4 + k] = u;
                            va_f[x * 4 + k] = v;
                        }
                    }
                }
            }
            for (int x = 0; x < CVBS_OUT_W; ++x) {
                g_nb_prev_u[x] = ua_f[x * 4 + k];
                g_nb_prev_v[x] = va_f[x * 4 + k];
            }
            g_nb_prev_c_row = job->row_y[k];
            g_nb_prev_c_field = job->field_id[k];
        }

        /* 4. Luma detail recovery: subtract remodulated filtered chroma from c_sig. */
        if (detail_keep > 0.0f) {
            float inv2[4];
            for (unsigned k = 0; k < 4; ++k) {
                inv2[k] = (job->use_chroma[k] && job->gain[k] > 0.25f)
                              ? (2.0f / job->gain[k]) : 0.0f;
            }
            const float32x4_t inv2_v = vld1q_f32(inv2);
            for (int x = 0; x < CVBS_OUT_W; ++x) {
                float32x4_t cs = g_nb_csig[x];
                float32x4_t crem = inv2_v * (g_nb_ua[x] * g_nb_ru[x] - g_nb_va[x] * g_nb_rv[x]);
                float32x4_t lo = vminq_f32(cs, zero);
                float32x4_t hi = vmaxq_f32(cs, zero);
                float32x4_t delta = vminq_f32(vmaxq_f32(cs - crem, lo), hi);
                g_nb_yv[x] = vfmaq_n_f32(g_nb_yv[x], delta, detail_keep);
            }
        }
    } else if (detail_keep > 0.0f && d->sample_rate_hz >= 10000000u) {
        /* Mono / no color subcarrier (>=10 MSPS): restore full composite sharpness when clean. */
        for (int x = 0; x < CVBS_OUT_W; ++x) {
            g_nb_yv[x] = vfmaq_n_f32(g_nb_yv[x], g_nb_csig[x], detail_keep);
        }
    }

    /* 5. Adaptive 7-tap Gaussian horizontal luma LPF (skipped when clean / k == 0). */
    const int k_lpf = (pq_level * 8 + 128) / 256;
    if (k_lpf > 0) {
        const float t0 = d->pq_lpf_taps[k_lpf][0];
        const float t1 = d->pq_lpf_taps[k_lpf][1];
        const float t2 = d->pq_lpf_taps[k_lpf][2];
        const float t3 = d->pq_lpf_taps[k_lpf][3];
        for (int x = 0; x < CVBS_OUT_W; ++x) {
            int xm1 = x > 0 ? x - 1 : 0;
            int xm2 = x > 1 ? x - 2 : 0;
            int xm3 = x > 2 ? x - 3 : 0;
            int xp1 = x < CVBS_OUT_W - 1 ? x + 1 : CVBS_OUT_W - 1;
            int xp2 = x < CVBS_OUT_W - 2 ? x + 2 : CVBS_OUT_W - 1;
            int xp3 = x < CVBS_OUT_W - 3 ? x + 3 : CVBS_OUT_W - 1;
            float32x4_t acc = g_nb_yv[x] * t0;
            acc = vfmaq_n_f32(acc, g_nb_yv[xm1] + g_nb_yv[xp1], t1);
            acc = vfmaq_n_f32(acc, g_nb_yv[xm2] + g_nb_yv[xp2], t2);
            acc = vfmaq_n_f32(acc, g_nb_yv[xm3] + g_nb_yv[xp3], t3);
            g_nb_ytmp[x] = acc;
        }
        for (int x = 0; x < CVBS_OUT_W; ++x) g_nb_yv[x] = g_nb_ytmp[x];
    }

    /* 6. Edge-preserving vertical luma denoise when noisy (AUTO level >= 128 or RESCUE). */
    if (rescue || pq_level >= 128) {
        float t_codes = 4.0f + (26.0f - job->pq_snr_db) * 1.2f;
        if (t_codes < 4.0f) t_codes = 4.0f;
        if (t_codes > 24.0f) t_codes = 24.0f;
        const float T = t_codes * (1.0f / 255.0f);
        const float twoT = 2.0f * T;
        float *yv_f = (float *)g_nb_yv;
        for (unsigned k = 0; k < cnt; ++k) {
            const int follows = (job->row_y[k] == g_nb_prev_y_row + 1 &&
                                 job->field_id[k] == g_nb_prev_y_field);
            if (follows) {
                for (int x = 0; x < CVBS_OUT_W; ++x) {
                    float yv = yv_f[x * 4 + k];
                    float diff = g_nb_prev_y[x] - yv;
                    float ad = diff < 0.0f ? -diff : diff;
                    float w = (ad < T) ? ad : (twoT - ad);
                    if (w > 0.0f) yv += (diff < 0.0f ? -0.5f * w : 0.5f * w);
                    yv_f[x * 4 + k] = yv;
                }
            }
            for (int x = 0; x < CVBS_OUT_W; ++x) g_nb_prev_y[x] = yv_f[x * 4 + k];
            g_nb_prev_y_row = job->row_y[k];
            g_nb_prev_y_field = job->field_id[k];
        }
    } else {
        g_nb_prev_y_row = -9;
    }

    /* 7. Rec.601 YUV -> ARGB8888 and transpose out to the 4 destination rows. */
    for (int x = 0; x < CVBS_OUT_W; ++x) {
        float32x4_t y = g_nb_yv[x];
        if (any_chroma) {
            float32x4_t u = g_nb_ua[x], v = g_nb_va[x];
            uint32x4_t red   = byte4(vfmaq_n_f32(y, v, 1.140f));
            uint32x4_t green = byte4(vfmsq_n_f32(vfmsq_n_f32(y, u, 0.395f), v, 0.581f));
            uint32x4_t blue  = byte4(vfmaq_n_f32(y, u, 2.032f));
            g_nb_rgba[x] = vdupq_n_u32(0xff000000u) | (red << 16) | (green << 8) | blue;
        } else {
            uint32x4_t g8 = byte4(y);
            g_nb_rgba[x] = vdupq_n_u32(0xff000000u) | (g8 << 16) | (g8 << 8) | g8;
        }
    }
    for (int x = 0; x < CVBS_OUT_W; x += 4) {
        uint32x4x4_t out = vld4q_u32((const uint32_t *)(g_nb_rgba + x));
        for (unsigned k = 0; k < cnt; ++k)
            vst1q_u32(job->dst[k] + x, out.val[k]);
    }
    for (unsigned k = 0; k < cnt; ++k)
        temporal_row_apply(d, job->dst[k], job->row_y[k], job->parity[k]);
}

#define CVBS_BATCH_SLOTS 4u
static cvbs_batch batches[CVBS_BATCH_SLOTS];
static unsigned prod_idx;
static int batching;

static inline void mark_batch_rows_done(const cvbs_batch *job)
{
    for (unsigned k = 0; k < job->count; ++k) {
        int y = job->row_y[k];
        if (y >= 0 && y < CVBS_OUT_H_MAX)
            __atomic_store_n(&job->grid->row_done_id[y], job->field_id[k],
                             __ATOMIC_RELEASE);
    }
    void (*rh)(void *, fm_cvbs_demod_t *, int) = job->grid->row_hook;
    if (rh) {
        for (unsigned k = 0; k < job->count; ++k)
            rh(job->grid->row_hook_ctx, job->grid, job->row_y[k]);
    }
}

#ifdef ODJI_CVBS_WORKER
/* One producer (the daemon), one pixel worker and a small FIFO of batches.
 * The worker can lag behind during a rolling-strip blit without blocking the
 * real-time demod thread on every four-row handoff. No worker survives the
 * freestanding daemon's exit_group(). */
static unsigned cons_idx;
static unsigned batch_pending __attribute__((aligned(64)));
static unsigned char pixel_stack[65536] __attribute__((aligned(16)));
static int worker_enabled;

static void batch_futex(unsigned *addr, unsigned op, unsigned val)
{
    register unsigned long x0 __asm__("x0") = (unsigned long)addr;
    register unsigned long x1 __asm__("x1") = op;
    register unsigned long x2 __asm__("x2") = val;
    register unsigned long x3 __asm__("x3") = 0;
    register unsigned long x8 __asm__("x8") = 98; /* futex */
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
}

static __attribute__((used, noreturn)) void pixel_worker(void)
{
#if defined(__aarch64__)
    {
        unsigned long mask = 2UL;
        register unsigned long x0 __asm__("x0") = 0;
        register unsigned long x1 __asm__("x1") = 8;
        register unsigned long x2 __asm__("x2") = (unsigned long)&mask;
        register unsigned long x8 __asm__("x8") = 122;
        __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    }
    {
        register long x0 __asm__("x0") = 0;
        register long x1 __asm__("x1") = 0;
        register long x2 __asm__("x2") = -15;
        register long x8 __asm__("x8") = 140;
        __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    }
    {
        struct { int prio; } sp;
        sp.prio = 55;
        register long x0 __asm__("x0") = 0;
        register long x1 __asm__("x1") = 1; /* SCHED_FIFO */
        register long x2 __asm__("x2") = (long)&sp;
        register long x8 __asm__("x8") = 119;
        __asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    }
#endif
    for (;;) {
        unsigned p = 0;
        /* Brief spin only; a long spin burns CPU between batches. */
        for (int i = 0; i < 256 && !p; ++i)
            p = __atomic_load_n(&batch_pending, __ATOMIC_ACQUIRE);
        if (!p) {
            batch_futex(&batch_pending, 128, 0); /* FUTEX_WAIT_PRIVATE */
            continue;
        }
        cvbs_batch *job = &batches[cons_idx];
        pixel_batch(job);
        mark_batch_rows_done(job);
        cons_idx = (cons_idx + 1u) % CVBS_BATCH_SLOTS;
        __atomic_fetch_sub(&batch_pending, 1u, __ATOMIC_ACQ_REL);
        batch_futex(&batch_pending, 129, 1); /* FUTEX_WAKE_PRIVATE */
    }
}

/* No libc, TLS or heap. The child enters with a fresh aligned stack. */
static __attribute__((naked)) long spawn_worker(unsigned long flags, void *top)
{
    __asm__ volatile("mov x8, #220\n"
                     "svc 0\n"
                     "cbz x0, pixel_worker\n"
                     "ret\n");
}

#ifdef ODJI_CVBS_PIN
static int bind_cpu(unsigned long mask)
{
    register unsigned long x0 __asm__("x0") = 0;
    register unsigned long x1 __asm__("x1") = sizeof(mask);
    register unsigned long x2 __asm__("x2") = (unsigned long)&mask;
    register unsigned long x8 __asm__("x8") = 122;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return (int)x0;
}
#endif
int cvbs_start_worker(void)
{
    if (worker_enabled) return 1;
    prod_idx = 0U;
    cons_idx = 0U;
    batch_pending = 0U;
#ifdef ODJI_CVBS_PIN
    if (bind_cpu(2)) return 0;
#endif
    worker_enabled = spawn_worker(0x50f00, pixel_stack + sizeof pixel_stack) > 0;
#ifdef ODJI_CVBS_PIN
    if (bind_cpu(1)) return 0;
#endif
    return worker_enabled;
}
#endif

static void submit_batch(void)
{
    cvbs_batch *job = &batches[prod_idx];
    if (!job->count) return;
#ifdef ODJI_CVBS_WORKER
    if (worker_enabled) {
        __atomic_fetch_add(&batch_pending, 1u, __ATOMIC_RELEASE);
        batch_futex(&batch_pending, 129, 1); /* FUTEX_WAKE_PRIVATE */
        unsigned next = (prod_idx + 1u) % CVBS_BATCH_SLOTS;
        /* Wait for room before touching the next slot; with four slots the
         * demod thread can run through a rolling-band blit without waiting
         * on every four-row handoff. */
        for (;;) {
            unsigned p = __atomic_load_n(&batch_pending, __ATOMIC_ACQUIRE);
            if (p < CVBS_BATCH_SLOTS) break;
            batch_futex(&batch_pending, 128, p); /* FUTEX_WAIT_PRIVATE */
        }
        prod_idx = next;
        batches[prod_idx].count = 0;
        return;
    }
#endif
    pixel_batch(job);
    mark_batch_rows_done(job);
    job->count = 0;
    prod_idx = (prod_idx + 1u) % CVBS_BATCH_SLOTS;
    batches[prod_idx].count = 0;
}

static void drain_batches(void)
{
    submit_batch();
#ifdef ODJI_CVBS_WORKER
    if (worker_enabled) {
        for (;;) {
            unsigned p = __atomic_load_n(&batch_pending, __ATOMIC_ACQUIRE);
            if (!p) break;
            batch_futex(&batch_pending, 128, p); /* FUTEX_WAIT_PRIVATE */
        }
    }
#endif
}

static void queue_row(fm_cvbs_demod_t *d, uint32_t *dst, float blank,
                      float scale, float bc, float bs, float gain, int flip,
                      int use_chroma, int row_y, uint32_t field_id)
{
    cvbs_batch *job = &batches[prod_idx];
    if (job->count > 0 && (job->pq_mode != (int)d->pq_mode || job->pq_level != d->pq_level)) {
        submit_batch();
        job = &batches[prod_idx];
    }
    unsigned k = job->count++;
    job->grid = d;
    job->pq_mode = (int)d->pq_mode;
    job->pq_level = d->pq_level;
    job->pq_snr_db = d->pq_snr_db;
    job->dst[k] = dst;
    job->blank[k] = blank;
    job->scale[k] = scale;
    job->bc[k] = bc;
    job->bs[k] = bs;
    job->gain[k] = gain;
    job->flip[k] = flip ? -1.0f : 1.0f;
    job->use_chroma[k] = (uint8_t)(use_chroma ? 1 : 0);
    job->row_y[k] = row_y;
    job->parity[k] = d->field_parity & 1;
    job->field_id[k] = field_id;
    for (int i = 0; i < d->px_min_len; ++i) job->samples[k][i] = d->line_buf[i];
    if (job->count == 4) submit_batch();
}
