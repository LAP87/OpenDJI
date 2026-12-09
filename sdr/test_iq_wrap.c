/*
 * test_iq_wrap.c — host test for the circular DMA snapshot helpers.
 *
 * Verifies that reading a wrapped snapshot as two contiguous segments is
 * bit-identical to rotating the whole buffer and reading it linearly, which is
 * what the old unroll_iq_buf() did.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
#include <time.h>

#include "iq_wrap.h"

/* Reference: rotate the buffer so logical sample 0 is at the front. */
static void rotate_ref(const uint8_t *raw, uint32_t nbytes, uint32_t wrap_off, uint8_t *out)
{
    if (wrap_off == 0u) { memcpy(out, raw, nbytes); return; }
    uint32_t tail = nbytes - wrap_off;
    memcpy(out, raw + wrap_off, tail);
    memcpy(out + tail, raw, wrap_off);
}

/* De-interleave lane-0 I/Q with DC removal, exactly as the daemon does. */
static void extract_linear(const uint8_t *lin, uint32_t npairs, int32_t mi, int32_t mq, int16_t *dst)
{
    const int16_t *s = (const int16_t *)lin;
    for (uint32_t k = 0; k < npairs; k++) {
        dst[2u * k + 0u] = (int16_t)((int32_t)s[4u * k + 0u] - mi);
        dst[2u * k + 1u] = (int16_t)((int32_t)s[4u * k + 1u] - mq);
    }
}

/* The new path: two contiguous segments, no copy. */
static void extract_two_seg(const uint8_t *raw, uint32_t nbytes, uint32_t wrap_off,
                            int32_t mi, int32_t mq, int16_t *dst)
{
    uint32_t n1;
    uint32_t n0 = iq_seg_pairs(nbytes, wrap_off, &n1);
    const int16_t *p0 = (const int16_t *)(raw + wrap_off);
    const int16_t *p1 = (const int16_t *)raw;
    uint32_t out = 0;
    for (uint32_t k = 0; k < n0; k++) {
        dst[2u * out + 0u] = (int16_t)((int32_t)p0[4u * k + 0u] - mi);
        dst[2u * out + 1u] = (int16_t)((int32_t)p0[4u * k + 1u] - mq);
        out++;
    }
    for (uint32_t k = 0; k < n1; k++) {
        dst[2u * out + 0u] = (int16_t)((int32_t)p1[4u * k + 0u] - mi);
        dst[2u * out + 1u] = (int16_t)((int32_t)p1[4u * k + 1u] - mq);
        out++;
    }
}

int main(void)
{
    /* --- iq_wrap_offset --- */
    assert(iq_wrap_offset(IQ_RING_BASE + 8u, 4096u) == 0u);        /* bit0 clear */
    assert(iq_wrap_offset(IQ_RING_BASE + 9u, 4096u) == 8u);        /* bit0 set */
    assert(iq_wrap_offset(IQ_RING_BASE + 9u, 8u) == 0u);           /* off >= nbytes */
    assert(iq_wrap_offset(IQ_RING_BASE + 1u, 4096u) == 0u);        /* off == 0 */
    assert(iq_wrap_offset(0u, 4096u) == 0u);                       /* below base */

    /* --- segment split --- */
    uint32_t n1 = 99u;
    assert(iq_seg_pairs(8000u, 0u, &n1) == 1000u && n1 == 0u);
    assert(iq_seg_pairs(8000u, 2000u, &n1) == 750u && n1 == 250u);
    assert(iq_seg_pairs(8000u, 7992u, &n1) == 1u && n1 == 999u);

    /* --- full equivalence over a range of wrap offsets --- */
    enum { NPAIRS = 1024 };
    const uint32_t nbytes = NPAIRS * 8u;
    static uint8_t raw[NPAIRS * 8u];
    static uint8_t lin[NPAIRS * 8u];
    static int16_t a[NPAIRS * 2], b[NPAIRS * 2];

    for (uint32_t i = 0; i < nbytes; i++) raw[i] = (uint8_t)((i * 37u + (i >> 3)) & 0xffu);

    const uint32_t offsets[] = { 0u, 8u, 16u, 2000u, 4096u, 8184u };
    for (size_t oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); oi++) {
        uint32_t off = offsets[oi];
        rotate_ref(raw, nbytes, off, lin);

        extract_linear(lin, NPAIRS, 123, -77, a);
        extract_two_seg(raw, nbytes, off, 123, -77, b);
        assert(memcmp(a, b, sizeof(a)) == 0);

        /* iq_s16_at must agree with the rotated buffer for every sample/word. */
        for (uint32_t k = 0; k < NPAIRS; k++) {
            for (uint32_t w = 0; w < 4u; w++) {
                int16_t want = ((const int16_t *)lin)[4u * k + w];
                assert(iq_s16_at(raw, nbytes, off, k, w) == want);
            }
        }
    }

    /* --- DC/energy measure over the first 4096 logical samples must match --- */
    for (size_t oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); oi++) {
        uint32_t off = offsets[oi];
        rotate_ref(raw, nbytes, off, lin);
        const int16_t *l = (const int16_t *)lin;
        uint32_t nm = NPAIRS < 4096u ? NPAIRS : 4096u;
        int64_t lsi = 0, lsq = 0, lei = 0, leq = 0;
        for (uint32_t k = 0; k < nm; k++) {
            lsi += l[4u * k + 0u]; lsq += l[4u * k + 1u];
            lei += l[4u * k + 2u]; leq += l[4u * k + 3u];
        }
        int32_t lmi = (int32_t)(lsi / (int64_t)nm), lmq = (int32_t)(lsq / (int64_t)nm);
        int32_t lei_m = (int32_t)(lei / (int64_t)nm), leq_m = (int32_t)(leq / (int64_t)nm);
        uint64_t le0 = 0, le1 = 0;
        for (uint32_t k = 0; k < nm; k++) {
            int32_t di0 = l[4u * k + 0u] - lmi, dq0 = l[4u * k + 1u] - lmq;
            int32_t di1 = l[4u * k + 2u] - lei_m, dq1 = l[4u * k + 3u] - leq_m;
            le0 += (uint64_t)(di0 * di0 + dq0 * dq0);
            le1 += (uint64_t)(di1 * di1 + dq1 * dq1);
        }

        uint32_t sn1;
        uint32_t sn0 = iq_seg_pairs(nbytes, off, &sn1);
        const int16_t *p0 = (const int16_t *)(raw + off);
        const int16_t *p1 = (const int16_t *)raw;
        int64_t ssi = 0, ssq = 0, sei = 0, seq = 0;
        uint32_t take = sn0 < nm ? sn0 : nm;
        for (uint32_t k = 0; k < take; k++) {
            ssi += p0[4u * k + 0u]; ssq += p0[4u * k + 1u];
            sei += p0[4u * k + 2u]; seq += p0[4u * k + 3u];
        }
        for (uint32_t k = 0; k < nm - take; k++) {
            ssi += p1[4u * k + 0u]; ssq += p1[4u * k + 1u];
            sei += p1[4u * k + 2u]; seq += p1[4u * k + 3u];
        }
        assert(ssi == lsi && ssq == lsq && sei == lei && seq == leq);
        int32_t smi = (int32_t)(ssi / (int64_t)nm), smq = (int32_t)(ssq / (int64_t)nm);
        int32_t smi2 = (int32_t)(sei / (int64_t)nm), smq2 = (int32_t)(seq / (int64_t)nm);
        uint64_t se0 = 0, se1 = 0;
        for (uint32_t k = 0; k < take; k++) {
            int32_t di0 = p0[4u * k + 0u] - smi, dq0 = p0[4u * k + 1u] - smq;
            int32_t di1 = p0[4u * k + 2u] - smi2, dq1 = p0[4u * k + 3u] - smq2;
            se0 += (uint64_t)(di0 * di0 + dq0 * dq0);
            se1 += (uint64_t)(di1 * di1 + dq1 * dq1);
        }
        for (uint32_t k = 0; k < nm - take; k++) {
            int32_t di0 = p1[4u * k + 0u] - smi, dq0 = p1[4u * k + 1u] - smq;
            int32_t di1 = p1[4u * k + 2u] - smi2, dq1 = p1[4u * k + 3u] - smq2;
            se0 += (uint64_t)(di0 * di0 + dq0 * dq0);
            se1 += (uint64_t)(di1 * di1 + dq1 * dq1);
        }
        assert(se0 == le0 && se1 == le1);
    }

    /* --- cost of the copy the two-segment path removes (1.9 MB window) --- */
    {
        enum { BIG = 0x1e0000 };
        static uint8_t big[BIG], tmp[BIG];
        static int16_t out_big[(BIG / 8) * 2];
        for (uint32_t i = 0; i < BIG; i++) big[i] = (uint8_t)(i * 7u);
        const uint32_t off = 0x0f0000u;
        struct timespec t0, t1;
        const int R = 200;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int r = 0; r < R; r++) {
            uint32_t tail = BIG - off;
            memcpy(tmp, big + off, tail);      /* unroll_iq_buf: tail -> tmp   */
            memcpy(tmp + tail, big, off);      /* unroll_iq_buf: head -> tmp   */
            memcpy(big, tmp, BIG);             /* unroll_iq_buf: tmp -> ring   */
            extract_linear(big, BIG / 8u, 0, 0, out_big);
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double rot_ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) * 1e-6;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int r = 0; r < R; r++) extract_two_seg(big, BIG, off, 0, 0, out_big);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double seg_ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) * 1e-6;
        printf("iq_wrap host test: PASS (6 offsets x %d samples, bit-identical to rotate)\n", NPAIRS);
        printf("  1.9 MB window: rotate+extract %.3f ms -> two-segment extract %.3f ms (%.2fx)\n",
               rot_ms / R, seg_ms / R, rot_ms / seg_ms);
    }
    return 0;
}
