/* Deterministic field-rate motion chart. World geometry pans under a fixed
 * OSD. Thin branches and single-pixel wires stress spatial filtering. */
#include "cvbs_filter.h"
static void draw_motion(uint32_t *p, int h, int t)
{
    int pan = t < 5 ? 7*t : 35 + (t-5)*43;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < 640; ++x) {
            int u = (x+pan)%640;
            int by = y - h/2;
            uint32_t c = by < 0 ? 0xff9ecaea : 0xff587643;
            if (by > 0 && ((u/32 + by/14)&1)) c = 0xff678552;
            if (abs(u-80-by/9) < 6 ||
                (u >= 78 && u < 204 && abs(by+25+(u-80)/2) < 2) ||
                (u >= 125 && u < 173 && by == -47-(u-125))) c = 0xff352020;
            if (y == 30+u/16 || y == 37+u/16) c = 0xff151515;
            int radius = 52+t*5;
            if (abs(abs(u-390)-radius) < 5 && abs(by) <= radius+4) c = 0xffff5324;
            if (abs(abs(by)-radius) < 5 && abs(u-390) <= radius+4) c = 0xfffcfcee;
            p[640*y+x] = c;
        }
    }
    draw_osd_text(p,640,h,24,h-28,"ODJI R1 5658",2);
    draw_osd_text(p,640,h,500,h-28,"15.8V",2);
}

static int motion_test(int pal, int snr, int dump)
{
    enum { W = 640, H = 288, FIELDS = 10, FS = 15360000 };
    static uint32_t scene[FIELDS][W*H], filtered[W*H], oracle[W];
    static fm_cvbs_demod_t d;
    int h = pal ? H : 240;
    for (int f = 0; f < FIELDS; ++f) draw_motion(scene[f], h, f);
    g_rng = 1234567;
    uint32_t n;
    int16_t *iq = synthesize_fields(&scene[0][0], W*H, FS, FIELDS, snr,
                                    180000, 4000000, 1, 1, 1, pal, &n);
    if (!iq) return 1;
    int8_t *phase = iq_to_fm_s8(iq,n);
    free(iq);
    if (!phase) return 1;
    if (dump) {
        int failed = fwrite(phase,1,n,stdout) != n;
        free(phase);
        return failed;
    }
    fm_cvbs_init(&d,FS,1);
    fm_cvbs_set_std(&d, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
    int bad = 0, fields = 0;
    for (uint32_t i = 0; i < n; i += 512) {
        unsigned before = d.frames_completed;
        fm_cvbs_process_phase_i8(&d,phase+i,n-i < 512 ? n-i : 512);
        if (d.frames_completed == before) continue;
        int source = (int)(((uint64_t)(i+256)*FIELDS+n/2)/n)-1;
        if (source != fields || source >= FIELDS) { bad = 1; break; }
        ++fields;
        unsigned gate = protected_gate(d.est_snr_db);
        for (int y = 0; y < h; ++y) {
            uint32_t *dst = filtered+W*y, *src = d.fb+W*y;
            protected_row(src,dst,gate);
            filter_row(src,oracle,gate,1);
            for (int x = 0; x < W; ++x) {
                if (((dst[x]^oracle[x]) & 0xffffffu) || ((dst[x]^src[x]) & 0xff000000u)) bad = 1;
            }
        }
        double edge = edge_error(d.fb,filtered,h);
        if (edge != 0 || (!gate && memcmp(d.fb,filtered,h*W*sizeof(*filtered)))) bad = 1;
        printf("%s,%d,%d,%d,%u,%.6f,%.6f,%.6f\n",pal ? "PAL" : "NTSC",snr,
               fields,source < 5 ? 7 : 43,gate,compute_luma_psnr_h(scene[source],d.fb,h),
               compute_luma_psnr_h(scene[source],filtered,h),edge);
    }
    free(phase);
    return bad || fields != FIELDS-1;
}
