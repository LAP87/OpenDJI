/*
 * test_canvas_shm_strips.c — rolling-strip publisher/protocol + legacy reader
 * compatibility and concurrency tests.  Link with fm_cvbs_demod.c.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include "canvas_shm.h"
#include "fm_cvbs_demod.h"
#include "canvas_strip_pub.h"

static uint32_t g_test_now = 1000u;
static uint32_t test_now(void *ctx) { (void)ctx; return g_test_now++; }

static int fails;
#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static uint32_t field_pixel(uint32_t field, uint32_t src_row, int x)
{
    uint32_t r = (field * 37u + src_row * 3u + (uint32_t)x) & 0xffu;
    uint32_t g = (field * 17u + src_row * 5u) & 0xffu;
    uint32_t b = (field * 53u + (uint32_t)x * 2u) & 0xffu;
    return 0xff000000u | (r << 16) | (g << 8) | b;
}

static uint32_t field_uniform(uint32_t field)
{
    uint32_t v = (field * 29u + 7u) & 0xffu;
    uint32_t w = (field * 71u + 19u) & 0xffu;
    return 0xff000000u | (v << 16) | ((w & 0xffu) << 8) | ((v ^ w) & 0xffu);
}

static void fill_row_uniform(uint32_t *row, uint32_t px)
{
    for (uint32_t x = 0; x < ODJI_CANVAS_W; x++) row[x] = px;
}

static void fill_fb_pattern(fm_cvbs_demod_t *d, uint32_t field)
{
    for (int y = 0; y < d->out_h; y++)
        for (int x = 0; x < 640; x++)
            d->fb[y * 640 + x] = field_pixel(field, (uint32_t)y, x);
}

static void setup_geom(fm_cvbs_demod_t *d, int pal,
                       int pq_mode, int par_vshift, int parity)
{
    memset(d->row_written, 0, sizeof d->row_written);
    memset(d->row_blank, 0, sizeof d->row_blank);
    memset(d->row_interp, 0, sizeof d->row_interp);
    d->out_h = pal ? 288 : 240;
    d->detected_std = (cvbs_std_t)(pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
    d->pq_mode = (cvbs_pq_mode_t)pq_mode;
    d->par_vshift = par_vshift;
    d->field_parity = parity;
    d->first_active = pal ? 24 : 20;
    d->hsync_locked = 1;
    d->color_locked = 1;
    d->rows_last_field = (uint16_t)d->out_h;
    d->est_snr_db = 28.0f;
}

static int cov_all_set(const odji_u32 *cov, uint32_t nbits)
{
    for (uint32_t b = 0; b < nbits; b++)
        if (!(cov[b >> 5] & (1u << (b & 31u)))) return 0;
    return 1;
}

static void test_layout_and_seed(void)
{
    odji_canvas_shm_ext_t *ext = mmap(NULL, sizeof(*ext), PROT_READ | PROT_WRITE,
                                     MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK(ext != MAP_FAILED);
    memset(ext, 0, sizeof(*ext));
    static uint32_t legacy_px[ODJI_CANVAS_PIXELS];
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) legacy_px[i] = 0xff123456u;
    odji_canvas_shm_publish_field(&ext->base, 1u, 5804u, -42, 0u, 90u,
                                  legacy_px, 7u, 1234u, 99u);
    static odji_canvas_shm_t snap;
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 3) == 0);
    CHECK(snap.hdr.reserved[1] == 7u && snap.hdr.reserved[2] == 1234u);
    CHECK(snap.pixels[0] == legacy_px[0] && snap.pixels[ODJI_CANVAS_PIXELS - 1] == legacy_px[ODJI_CANVAS_PIXELS - 1]);

    strip_pub_t p;
    strip_pub_init(&p, ext, 8u, 180u, 0xabcdu, test_now, NULL);
    CHECK(ext->strips.hdr.magic == ODJI_CANVAS_STRIP_MAGIC);
    CHECK(ext->strips.hdr.version == ODJI_CANVAS_STRIP_VERSION);
    CHECK(ext->strips.hdr.band_count == 8u);
    CHECK(ext->base.hdr.reserved[4] == ODJI_CANVAS_STRIP_FEATURE);
    CHECK((ext->base.hdr.seq & 1u) == 1u);
    /* Old reader must hold while the new daemon waits for its first good field. */
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 2) != 0);
    /* The initial push_gap/reset_line abort occurs before any pixels exist and
     * must not mark the startup hold as a dirty mixed field. */
    strip_pub_abort(&p);
    CHECK(p.legacy_open && !p.legacy_dirty && !p.field_active);

    fm_cvbs_demod_t *d = calloc(1, sizeof(*d));
    CHECK(d != NULL);
    setup_geom(d, 0, (int)CVBS_PQ_SHARP, 0, 0);
    fill_fb_pattern(d, 1u);
    memset(d->row_written, 1, sizeof d->row_written);
    d->rows_last_field = 240u;
    strip_pub_field_final(&p, d);
    CHECK(p.frames_final == 1u);
    CHECK(ext->base.hdr.reserved[1] == 1u);
    CHECK((ext->base.hdr.seq & 1u) == 0u);
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 3) == 0);
    CHECK(snap.hdr.reserved[1] == 1u && snap.hdr.reserved[3] == 0xabcdu);

    uint32_t ref[ODJI_CANVAS_PIXELS];
    fm_cvbs_blit_fb_640x360(d->fb, d->out_h, (int)d->pq_mode, d->par_vshift,
                            ref, ODJI_CANVAS_W);
    CHECK(memcmp(snap.pixels, ref, sizeof ref) == 0);
    for (uint32_t i = 0; i < 8u; i++) {
        odji_canvas_strip_band_t bd;
        static uint32_t stage[ODJI_CANVAS_STRIP_MAX_ROWS * ODJI_CANVAS_W];
        CHECK(odji_canvas_strip_read_band(ext, i, &bd, stage) == 0);
        uint32_t r0 = (i * ODJI_CANVAS_H) / 8u;
        uint32_t r1 = ((i + 1u) * ODJI_CANVAS_H) / 8u;
        CHECK(bd.epoch == 0xabcdu && bd.field_id == 1u && bd.revision == 0u);
        CHECK(bd.row0 == r0 && bd.row1 == r1);
        CHECK((bd.flags & ODJI_STRIP_FLAG_FINAL) != 0u);
        CHECK((bd.flags & ODJI_STRIP_FLAG_PARTIAL) == 0u);
        CHECK(cov_all_set(bd.coverage, r1 - r0));
        int sh = 0, st = 0, pv = 0, par = 0, pq = 0;
        odji_canvas_geometry_unpack(bd.geometry, &sh, &st, &par, &pv, &pq);
        CHECK(sh == 240 && st == (int)CVBS_STD_NTSC && par == 0 && pv == 0 && pq == (int)CVBS_PQ_SHARP);
        for (uint32_t r = r0; r < r1; r++) {
            const uint32_t *src = &ref[r * ODJI_CANVAS_W];
            const uint32_t *got = &stage[(size_t)(r - r0) * ODJI_CANVAS_W];
            CHECK(memcmp(src, got, ODJI_CANVAS_W * sizeof(uint32_t)) == 0);
        }
    }
    free(d);
    munmap(ext, sizeof(*ext));
}

static void test_rolling_order_and_repair(void)
{
    odji_canvas_shm_ext_t *ext = mmap(NULL, sizeof(*ext), PROT_READ | PROT_WRITE,
                                     MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    memset(ext, 0, sizeof(*ext));
    strip_pub_t p;
    strip_pub_init(&p, ext, 8u, 180u, 0x55u, test_now, NULL);
    fm_cvbs_demod_t *d = calloc(1, sizeof(*d));
    CHECK(d != NULL);
    static uint32_t stage[ODJI_CANVAS_STRIP_MAX_ROWS * ODJI_CANVAS_W];
    static uint32_t ref[ODJI_CANVAS_PIXELS];
    static odji_canvas_shm_t snap;

    /* Seed with field 1 (pseudo field final). */
    setup_geom(d, 0, (int)CVBS_PQ_SHARP, 0, 0);
    fill_fb_pattern(d, 1u);
    memset(d->row_written, 1, sizeof d->row_written);
    strip_pub_field_final(&p, d);
    CHECK((ext->base.hdr.seq & 1u) == 0u);
    memcpy(ref, ext->base.pixels, sizeof ref);

    /* Field 2: rolling publication with geometry/PQ parity metadata. */
    setup_geom(d, 0, (int)CVBS_PQ_AUTO, 1, 1);
    memset(d->row_written, 0, sizeof d->row_written);
    strip_pub_field_start(&p, d);
    CHECK(p.field_active && p.allow_roll && p.current_field_id == 2u);
    uint32_t ready_row[8], row0[8], row1[8];
    for (uint32_t b = 0; b < 8u; b++) {
        row0[b] = (b * ODJI_CANVAS_H) / 8u;
        row1[b] = ((b + 1u) * ODJI_CANVAS_H) / 8u;
        ready_row[b] = (uint32_t)fm_cvbs_blit_src_max_row(
            d->out_h, (int)d->pq_mode, d->par_vshift, (int)row0[b], (int)row1[b]);
    }
    uint32_t ev_prev = __atomic_load_n(&ext->base.hdr.reserved[5], __ATOMIC_ACQUIRE);
    uint32_t pub_seen = 0;
    for (int y = 0; y < d->out_h; y++) {
        for (int x = 0; x < 640; x++)
            d->fb[y * 640 + x] = field_pixel(2u, (uint32_t)y, x);
        d->row_written[y] = 1;
        d->cur_line = d->first_active + y;
        strip_pub_row(&p, d);
        uint32_t ev = __atomic_load_n(&ext->base.hdr.reserved[5], __ATOMIC_ACQUIRE);
        if (ev != ev_prev) {
            CHECK((ext->base.hdr.seq & 1u) == 1u);
            ev_prev = ev;
        }
        while (pub_seen < 8u && ready_row[pub_seen] <= (uint32_t)y) {
            odji_canvas_strip_band_t bd;
            CHECK(odji_canvas_strip_read_band(ext, pub_seen, &bd, stage) == 0);
            CHECK(bd.field_id == 2u && bd.revision == 0u);
            CHECK((bd.flags & ODJI_STRIP_FLAG_PARTIAL) != 0u);
            CHECK((bd.flags & ODJI_STRIP_FLAG_PARITY) != 0u);
            CHECK((bd.flags & ODJI_STRIP_FLAG_PAL) == 0u);
            CHECK(bd.row0 == row0[pub_seen] && bd.row1 == row1[pub_seen]);
            CHECK(cov_all_set(bd.coverage, row1[pub_seen] - row0[pub_seen]));
            int sh = 0, st = 0, par = 0, pv = 0, pq = 0;
            odji_canvas_geometry_unpack(bd.geometry, &sh, &st, &par, &pv, &pq);
            CHECK(sh == 240 && par == 1 && pv == 1 && pq == (int)CVBS_PQ_AUTO);
            fm_cvbs_blit_fb_640x360(d->fb, d->out_h, (int)d->pq_mode,
                                    d->par_vshift, ref, ODJI_CANVAS_W);
            for (uint32_t r = row0[pub_seen]; r < row1[pub_seen]; r++) {
                const uint32_t *want = &ref[r * ODJI_CANVAS_W];
                const uint32_t *got = &stage[(size_t)(r - row0[pub_seen]) * ODJI_CANVAS_W];
                CHECK(memcmp(want, got, ODJI_CANVAS_W * sizeof(uint32_t)) == 0);
            }
            pub_seen++;
        }
        CHECK(pub_seen <= 8u);
    }
    CHECK(pub_seen == 8u);
    CHECK((ext->base.hdr.seq & 1u) == 1u);
    uint64_t repairs_before = p.bands_repair;
    strip_pub_field_final(&p, d);
    CHECK(p.frames_final == 2u);
    CHECK(p.bands_repair == repairs_before);
    CHECK((ext->base.hdr.seq & 1u) == 0u);
    CHECK(ext->base.hdr.reserved[1] == 2u);
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 3) == 0);
    fm_cvbs_blit_fb_640x360(d->fb, d->out_h, (int)d->pq_mode, d->par_vshift,
                            ref, ODJI_CANVAS_W);
    CHECK(memcmp(snap.pixels, ref, sizeof ref) == 0);
    memcpy(ref, snap.pixels, sizeof ref);

    /* Field 3: small 2-row hole repaired at field end + 50-row hole left held. */
    setup_geom(d, 0, (int)CVBS_PQ_AUTO, 1, 0);
    memset(d->row_written, 0, sizeof d->row_written);
    memset(d->row_interp, 0, sizeof d->row_interp);
    strip_pub_field_start(&p, d);
    CHECK(p.current_field_id == 3u);
    ev_prev = __atomic_load_n(&ext->base.hdr.reserved[5], __ATOMIC_ACQUIRE);
    (void)ev_prev;
    int hole_a0 = 12, hole_a1 = 14;
    int hole_b0 = 110, hole_b1 = 160;
    for (int y = 0; y < d->out_h; y++) {
        int missing = (y >= hole_a0 && y < hole_a1) ||
                      (y >= hole_b0 && y < hole_b1);
        if (!missing) {
            for (int x = 0; x < 640; x++)
                d->fb[y * 640 + x] = field_pixel(3u, (uint32_t)y, x);
            d->row_written[y] = 1;
        }
        d->cur_line = d->first_active + y;
        strip_pub_row(&p, d);
    }
    CHECK(p.next_band == 8u);
    {
        odji_canvas_strip_band_t bd;
        CHECK(odji_canvas_strip_read_band(ext, 0, &bd, stage) == 0);
        uint32_t n = bd.row1 - bd.row0;
        CHECK(!cov_all_set(bd.coverage, n));
        int found_uncovered = 0;
        for (uint32_t y = bd.row0; y < bd.row1; y++) {
            uint32_t bit = y - bd.row0;
            if (bd.coverage[bit >> 5] & (1u << (bit & 31u))) continue;
            found_uncovered = 1;
            CHECK(memcmp(&ext->base.pixels[y * ODJI_CANVAS_W],
                         &ref[y * ODJI_CANVAS_W],
                         ODJI_CANVAS_W * sizeof(uint32_t)) == 0);
        }
        CHECK(found_uncovered);
    }
    for (int y = hole_a0; y < hole_a1; y++) {
        for (int x = 0; x < 640; x++)
            d->fb[y * 640 + x] = 0xff00ff00u | (uint32_t)((y & 0xff) << 8);
        d->row_interp[y] = 1;
    }
    d->rows_last_field = (uint16_t)(d->out_h - 2 - (hole_b1 - hole_b0));
    uint64_t rep0 = p.bands_repair;
    strip_pub_field_final(&p, d);
    CHECK(p.bands_repair > rep0);
    CHECK((ext->base.hdr.seq & 1u) == 0u);
    CHECK(ext->base.hdr.reserved[1] == 3u);
    static uint32_t prev_ref[ODJI_CANVAS_PIXELS];
    static uint32_t expected[ODJI_CANVAS_PIXELS];
    memcpy(prev_ref, ref, sizeof prev_ref);            /* field 2 snapshot */
    fm_cvbs_blit_fb_640x360(d->fb, d->out_h, (int)d->pq_mode, d->par_vshift,
                            ref, ODJI_CANVAS_W);       /* field 3 full blit */
    memcpy(expected, prev_ref, sizeof expected);
    int saw_repair = 0;
    for (uint32_t b = 0; b < 8u; b++) {
        odji_canvas_strip_band_t bd;
        CHECK(odji_canvas_strip_read_band(ext, b, &bd, stage) == 0);
        if (bd.field_id != 3u) {
            CHECK(bd.field_id == 2u);                  /* zero-coverage band held */
            continue;
        }
        if (bd.revision > 0u) {
            saw_repair++;
            CHECK((bd.flags & ODJI_STRIP_FLAG_REPAIR) != 0u);
            CHECK((bd.flags & ODJI_STRIP_FLAG_FINAL) != 0u);
        }
        if (bd.row0 <= 200u && bd.row1 > 200u) {
            uint32_t y = 200u;
            uint32_t bit = y - bd.row0;
            CHECK(!(bd.coverage[bit >> 5] & (1u << (bit & 31u))));
        }
        for (uint32_t y = bd.row0; y < bd.row1; y++) {
            uint32_t bit = y - bd.row0;
            if (!(bd.coverage[bit >> 5] & (1u << (bit & 31u)))) continue;
            memcpy(&expected[y * ODJI_CANVAS_W], &ref[y * ODJI_CANVAS_W],
                   ODJI_CANVAS_W * sizeof(uint32_t));
        }
    }
    CHECK(saw_repair > 0);
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 3) == 0);
    CHECK(memcmp(snap.pixels, expected, sizeof expected) == 0);
    memcpy(ref, expected, sizeof ref);

    /* Field 4: abort after provisional publication -> legacy stays odd, next
     * good field performs a recovery full-field publication and unblocks. */
    setup_geom(d, 0, (int)CVBS_PQ_AUTO, 1, 0);
    memset(d->row_written, 0, sizeof d->row_written);
    strip_pub_field_start(&p, d);
    for (int y = 0; y < 60; y++) {
        for (int x = 0; x < 640; x++)
            d->fb[y * 640 + x] = field_pixel(4u, (uint32_t)y, x);
        d->row_written[y] = 1;
        d->cur_line = d->first_active + y;
        strip_pub_row(&p, d);
    }
    CHECK(p.legacy_open && (ext->base.hdr.seq & 1u) == 1u);
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 1) != 0);
    strip_pub_abort(&p);
    CHECK(p.legacy_dirty && !p.field_active);
    CHECK((ext->base.hdr.seq & 1u) == 1u);
    setup_geom(d, 0, (int)CVBS_PQ_SHARP, 0, 0);
    fill_fb_pattern(d, 5u);
    memset(d->row_written, 1, sizeof d->row_written);
    memset(d->row_interp, 0, sizeof d->row_interp);
    d->rows_last_field = 240u;
    strip_pub_field_final(&p, d);
    CHECK(!p.legacy_dirty && !p.legacy_open);
    CHECK((ext->base.hdr.seq & 1u) == 0u);
    CHECK(p.current_field_id == 5u);
    CHECK(odji_canvas_shm_read(&ext->base, &snap, 3) == 0);
    fm_cvbs_blit_fb_640x360(d->fb, d->out_h, (int)d->pq_mode, d->par_vshift,
                            ref, ODJI_CANVAS_W);
    CHECK(memcmp(snap.pixels, ref, sizeof ref) == 0);

    free(d);
    munmap(ext, sizeof(*ext));
}

typedef struct {
    odji_canvas_shm_ext_t shm;
    volatile int done;
} shared_ext_t;

static void concurrency_writer(shared_ext_t *sh)
{
    strip_pub_t p;
    strip_pub_init(&p, &sh->shm, 8u, 180u, 0x7777u, test_now, NULL);
    fm_cvbs_demod_t *d = calloc(1, sizeof(*d));
    if (!d) _exit(2);
    const uint32_t NF = 240u;
    for (uint32_t f = 1u; f <= NF; f++) {
        setup_geom(d, 0, (int)CVBS_PQ_SHARP, 0, 0);
        memset(d->row_written, 0, sizeof d->row_written);
        d->hsync_locked = 1;
        d->rows_last_field = 240u;
        strip_pub_field_start(&p, d);
        uint32_t px = field_uniform(f);
        for (int y = 0; y < d->out_h; y++) {
            fill_row_uniform(&d->fb[y * 640], px);
            d->row_written[y] = 1;
            d->cur_line = d->first_active + y;
            strip_pub_row(&p, d);
            if ((y % 15) == 14) usleep(20);
        }
        strip_pub_field_final(&p, d);
        usleep(800);
    }
    __atomic_store_n(&sh->done, 1, __ATOMIC_RELEASE);
    free(d);
    _exit(0);
}

static int concurrency_legacy_reader(shared_ext_t *sh)
{
    static odji_canvas_shm_t snap;
    long ok = 0, bad = 0;
    while (!__atomic_load_n(&sh->done, __ATOMIC_ACQUIRE)) {
        if (odji_canvas_shm_read(&sh->shm.base, &snap, 3) != 0) continue;
        if ((snap.hdr.seq & 1u) || snap.hdr.reserved[1] < 1u ||
            snap.hdr.reserved[1] > 240u) {
            bad++;
            continue;
        }
        uint32_t want = field_uniform(snap.hdr.reserved[1]);
        for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i += 131u) {
            if (snap.pixels[i] != want) { bad++; break; }
        }
        ok++;
        usleep(100);
    }
    printf("  legacy concurrent reader: ok=%ld bad=%ld\n", ok, bad);
    return bad ? 1 : (ok ? 0 : 1);
}

static int concurrency_strip_reader(shared_ext_t *sh)
{
    static uint32_t stage[ODJI_CANVAS_STRIP_MAX_ROWS * ODJI_CANVAS_W];
    long ok = 0, retry = 0, bad = 0;
    uint32_t last_ev = 0;
    while (1) {
        int done = __atomic_load_n(&sh->done, __ATOMIC_ACQUIRE);
        uint32_t ev = __atomic_load_n(&sh->shm.base.hdr.reserved[5],
                                     __ATOMIC_ACQUIRE);
        if (ev != last_ev || done) {
            last_ev = ev;
            for (uint32_t i = 0; i < 8u; i++) {
                odji_canvas_strip_band_t bd;
                int rc = odji_canvas_strip_read_band(&sh->shm, i, &bd, stage);
                if (rc != 0) { retry++; continue; }
                if (bd.field_id < 1u || bd.field_id > 240u ||
                    bd.row0 >= bd.row1 || bd.row1 > ODJI_CANVAS_H ||
                    bd.row1 - bd.row0 > ODJI_CANVAS_STRIP_MAX_ROWS ||
                    bd.epoch != 0x7777u) { bad++; continue; }
                uint32_t px = field_uniform(bd.field_id);
                for (uint32_t y = bd.row0; y < bd.row1; y++) {
                    uint32_t bit = y - bd.row0;
                    if (!(bd.coverage[bit >> 5] & (1u << (bit & 31u)))) continue;
                    const uint32_t *row = &stage[(size_t)bit * ODJI_CANVAS_W];
                    for (uint32_t x = 0; x < ODJI_CANVAS_W; x++) {
                        if (row[x] != px) { bad++; y = bd.row1; break; }
                    }
                }
                ok++;
            }
        }
        if (done) break;
        usleep(50);
    }
    printf("  strip concurrent reader: ok_bands=%ld retry=%ld bad=%ld\n", ok, retry, bad);
    return bad ? 1 : (ok ? 0 : 1);
}

static void test_concurrency(void)
{
    shared_ext_t *sh = mmap(NULL, sizeof(*sh), PROT_READ | PROT_WRITE,
                            MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK(sh != MAP_FAILED);
    memset(sh, 0, sizeof(*sh));

    pid_t w = fork();
    if (w == 0) concurrency_writer(sh);
    pid_t r1 = fork();
    if (r1 == 0) _exit(concurrency_legacy_reader(sh));
    pid_t r2 = fork();
    if (r2 == 0) _exit(concurrency_strip_reader(sh));

    int st = 0;
    waitpid(w, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    waitpid(r1, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    waitpid(r2, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    munmap(sh, sizeof(*sh));
}

int main(void)
{
    test_layout_and_seed();
    test_rolling_order_and_repair();
    test_concurrency();
    if (fails) {
        printf("test_canvas_shm_strips: FAIL (%d checks)\n", fails);
        return 1;
    }
    printf("test_canvas_shm_strips: ALL PASS\n");
    return 0;
}
