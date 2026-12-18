/* RAM-only timing for the OpenDJI viewer. No display, radio or USB API. */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <time.h>

void sv_blit_2x_centered(uint32_t *, int, int, const uint32_t *, int, int);

static uint32_t src[640*360], dst[1920*1080];
static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

int main(void)
{
    enum { WARM = 20, COUNT = 600 };
    uint64_t times[COUNT];
    for (unsigned i = 0; i < 640*360; ++i) src[i] = 0xff000000u | (i * 997u);
    for (int i = -WARM; i < COUNT; ++i) {
        src[0]++;
        uint64_t t = now_ns();
        sv_blit_2x_centered(dst, 1920, 1080, src, 640, 360);
        uint64_t elapsed = now_ns() - t;
        if (dst[180*1920+320] != src[0] || dst[899*1920+1599] != src[640*360-1]) return 1;
        if (i >= 0) times[i] = elapsed;
    }
    puts("iteration,scale_ns");
    for (int i = 0; i < COUNT; ++i)
        printf("%d,%llu\n", i, (unsigned long long)times[i]);
    return fflush(stdout) || ferror(stdout);
}
