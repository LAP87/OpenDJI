/*
 * test_dvr_mux.c — host tests for freestanding Annex-B / MP4 box writers.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "dvr_mux.h"

static int g_fails = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        g_fails++; \
    } \
} while (0)

int main(void)
{
    uint8_t buf[64];

    /* 1. Big-endian u32 and box header. */
    memset(buf, 0xaa, sizeof(buf));
    CHECK(odji_mp4_write_box_hdr(buf, 7u, 16u, "test") == 0u, "hdr overflow");
    CHECK(odji_mp4_write_box_hdr(buf, 8u, 0x01020304u, "mdat") == 8u, "hdr write");
    const uint8_t want_hdr[8] = { 0x01, 0x02, 0x03, 0x04, 'm', 'd', 'a', 't' };
    CHECK(memcmp(buf, want_hdr, 8u) == 0, "hdr bytes");

    /* 2. Annex-B NAL writer. */
    const uint8_t nal[3] = { 0x65, 0x88, 0x84 };
    CHECK(odji_annexb_write_nal(buf, 6u, nal, sizeof(nal)) == 0u, "nal overflow");
    CHECK(odji_annexb_write_nal(buf, sizeof(buf), nal, 0u) == 0u, "nal empty");
    CHECK(odji_annexb_write_nal(buf, sizeof(buf), nal, sizeof(nal)) == 7u, "nal len");
    const uint8_t want_nal[7] = { 0, 0, 0, 1, 0x65, 0x88, 0x84 };
    CHECK(memcmp(buf, want_nal, 7u) == 0, "nal bytes");

    /* 3. ftyp box. */
    CHECK(odji_mp4_write_ftyp(buf, 23u) == 0u, "ftyp overflow");
    CHECK(odji_mp4_write_ftyp(buf, sizeof(buf)) == 24u, "ftyp len");
    const uint8_t want_ftyp[24] = {
        0, 0, 0, 24, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm',
        0, 0, 2, 0,
        'i', 's', 'o', 'm',
        'a', 'v', 'c', '1'
    };
    CHECK(memcmp(buf, want_ftyp, 24u) == 0, "ftyp bytes");

    /* 4. pasp box. */
    CHECK(odji_mp4_write_pasp(buf, 15u, 1u, 2u) == 0u, "pasp overflow");
    CHECK(odji_mp4_write_pasp(buf, sizeof(buf), 0u, 2u) == 0u, "pasp h=0");
    CHECK(odji_mp4_write_pasp(buf, sizeof(buf), 1u, 0u) == 0u, "pasp v=0");
    CHECK(odji_mp4_write_pasp(buf, sizeof(buf), 1u, 2u) == 16u, "pasp len");
    const uint8_t want_pasp[16] = {
        0, 0, 0, 16, 'p', 'a', 's', 'p',
        0, 0, 0, 1,
        0, 0, 0, 2
    };
    CHECK(memcmp(buf, want_pasp, 16u) == 0, "pasp bytes");

    if (g_fails) {
        fprintf(stderr, "test_dvr_mux: %d FAILURE(S)\n", g_fails);
        return 1;
    }
    printf("dvr_mux host test: ALL PASS\n");
    return 0;
}
