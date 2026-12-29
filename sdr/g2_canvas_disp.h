/*
 * g2_canvas_disp.h - static-scene row placement check for g2_canvas_mon.
 *
 * The frame rate and the black-band statistics of the monitor cannot tell a
 * field drawn at the right rows from one drawn 31 rows too high: both count
 * as one published frame, and a hole filled from history leaves no black
 * band.  With a static scene in front of the camera every published frame
 * repeats the ones before it, so a block of rows that matches the running
 * reference clearly better at another vertical offset than at its own was
 * drawn in the wrong place.
 *
 * Each canvas row is reduced to 16 horizontal luma means (40 pixels each).
 * The reference is a slow running mean of those signatures.  A block of 24
 * canvas rows (16 field rows) is examined when its distance to the reference
 * exceeds three times its own running baseline:
 *
 *   displaced  the block matches the reference at least twice as well at a
 *              vertical offset of 2..72 canvas rows (up to 48 field rows);
 *   corrupt    no offset explains it (noise burst, torn rows, or the scene
 *              itself changed).
 *
 * Limits: the scene and the camera must not move; a block without vertical
 * detail cannot show a displacement (see valid_blocks); one field row is 1.5
 * canvas rows, so a one-row slip is below the resolution of this check.
 *
 * Pure integer code without libc: it is built into the freestanding monitor
 * and into a host unit test (test_g2_canvas_disp.c).
 */
#ifndef G2_CANVAS_DISP_H
#define G2_CANVAS_DISP_H

#define G2D_H 360
#define G2D_BINS 16
#define G2D_BIN_PX 40
#define G2D_BLK 24
#define G2D_NBLK (G2D_H / G2D_BLK)
#define G2D_MAX_SHIFT 72
#define G2D_MIN_SHIFT 2
#define G2D_PRIME 32            /* frames before the first verdict */
#define G2D_REPRIME 30          /* consecutive flagged frames: the scene moved */
#define G2D_TERMS (G2D_BLK * G2D_BINS)

typedef struct {
    unsigned short ref[G2D_H][G2D_BINS];   /* reference signature, x64 */
    unsigned char cur[G2D_H][G2D_BINS];    /* signature of the frame being read */
    unsigned base[G2D_NBLK];               /* running block distance, x16 */
    unsigned n_ref;                        /* frames in the reference so far */
    unsigned flagged_run;
    unsigned reprimes;
} g2_disp_t;

typedef struct {
    unsigned primed;          /* 0: still building the reference, no verdict */
    unsigned valid_blocks;    /* blocks in which a displacement would show */
    unsigned disp_blocks;     /* blocks that match better at another offset */
    unsigned corrupt_blocks;  /* blocks that changed without such a match */
    unsigned first_row;       /* first canvas row of the first displaced block */
    int shift;                /* its offset in canvas rows; > 0: drawn too high */
} g2_disp_res_t;

static inline unsigned g2d_absdiff(unsigned a, unsigned b) { return a > b ? a - b : b - a; }

/* Store one canvas row: bin_sum[b] is the luma sum of 40 pixels. */
static inline void g2_disp_row(g2_disp_t *s, unsigned y, const unsigned *bin_sum)
{
    if (y >= G2D_H) return;
    for (unsigned b = 0; b < G2D_BINS; b++) {
        unsigned v = bin_sum[b] / G2D_BIN_PX;
        s->cur[y][b] = (unsigned char)(v > 255u ? 255u : v);
    }
}

/* Distance of block rows [y0, y0 + 24) of the frame to the reference rows
 * [y0 + shift, ...). */
static unsigned g2d_block_sad(const g2_disp_t *s, unsigned y0, int shift)
{
    unsigned sad = 0;
    for (unsigned y = y0; y < y0 + G2D_BLK; y++) {
        const unsigned char *c = s->cur[y];
        const unsigned short *r = s->ref[(unsigned)((int)y + shift)];
        for (unsigned b = 0; b < G2D_BINS; b++) sad += g2d_absdiff(c[b], r[b] >> 6);
    }
    return sad;
}

/* Vertical detail of the reference inside a block: its distance to itself
 * four canvas rows away. */
static unsigned g2d_block_detail(const g2_disp_t *s, unsigned y0)
{
    unsigned sad = 0;
    const int d = (y0 + G2D_BLK + 4 <= G2D_H) ? 4 : -4;
    for (unsigned y = y0; y < y0 + G2D_BLK; y++) {
        const unsigned short *a = s->ref[y];
        const unsigned short *r = s->ref[(unsigned)((int)y + d)];
        for (unsigned b = 0; b < G2D_BINS; b++) sad += g2d_absdiff(a[b] >> 6, r[b] >> 6);
    }
    return sad;
}

static void g2d_ref_update(g2_disp_t *s, unsigned rate_shift)
{
    for (unsigned y = 0; y < G2D_H; y++) {
        for (unsigned b = 0; b < G2D_BINS; b++) {
            int tgt = (int)s->cur[y][b] << 6;
            int ref = (int)s->ref[y][b];
            ref += (tgt - ref) >> rate_shift;
            s->ref[y][b] = (unsigned short)ref;
        }
    }
}

static void g2_disp_reset(g2_disp_t *s)
{
    s->n_ref = 0;
    s->flagged_run = 0;
    for (unsigned k = 0; k < G2D_NBLK; k++) s->base[k] = 0;
}

/* Judge the frame stored by g2_disp_row(). */
static void g2_disp_frame(g2_disp_t *s, g2_disp_res_t *r)
{
    r->primed = 0;
    r->valid_blocks = r->disp_blocks = r->corrupt_blocks = 0;
    r->first_row = 0;
    r->shift = 0;
    if (s->n_ref == 0) {
        for (unsigned y = 0; y < G2D_H; y++)
            for (unsigned b = 0; b < G2D_BINS; b++)
                s->ref[y][b] = (unsigned short)((unsigned)s->cur[y][b] << 6);
        s->n_ref = 1;
        return;
    }
    if (s->n_ref < G2D_PRIME) {
        /* Second half of the priming: learn the normal block distance. */
        if (s->n_ref >= G2D_PRIME / 2) {
            for (unsigned k = 0; k < G2D_NBLK; k++) {
                unsigned sad = g2d_block_sad(s, k * G2D_BLK, 0) << 4;
                s->base[k] = s->base[k] ? s->base[k] + (((int)sad - (int)s->base[k]) >> 2) : sad;
            }
        }
        g2d_ref_update(s, 3);
        s->n_ref++;
        return;
    }
    r->primed = 1;
    unsigned sad0[G2D_NBLK];
    unsigned flagged = 0;
    for (unsigned k = 0; k < G2D_NBLK; k++) {
        const unsigned y0 = k * G2D_BLK;
        const unsigned base = s->base[k] >> 4;
        const unsigned thr = 3u * base + 2u * G2D_TERMS;
        /* A block is "valid" when moving it four canvas rows would already
         * trip the threshold below. */
        if (g2d_block_detail(s, y0) > thr) r->valid_blocks++;
        sad0[k] = g2d_block_sad(s, y0, 0);
        if (sad0[k] <= thr) continue;
        unsigned best = 0xffffffffu;
        int best_s = 0;
        for (int sh = -G2D_MAX_SHIFT; sh <= G2D_MAX_SHIFT; sh++) {
            if (sh > -G2D_MIN_SHIFT && sh < G2D_MIN_SHIFT) continue;
            if ((int)y0 + sh < 0 || (int)y0 + G2D_BLK + sh > G2D_H) continue;
            const unsigned sad = g2d_block_sad(s, y0, sh);
            if (sad < best) { best = sad; best_s = sh; }
        }
        flagged++;
        if (best != 0xffffffffu && best * 2u < sad0[k]) {
            if (!r->disp_blocks) { r->first_row = y0; r->shift = best_s; }
            r->disp_blocks++;
        } else {
            r->corrupt_blocks++;
        }
        sad0[k] = 0xffffffffu;   /* not a sample of the normal distance */
    }
    if (flagged) {
        if (++s->flagged_run >= G2D_REPRIME) {
            /* Every frame differs from the reference: the scene or the camera
             * moved.  Start over instead of reporting it forever. */
            g2_disp_reset(s);
            s->reprimes++;
        }
        return;
    }
    s->flagged_run = 0;
    for (unsigned k = 0; k < G2D_NBLK; k++) {
        const int sad = (int)(sad0[k] << 4);
        s->base[k] = (unsigned)((int)s->base[k] + ((sad - (int)s->base[k]) >> 4));
    }
    g2d_ref_update(s, 5);
}

#endif /* G2_CANVAS_DISP_H */
