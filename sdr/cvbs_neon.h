/* Four independent rows in the SIMD lanes. Each chroma IIR still advances
 * one pixel at a time. Apply vertical history in source order.
 * Private to the single-decoder AP8 build. */
#include <arm_neon.h>
#ifdef ODJI_CVBS_PROFILE
#include "cvbs_profile.h"
#endif

enum { CVBS_BATCH_MAX = 1024 };
typedef struct {
    fm_cvbs_demod_t *grid;
    unsigned history, stage[4], slot[4];
    unsigned count;
    uint32_t *dst[4];
    float blank[4], scale[4], bc[4], bs[4], gain[4], flip[4];
    float samples[4][CVBS_BATCH_MAX];
} cvbs_batch;

static inline float32x4_t sample4(const float32x4_t *s, int i, float t)
{
    return vfmaq_n_f32(s[i], s[i+1] - s[i], t);
}

static inline uint32x4_t byte4(float32x4_t v)
{
    return vminq_u32(vcvtq_u32_f32(v * 255.0f + 0.5f), vdupq_n_u32(255));
}

/* Adjacent tap pairs, four independent output columns. The fractional
 * positions are the same ones used by the scalar comb filter. */
static inline float32x4_t luma_taps(const float *line, const int *idx, const float *frac)
{
    float32x4_t a = vcombine_f32(vld1_f32(line+idx[0]), vld1_f32(line+idx[1]));
    float32x4_t b = vcombine_f32(vld1_f32(line+idx[2]), vld1_f32(line+idx[3]));
    float32x4_t lo = vuzp1q_f32(a, b), hi = vuzp2q_f32(a, b);
    return vfmaq_f32(lo, vld1q_f32(frac), hi-lo);
}

static inline void luma_prefix(const fm_cvbs_demod_t *d, uint32_t *dst,
                               float blank, float scale, int width)
{
    for (int x = 0; x < width; x += 4) {
        float32x4_t c = luma_taps(d->line_buf, d->px_idx+x, d->px_frac+x);
        float32x4_t a = luma_taps(d->line_buf, d->px_ip+x, d->px_fpf+x);
        float32x4_t b = luma_taps(d->line_buf, d->px_in+x, d->px_fnf+x);
        c = (c-blank)*scale;
        a = (a-blank)*scale;
        b = (b-blank)*scale;
        uint32x4_t gray = byte4(0.5f*c + 0.25f*(a+b));
        vst1q_u32(dst+x, vdupq_n_u32(0xff000000u) | gray*0x010101u);
    }
}

/* Find the first column that would clamp to the last usable sample.
 * Do not approximate the boundary by rounding the grid index. */
static inline int grid_prefix(const fm_cvbs_demod_t *d)
{
    if (!d->px_lo_ok) return 0;
    int lo = 0, hi = CVBS_OUT_W;
    float limit = (float)(d->line_len - d->sc_margin - 2);
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (d->act_start + mid*d->step <= limit) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static inline uint32x4_t pack_color(float32x4_t y, float32x4_t u, float32x4_t v)
{
    uint32x4_t red = byte4(vfmaq_n_f32(y, v, 1.140f));
    uint32x4_t green = byte4(vfmsq_n_f32(vfmsq_n_f32(y, u, 0.395f), v, 0.581f));
    uint32x4_t blue = byte4(vfmaq_n_f32(y, u, 2.032f));
    return vdupq_n_u32(0xff000000u) | (red << 16) | (green << 8) | blue;
}

/* Save unaveraged IIR output. The addition order matches the scalar ring. */
static inline float32x4_t vertical(float hist[4][CVBS_OUT_W], unsigned slot,
                                   unsigned stage, int x, float32x4_t value)
{
    vst1q_f32(hist[slot]+x, value);
    if (!stage) return value;
    value += vld1q_f32(hist[(slot+3)&3]+x);
    if (stage == 1) return value * 0.5f;
    value += vld1q_f32(hist[(slot+2)&3]+x);
    value += vld1q_f32(hist[(slot+1)&3]+x);
    return value * 0.25f;
}

/* Specialize once per group so clean rows keep their original inner loop. */
static inline __attribute__((always_inline)) void color_tiles(const cvbs_batch *job, int history)
{
    float32x4_t ys[4], us[4], vs[4];
    const fm_cvbs_demod_t *d = job->grid;
    float32x4_t s[CVBS_BATCH_MAX];
    uint32x4_t rgba[4];
    /* Transpose once. Both the half-cycle taps and the centre sample can
     * then be loaded with ordinary contiguous vector loads. */
    for (int i = 0; i < (d->px_min_len+3)/4*4; i += 4) {
        float32x4x4_t r;
        for (int k = 0; k < 4; ++k)
            r.val[k] = vld1q_f32(job->samples[k]+i);
        vst4q_f32((float *)(s+i), r);
    }
    const float32x4_t blank = vld1q_f32(job->blank), scale = vld1q_f32(job->scale);
    const float32x4_t bc = vld1q_f32(job->bc), bs = vld1q_f32(job->bs);
    const float32x4_t gain = vld1q_f32(job->gain), flip = vld1q_f32(job->flip);
    float32x4_t u = vdupq_n_f32(0), v = u;
    /* Keep chroma history across tiles, transpose just four columns at a time. */
    _Static_assert(CVBS_OUT_W % 4 == 0, "whole tiles required");
    for (int base = 0; base < CVBS_OUT_W; base += 4) {
        for (int x = base; x < base + 4; ++x) {
            float32x4_t c = (sample4(s, d->px_idx[x], d->px_frac[x])-blank)*scale;
            float32x4_t a = (sample4(s, d->px_ip[x], d->px_fpf[x])-blank)*scale;
            float32x4_t b = (sample4(s, d->px_in[x], d->px_fnf[x])-blank)*scale;
            float32x4_t y = 0.5f*c + 0.25f*(a+b);
            float32x4_t ru = vfmaq_n_f32(bs*d->lo_sin[x], bc, d->lo_cos[x]);
            float32x4_t rv = vfmaq_n_f32(-bs*d->lo_cos[x], bc, d->lo_sin[x]);
            float32x4_t chroma = gain*(c-y);
            u = vfmaq_n_f32(0.30f*(chroma*ru), u, 0.70f);
            v = vfmaq_n_f32(0.30f*(-chroma*(rv*flip)), v, 0.70f);
            if (history) {
                ys[x-base] = y;
                us[x-base] = u;
                vs[x-base] = v;
            } else {
                rgba[x-base] = pack_color(y, u, v);
            }
        }
        if (history) {
            float32x4x4_t yy = vld4q_f32((const float *)ys);
            float32x4x4_t uu = vld4q_f32((const float *)us);
            float32x4x4_t vv = vld4q_f32((const float *)vs);
            for (unsigned k = 0; k < job->count; ++k) {
                float32x4_t a = uu.val[k], b = vv.val[k];
                if (job->history & (1u << k)) {
                    unsigned slot = job->slot[k], stage = job->stage[k];
                    a = vertical(job->grid->u_hist, slot, stage, base, a);
                    b = vertical(job->grid->v_hist, slot, stage, base, b);
                }
                vst1q_u32(job->dst[k]+base, pack_color(yy.val[k], a, b));
            }
        } else {
            uint32x4x4_t out = vld4q_u32((const uint32_t *)rgba);
            for (unsigned k = 0; k < job->count; ++k)
                vst1q_u32(job->dst[k]+base, out.val[k]);
        }
    }
}

static __attribute__((noinline)) void pixel_batch(const cvbs_batch *job)
{
#ifdef ODJI_CVBS_PROFILE
    uint64_t start = cvbs_ticks();
#endif
    if (job->history) color_tiles(job, 1);
    else color_tiles(job, 0);
#ifdef ODJI_CVBS_PROFILE
    cvbs_batch_ticks += cvbs_ticks() - start;
    cvbs_batches++;
#endif
}

/* A job holds one or two groups of four independent SIMD rows. Only the
 * worker publishes FREE, only the producer publishes READY. Neither side
 * can reuse a slot while the other owns it. Always drain at field boundaries. */
#ifndef ODJI_CVBS_SLOTS
#define ODJI_CVBS_SLOTS 3
#endif
#ifndef ODJI_CVBS_ROWS
#define ODJI_CVBS_ROWS 4
#endif
#ifndef ODJI_CVBS_SPINS
#define ODJI_CVBS_SPINS 4096
#endif
_Static_assert(ODJI_CVBS_SLOTS == 2 || ODJI_CVBS_SLOTS == 3, "use two or three slots");
_Static_assert(ODJI_CVBS_ROWS == 4 || ODJI_CVBS_ROWS == 8, "use four or eight rows");
typedef struct {
    unsigned state __attribute__((aligned(64)));
    cvbs_batch groups[ODJI_CVBS_ROWS / 4] __attribute__((aligned(64)));
    unsigned rows;
} cvbs_job;
#ifdef ODJI_CVBS_WORKER
static cvbs_job jobs[ODJI_CVBS_SLOTS];
#else
static cvbs_job jobs[1];
#endif
static unsigned current;
static int batching;

static void run_job(const cvbs_job *job)
{
    for (unsigned row = 0; row < job->rows; row += 4)
        pixel_batch(&job->groups[row / 4]);
}

#ifdef ODJI_CVBS_WORKER
static unsigned char pixel_stack[65536] __attribute__((aligned(16)));
static int worker_enabled;

/* Bit 0 = ready, bit 1 = the opposite side needs a wakeup. A futex wait
 * compares the marked state in the kernel, so an early wake is harmless. */
enum { FREE_SLOT = 0, READY_SLOT = 1, PARKED = 2 };
static void worker_futex(unsigned *word, unsigned op, unsigned val)
{
    register unsigned long x0 __asm__("x0") = (unsigned long)word;
    register unsigned long x1 __asm__("x1") = op;
    register unsigned long x2 __asm__("x2") = val;
    register unsigned long x3 __asm__("x3") = 0;
    register unsigned long x8 __asm__("x8") = 98;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
}

static void await_slot(unsigned *word, unsigned wanted)
{
    unsigned v;
    for (int i = 0; i < ODJI_CVBS_SPINS; i++) {
        v = __atomic_load_n(word, __ATOMIC_ACQUIRE);
        if ((v & 1u) == wanted) return;
    }
    for (;;) {
        v = __atomic_load_n(word, __ATOMIC_ACQUIRE);
        if ((v & 1u) == wanted) return;
        if (!(v & PARKED) && !__atomic_compare_exchange_n(word, &v, v | PARKED, 0,
                                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) continue;
        worker_futex(word, 128, v | PARKED);
    }
}

static void hand_off(unsigned *word, unsigned next)
{
    unsigned old = __atomic_exchange_n(word, next, __ATOMIC_RELEASE);
    if (old & PARKED) worker_futex(word, 129, 1);
}

static __attribute__((used,noreturn)) void pixel_worker(void)
{
    unsigned slot = 0;
    for (;;) {
        cvbs_job *job = &jobs[slot];
        await_slot(&job->state, READY_SLOT);
        run_job(job);
        hand_off(&job->state, FREE_SLOT);
        slot = (slot + 1) % ODJI_CVBS_SLOTS;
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
#ifdef ODJI_CVBS_PIN
    if (bind_cpu(2)) return 0;
#endif
    worker_enabled = spawn_worker(0x50f00, pixel_stack + sizeof pixel_stack) > 0;
#ifdef ODJI_CVBS_PIN
    if (bind_cpu(1)) return 0;
#endif
    return worker_enabled;
}

static void wait_free(unsigned slot)
{
#ifdef ODJI_CVBS_PROFILE
    uint64_t begin = cvbs_ticks();
#endif
    await_slot(&jobs[slot].state, FREE_SLOT);
#ifdef ODJI_CVBS_PROFILE
    cvbs_wait_ticks += cvbs_ticks() - begin;
#endif
}
#endif

static void submit_batch(void)
{
    cvbs_job *job = &jobs[current];
    if (!job->rows) return;
#ifdef ODJI_CVBS_PROFILE
    cvbs_jobs++;
#endif
#ifdef ODJI_CVBS_WORKER
    if (worker_enabled) {
        hand_off(&job->state, READY_SLOT);
        current = (current + 1) % ODJI_CVBS_SLOTS;
        wait_free(current);
        jobs[current].rows = 0;
        return;
    }
#endif
    run_job(job);
    job->rows = 0;
}

static void drain_batches(void)
{
    submit_batch();
#ifdef ODJI_CVBS_WORKER
    /* One FIFO consumer: finishing the last submitted job covers all prior jobs. */
    if (worker_enabled) wait_free((current + ODJI_CVBS_SLOTS - 1) % ODJI_CVBS_SLOTS);
#endif
}

static void queue_row(fm_cvbs_demod_t *d, uint32_t *dst, float blank,
                      float scale, float bc, float bs, float gain, int flip, int store_hist, int stage)
{
    unsigned row = jobs[current].rows++;
    cvbs_batch *job = &jobs[current].groups[row / 4];
    unsigned k = row % 4;
    if (!k) job->history = 0;
    if (store_hist) {
        job->history |= 1u << k;
        job->slot[k] = d->chroma_hist_idx;
        job->stage[k] = stage;
    }
    job->count = k + 1;
    job->grid = d;
    job->dst[k] = dst;
    job->blank[k] = blank;
    job->scale[k] = scale;
    job->bc[k] = bc;
    job->bs[k] = bs;
    job->gain[k] = gain;
    job->flip[k] = flip ? -1 : 1;
    for (int i = 0; i < d->px_min_len; ++i) job->samples[k][i] = d->line_buf[i];
    if (row + 1 == ODJI_CVBS_ROWS) submit_batch();
}
