/* Host unit tests for freestanding analog DVR helpers (dvr_ring.h, dvr_au.h, dvr_mux.h). */
#include <stdio.h>
#include <string.h>

#include "dvr_ring.h"
#include "dvr_au.h"
#include "dvr_mux.h"

static int g_fail;

#define CHECK(cond, msg) do {                                  \
    if (!(cond)) {                                             \
        printf("FAIL: %s (line %d)\n", (msg), __LINE__);       \
        g_fail++;                                              \
    }                                                          \
} while (0)

static void test_ring(void)
{
    odji_dvr_ring_t r;

    /* Clamp checks */
    odji_dvr_ring_init(&r, 0u);
    CHECK(r.cap == 1u, "cap clamps min to 1");
    odji_dvr_ring_init(&r, 99u);
    CHECK(r.cap == ODJI_DVR_RING_MAX, "cap clamps max");

    /* Normal fill, wrap, drop-oldest, drain */
    odji_dvr_ring_init(&r, 4u);
    CHECK(odji_dvr_ring_depth(&r) == 0u, "initial depth 0");
    CHECK(odji_dvr_ring_take(&r) == -1, "empty take returns -1");

    CHECK(odji_dvr_ring_put(&r) == 0, "put 0");
    CHECK(odji_dvr_ring_put(&r) == 1, "put 1");
    CHECK(odji_dvr_ring_put(&r) == 2, "put 2");
    CHECK(odji_dvr_ring_put(&r) == 3, "put 3");
    CHECK(odji_dvr_ring_depth(&r) == 4u && r.drops == 0u, "full without drops");

    /* Overflow drops oldest (slot 0) and overwrites slot 0 */
    CHECK(odji_dvr_ring_put(&r) == 0, "put wrap overwrites slot 0");
    CHECK(odji_dvr_ring_depth(&r) == 4u && r.drops == 1u, "depth stays 4, 1 drop");
    CHECK(odji_dvr_ring_put(&r) == 1, "put wrap overwrites slot 1");
    CHECK(r.drops == 2u && r.puts == 6u, "2 drops, 6 puts");

    CHECK(odji_dvr_ring_take(&r) == 2, "oldest unread is slot 2");
    CHECK(odji_dvr_ring_take(&r) == 3, "next is slot 3");
    CHECK(odji_dvr_ring_take(&r) == 0, "next is slot 0");
    CHECK(odji_dvr_ring_take(&r) == 1, "next is slot 1");
    CHECK(odji_dvr_ring_take(&r) == -1, "drained ring returns -1");
    CHECK(odji_dvr_ring_depth(&r) == 0u && r.takes == 4u, "4 takes recorded");

    /* Uninitialized / NULL safety */
    memset(&r, 0, sizeof r);
    CHECK(odji_dvr_ring_put(&r) == -1, "zero-cap put fails");
    CHECK(odji_dvr_ring_take(&r) == -1, "zero-cap take fails");
    CHECK(odji_dvr_ring_put(NULL) == -1, "NULL put fails");
    CHECK(odji_dvr_ring_take(NULL) == -1, "NULL take fails");
    CHECK(odji_dvr_ring_depth(NULL) == 0u, "NULL depth 0");
}

static void test_au(void)
{
    odji_dvr_san_t s;
    odji_dvr_san_init(&s);

    CHECK(odji_dvr_expected_rows(ODJI_DVR_STD_NTSC) == 240u, "NTSC rows 240");
    CHECK(odji_dvr_expected_rows(ODJI_DVR_STD_PAL) == 288u, "PAL rows 288");
    CHECK(odji_dvr_expected_rows(ODJI_DVR_STD_UNKNOWN) == 0u, "unknown rows 0");

    /* Reject unknown standard and partial rows */
    CHECK(odji_dvr_san_accept(&s, ODJI_DVR_STD_UNKNOWN, 288u, 1u) == 0, "reject unknown std");
    CHECK(odji_dvr_san_accept(&s, ODJI_DVR_STD_NTSC, 239u, 1u) == 0, "reject short NTSC");
    CHECK(odji_dvr_san_accept(&s, ODJI_DVR_STD_PAL, 287u, 1u) == 0, "reject short PAL");
    CHECK(s.recorded == 0u && s.skipped == 3u, "3 skipped");

    /* Accept complete NTSC, reject duplicate frame_id, accept next */
    CHECK(odji_dvr_san_accept(&s, ODJI_DVR_STD_NTSC, 240u, 10u) == 1, "accept NTSC 10");
    CHECK(odji_dvr_san_accept(&s, ODJI_DVR_STD_NTSC, 240u, 10u) == 0, "reject dup id 10");
    CHECK(odji_dvr_san_accept(&s, ODJI_DVR_STD_PAL, 288u, 11u) == 1, "accept PAL 11");
    CHECK(s.recorded == 2u && s.skipped == 4u, "2 recorded, 4 skipped");
    CHECK(odji_dvr_san_accept(NULL, ODJI_DVR_STD_NTSC, 240u, 12u) == 0, "NULL san fails");

    /* Exact SAR values */
    odji_dvr_sar_t sar;
    sar = odji_dvr_sar(ODJI_DVR_STD_NTSC, 0);
    CHECK(sar.num == 1u && sar.den == 2u, "NTSC 4:3 SAR = 1:2");
    sar = odji_dvr_sar(ODJI_DVR_STD_NTSC, 1);
    CHECK(sar.num == 2u && sar.den == 3u, "NTSC 16:9 SAR = 2:3");
    sar = odji_dvr_sar(ODJI_DVR_STD_PAL, 0);
    CHECK(sar.num == 3u && sar.den == 5u, "PAL 4:3 SAR = 3:5");
    sar = odji_dvr_sar(ODJI_DVR_STD_PAL, 1);
    CHECK(sar.num == 4u && sar.den == 5u, "PAL 16:9 SAR = 4:5");
    sar = odji_dvr_sar(ODJI_DVR_STD_UNKNOWN, 1);
    CHECK(sar.num == 1u && sar.den == 1u, "unknown SAR = 1:1");
}

static void test_mux(void)
{
    uint8_t buf[32];
    const uint8_t nal[3] = { 0x67u, 0x42u, 0xe0u };
    const uint8_t exp_nal[7] = { 0x00u, 0x00u, 0x00u, 0x01u, 0x67u, 0x42u, 0xe0u };

    /* Annex-B write and overflow guards */
    memset(buf, 0xaa, sizeof buf);
    CHECK(odji_dvr_write_annexb_nal(buf, 6u, nal, sizeof nal) == 0u, "annexb short cap");
    CHECK(odji_dvr_write_annexb_nal(buf, sizeof buf, nal, 0u) == 0u, "annexb empty nal");
    CHECK(odji_dvr_write_annexb_nal(NULL, sizeof buf, nal, sizeof nal) == 0u, "annexb NULL dst");
    CHECK(odji_dvr_write_annexb_nal(buf, sizeof buf, nal, sizeof nal) == 7u, "annexb len 7");
    CHECK(memcmp(buf, exp_nal, sizeof exp_nal) == 0, "annexb bytes match");

    /* Box header write and guards */
    CHECK(odji_dvr_write_box_hdr(buf, 7u, 16u, "moof") == 0u, "box hdr short cap");
    CHECK(odji_dvr_write_box_hdr(buf, sizeof buf, 7u, "moof") == 0u, "box hdr size < 8");
    CHECK(odji_dvr_write_box_hdr(buf, sizeof buf, 0x01020304u, "moof") == 8u, "box hdr len 8");
    const uint8_t exp_hdr[8] = { 0x01u, 0x02u, 0x03u, 0x04u, 'm', 'o', 'o', 'f' };
    CHECK(memcmp(buf, exp_hdr, 8u) == 0, "box hdr bytes match");

    /* ftyp box write and guards */
    CHECK(odji_dvr_write_ftyp(buf, 19u, "isom", 512u, "mp41") == 0u, "ftyp short cap");
    CHECK(odji_dvr_write_ftyp(buf, sizeof buf, "isom", 512u, "mp41") == 20u, "ftyp len 20");
    const uint8_t exp_ftyp[20] = {
        0x00u, 0x00u, 0x00u, 0x14u, 'f', 't', 'y', 'p',
        'i', 's', 'o', 'm',
        0x00u, 0x00u, 0x02u, 0x00u,
        'm', 'p', '4', '1'
    };
    CHECK(memcmp(buf, exp_ftyp, 20u) == 0, "ftyp bytes match");
}

int main(void)
{
    test_ring();
    test_au();
    test_mux();
    if (g_fail) {
        printf("dvr helpers host test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("dvr helpers host test: ALL PASS\n");
    return 0;
}
