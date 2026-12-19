/* Freestanding AArch64 comparison against independent scalar products and
 * the unvectorized lane selector. Exercise tails, seams and extreme IQ8. */
#include "fusion_iq8.h"
#include "cvbs_filter.h"
static n3_sample src[N3_BLOCK+1];
static int8_t output[N3_BLOCK];
static uint32_t line[640], filtered[640];

static int check(void)
{
    uint32_t rng = 711;
    for (unsigned test = 0; test < 32; ++test) {
        for (unsigned i = 0; i <= N3_BLOCK; ++i)
            for (int k = 0; k < 4; ++k)
                for (int q = 0; q < 2; ++q) {
                    rng = rng*1664525u+1013904223u;
                    int v = (int)(rng>>24)-128;
                    if (test < 16) v = (test & (1u<<k)) ? v/16 + (int)((i+q)%99) : 0;
                    src[i][k][q] = v;
                }
        unsigned n = N3_BLOCK-(test%8);
        for (int lanes = 2; lanes <= 4; lanes += 2)
            if (packed_mask(src+1,n,lanes,1) != packed_mask(src+1,n,lanes,0)) return 1;
        for (unsigned mask = 0; mask < 16; ++mask) {
            fusion_block((const int8_t *)src, n, mask, output);
            for (unsigned j = 0; j < n; ++j) {
                int dot = 0, cross = 0;
                for (int k = 0; k < 4; ++k) {
                    if (!(mask & (1u<<k))) continue;
                    const int8_t *a = src[j][k], *b = src[j+1][k];
                    dot += a[0]*b[0]+a[1]*b[1];
                    cross += a[0]*b[1]-a[1]*b[0];
                }
                if (output[j] != fusion_angle(dot,cross)) return 2;
            }
        }
        for (int i = 0; i < 640; ++i) {
            rng = rng*1664525u+1013904223u;
            line[i] = (i%7 ? 0xff000000u : 0u) | ((rng >> (test%6)) & 0x7f7f7fu);
        }
        for (unsigned gate = 0; gate <= 48; gate += 24) {
            protected_row(line,filtered,gate);
            if (filtered[0] != line[0] || filtered[639] != line[639]) return 3;
            for (int x = 1; x < 639; ++x) {
                uint32_t want = line[x] & 0xff000000u;
                for (int s = 0; s < 24; s += 8) {
                    int a = (line[x-1]>>s)&255, b = (line[x+1]>>s)&255, c = (line[x]>>s)&255;
                    if (__builtin_abs(a-c) > (int)gate || __builtin_abs(b-c) > (int)gate) {
                        want = line[x];
                        break;
                    }
                    want |= ((a+2*c+b+2)/4)<<s;
                }
                if (filtered[x] != want) return 4;
            }
        }
    }
    return 0;
}

void _start(void)
{
    register long code __asm__("x0") = check();
    __asm__ volatile("mov x8, #93\nsvc 0" : : "r"(code) : "x8", "memory");
    __builtin_unreachable();
}
