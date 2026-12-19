/* Freestanding pixel oracle for the AArch64 canvas and 2x viewer paths. */
#include "canvas_shm.h"

static odji_canvas_shm_t shared, snapshot;
static odji_u32 video[288 * ODJI_CANVAS_W], hud[24 * ODJI_CANVAS_W];
static odji_u32 a[1284], b[1284];

static int check_pixels(void)
{
    for (unsigned i = 0; i < 288 * ODJI_CANVAS_W; ++i) video[i] = i + 1;
    for (unsigned i = 0; i < 24 * ODJI_CANVAS_W; ++i) hud[i] = ~i;
    for (unsigned h = 240; h <= 288; h += 48) {
        odji_canvas_shm_publish_rows(&shared, 1, 5805, -40, 8, 90, hud, h, 11, 12, video, h, 24, 0);
        if (odji_canvas_shm_read(&shared, &snapshot, 1) ||
            snapshot.hdr.reserved[1] != h || snapshot.hdr.reserved[2] != 11 ||
            snapshot.hdr.reserved[3] != 12 || snapshot.hdr.seq != (h == 240 ? 2u : 4u)) return 1;
        for (unsigned i = 0; i < ODJI_CANVAS_PIXELS; ++i) {
            unsigned y = i / 640, x = i % 640;
            unsigned want = y < 24 ? ~i : (y * h / 360) * 640 + x + 1;
            if (snapshot.pixels[i] != want) return 2;
        }
    }
    shared.hdr.seq |= 1;
    if (!odji_canvas_shm_read(&shared, &snapshot, 3)) return 3;
    for (int w = 0; w <= 640; ++w) {
        a[2*w+1] = b[2*w+1] = 0;
        odji_expand_2x(a+1, b+1, video+1, w);
        if (a[0] || b[0] || a[2*w+1] || b[2*w+1]) return 4;
        for (int i = 0; i < 2*w; ++i)
            if (a[i+1] != video[1+i/2] || b[i+1] != video[1+i/2]) return 5;
    }
    return 0;
}

void _start(void)
{
    register long code __asm__("x0") = check_pixels();
    __asm__ volatile("mov x8, #93\nsvc 0" : : "r"(code) : "x8", "memory");
    __builtin_unreachable();
}
