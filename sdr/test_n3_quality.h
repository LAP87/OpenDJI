/* Host-only spatial denoising experiment for the synthetic static chart.
 * Use adjacent pixels in the same row. Never mix fields or overwrite input. */
static int rgb_delta(uint32_t a, uint32_t b)
{
    int max = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int delta = abs((int)((a >> shift)&255) - (int)((b >> shift)&255));
        if (delta > max) max = delta;
    }
    return max;
}

static void filter_row(const uint32_t *src, uint32_t *dst, int threshold, int protect)
{
    dst[0] = src[0];
    dst[639] = src[639];
    for (int x = 1; x < 639; ++x) {
        uint32_t a = src[x-1], c = src[x], b = src[x+1];
        /* Freeze both endpoints of a strong transition, even if the
         * neighbour on the opposite side would pass the gate. */
        int left = rgb_delta(a, c) > threshold, right = rgb_delta(b, c) > threshold;
        if (protect && (left || right)) {
            dst[x] = c;
            continue;
        }
        if (left) a = c;
        if (right) b = c;
        /* Packed 1:2:1, rounded per channel without cross-channel carry. */
        const uint32_t rb = 0xff00ff, g = 0xff00;
        uint32_t red_blue = ((a&rb) + 2*(c&rb) + (b&rb) + 0x020002) >> 2;
        uint32_t green = ((a&g) + 2*(c&g) + (b&g) + 0x0200) >> 2;
        dst[x] = 0xff000000u | (red_blue&rb) | (green&g);
    }
}

static int chart_luma(uint32_t p)
{
    return (77*((p>>16)&255) + 150*((p>>8)&255) + 29*(p&255) + 128) >> 8;
}

/* Mean change in decoded horizontal contrast at strong input edges.
 * This measures preservation, not alignment with the transmitted chart. */
static double edge_error(const uint32_t *raw, const uint32_t *got, int height)
{
    double sum = 0;
    int count = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 1; x < 640; ++x) {
            int i = y*640+x;
            int edge = chart_luma(raw[i])-chart_luma(raw[i-1]);
            if (abs(edge) <= 48) continue;
            sum += abs(edge-(chart_luma(got[i])-chart_luma(got[i-1])));
            count++;
        }
    return count ? sum/count : -1;
}

static int run_n3_quality(void)
{
    enum { FS = 15360000, W = 640, H = 288, MODES = 5 };
    static uint32_t ref[W*H], out[MODES][W*H], prev[MODES][W*H];
    static fm_cvbs_demod_t d;
    const int snr[] = {25, 12, 8};
    const char *names[] = {"raw", "edge32", "adaptive", "smooth", "protected"};
    puts("std,snr_db,field,mode,threshold,psnr_db,chroma_mae,edge_mae,uv_drift");
    make_ref_image(ref);
    memcpy(ref+240*W, ref, 48*W*sizeof(*ref));
    for (int pal = 0; pal <= 1; ++pal) {
        int h = pal ? 288 : 240;
        for (int test = 0; test < 3; ++test) {
            uint32_t n;
            g_rng = 1234567;
            int16_t *iq = synthesize_fm_iq_std(ref, FS, 10, snr[test], 180000, 4000000,
                                                1, 1, 1, pal, &n);
            if (!iq) return 1;
            int8_t *phase = iq_to_fm_s8(iq, n);
            free(iq);
            if (!phase) return 1;
            fm_cvbs_init(&d, FS, 1);
            fm_cvbs_set_std(&d, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
            int fields = 0;
            for (uint32_t i = 0; i < n; i += 512) {
                unsigned before = d.frames_completed;
                fm_cvbs_process_phase_i8(&d, phase+i, n-i < 512 ? n-i : 512);
                if (d.frames_completed == before) continue;
                ++fields;
                int gate = d.est_snr_db >= 20 ? 0 : d.est_snr_db >= 15 ? 24 : 48;
                const int thresholds[] = {0, 32, gate, 255, gate};
                for (int m = 0; m < MODES; ++m) {
                    if (!thresholds[m]) memcpy(out[m], d.fb, W*h*sizeof(*ref));
                    else for (int y = 0; y < h; ++y)
                        filter_row(d.fb+y*W, out[m]+y*W, thresholds[m], m == 4);
                    if (fields > 1)
                        printf("%s,%d,%d,%s,%d,%.5f,%.6f,%.5f,%.6f\n",
                               pal ? "PAL" : "NTSC", snr[test], fields, names[m], thresholds[m],
                               compute_luma_psnr_h(ref, out[m], h), compute_chroma_mae(ref, out[m]),
                               edge_error(d.fb, out[m], h), compute_chroma_mae(prev[m], out[m]));
                    memcpy(prev[m], out[m], W*h*sizeof(*ref));
                }
            }
            free(phase);
            if (fields < 7) return 1;
        }
    }
    return 0;
}
