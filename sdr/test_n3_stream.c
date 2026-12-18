/* Compare complete decoder state across scalar and NEON freestanding builds.
 * Hash every call boundary, including partial vectors and filter history. */
#include "fm_cvbs_demod.h"

static fm_cvbs_demod_t d;
static int8_t samples[8192];
static uint64_t hashes[12];

void _start(void)
{
    uint32_t seed = 41;
    for (unsigned mode = 0; mode < 8; ++mode) {
        fm_cvbs_init(&d, 15360000, 1);
        d.invert_fm = mode & 1;
        d.disc_mode = (mode >> 1) & 1;
        d.click_thr = 1.15f;
        uint64_t hash = 14695981039346656037ULL;
        for (unsigned t = 0; t < 32; ++t) {
            unsigned n = t < 16 ? t : 4080 + (t & 15);
            for (unsigned j = 0; j < 2*n; ++j) {
                seed = seed * 1664525u + 1013904223u;
                samples[j] = j < 4 ? -128 : (int8_t)(seed >> 24);
            }
            int fields = mode & 4 ? fm_cvbs_process_phase_i8(&d, samples, n)
                                  : fm_cvbs_process_i8(&d, samples, n);
            hash ^= (unsigned)fields;
            const unsigned char *p = (const unsigned char *)&d;
            for (unsigned j = 0; j < sizeof d; ++j)
                hash = (hash ^ p[j]) * 1099511628211ULL;
        }
        hashes[mode] = hash;
    }
    /* Sweep both sides of the short-line guard, the active start and the
     * final interpolation tap, including every possible vector remainder. */
    for (unsigned mode = 0; mode < 4; ++mode) {
        fm_cvbs_init(&d, 15360000, mode >> 1);
        fm_cvbs_set_std(&d, mode & 1 ? CVBS_STD_PAL : CVBS_STD_NTSC);
        uint64_t hash = 14695981039346656037ULL;
        for (int n = 63; n <= d.px_min_len+2; ++n) {
            d.cur_line = d.first_active;
            d.line_len = n;
            for (int i = 0; i < n; ++i) {
                seed = seed * 1664525u + 1013904223u;
                d.line_buf[i] = i < 72 ? -0.3f : i < 140 ? 0.0f : (seed >> 24)/255.0f;
            }
            fm_cvbs_decode_line_test(&d);
            for (int x = 0; x < CVBS_OUT_W; ++x)
                hash = (hash ^ d.fb[x]) * 1099511628211ULL;
        }
        hashes[8+mode] = hash;
    }
    register long fd __asm__("x0") = 1;
    register void *buf __asm__("x1") = hashes;
    register long len __asm__("x2") = sizeof hashes;
    __asm__ volatile("mov x8, #64\nsvc 0" : "+r"(fd) : "r"(buf), "r"(len) : "x8", "memory");
    fd = fd != sizeof hashes;
    __asm__ volatile("mov x8, #93\nsvc 0" : : "r"(fd) : "x8", "memory");
    __builtin_unreachable();
}
