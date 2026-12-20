/*
 * test_dvr_au.c — host tests for Analog DVR field sanitization, SAR table,
 * and Annex-B H.264 access-unit validator.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "dvr_au.h"

static int g_fails = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        g_fails++; \
    } \
} while (0)

static void check_sar_dar(int std, int w, int h, int aspect,
                          uint64_t want_dar_n, uint64_t want_dar_d, const char *label)
{
    odji_dvr_sar_t s = odji_dvr_sar_for(std, aspect);
    uint64_t lhs = (uint64_t)w * (uint64_t)s.num * want_dar_d;
    uint64_t rhs = (uint64_t)h * (uint64_t)s.den * want_dar_n;
    CHECK(s.num > 0u && s.den > 0u && lhs == rhs, label);
}

int main(void)
{
    /* 1. Field sanitization rules. */
    CHECK(odji_dvr_expected_rows(0) == 0u, "unknown std -> 0");
    CHECK(odji_dvr_expected_rows(1) == 240u, "NTSC -> 240");
    CHECK(odji_dvr_expected_rows(2) == 288u, "PAL -> 288");

    CHECK(odji_dvr_should_record_field(1, 240, 240, 0, 0, 0) == 1, "clean NTSC");
    CHECK(odji_dvr_should_record_field(2, 288, 288, 0, 0, 0) == 1, "clean PAL");
    CHECK(odji_dvr_should_record_field(1, 240, 236, 4, 0, 0) == 1, "NTSC with VBI blank ok");
    CHECK(odji_dvr_should_record_field(2, 288, 280, 8, 0, 0) == 1, "PAL with VBI blank ok");
    CHECK(odji_dvr_should_record_field(1, 240, 239, 0, 1, 0) == 0, "interpolated row skipped");
    CHECK(odji_dvr_should_record_field(1, 240, 239, 0, 0, 1) == 0, "held row skipped");
    CHECK(odji_dvr_should_record_field(1, 240, 0, 240, 0, 0) == 0, "all-blank field skipped");
    CHECK(odji_dvr_should_record_field(0, 240, 240, 0, 0, 0) == 0, "unknown std skipped");
    CHECK(odji_dvr_should_record_field(1, 288, 288, 0, 0, 0) == 0, "height mismatch skipped");
    CHECK(odji_dvr_should_record_field(1, 240, 238, 1, 0, 0) == 0, "short coverage skipped");

    /* 2. Tracker counters. */
    odji_dvr_au_tracker_t t;
    odji_dvr_au_tracker_init(&t);
    CHECK(odji_dvr_au_tracker_step(&t, 1, 10, 0, 240, 240, 0, 0, 0) == 1, "first field ok");
    CHECK(odji_dvr_au_tracker_step(&t, 1, 11, 1, 240, 238, 2, 0, 0) == 1, "second field ok");
    CHECK(odji_dvr_au_tracker_step(&t, 1, 12, 0, 240, 239, 0, 1, 0) == 0, "interp field skipped");
    CHECK(odji_dvr_au_tracker_step(&t, 1, 14, 1, 240, 240, 0, 0, 0) == 1, "gap+same parity");
    CHECK(t.recorded == 3u, "recorded == 3");
    CHECK(t.skipped == 1u, "skipped == 1");
    CHECK(t.seq_gaps == 1u, "seq_gaps == 1");
    CHECK(t.parity_jumps == 1u, "parity_jumps == 1");

    /* 3. SAR table parity against displayDAR. */
    check_sar_dar(1, 640, 240, 0, 4, 3, "NTSC 4:3");
    check_sar_dar(1, 640, 240, 1, 16, 9, "NTSC 16:9");
    check_sar_dar(1, 640, 240, 2, 8, 3, "NTSC ZOOM (1:1)");
    check_sar_dar(2, 640, 288, 0, 4, 3, "PAL 4:3");
    check_sar_dar(2, 640, 288, 1, 16, 9, "PAL 16:9");
    check_sar_dar(2, 640, 288, 2, 20, 9, "PAL ZOOM (1:1)");
    odji_dvr_sar_t unk = odji_dvr_sar_for(0, 0);
    CHECK(unk.num == 1u && unk.den == 1u, "unknown std SAR is 1:1");

    /* 4. Annex-B AU scanner. */
    odji_annexb_au_info_t info;
    /* Valid IDR AU: 4-byte SPS + 3-byte PPS + 4-byte IDR */
    const uint8_t idr_au[] = {
        0, 0, 0, 1, 0x67, 0x42, 0x00, 0x1e,
        0, 0, 1,    0x68, 0xce, 0x3c, 0x80,
        0, 0, 0, 1, 0x65, 0x88, 0x84, 0x00
    };
    CHECK(odji_annexb_scan_au(idr_au, sizeof(idr_au), &info) == 1, "valid IDR AU");
    CHECK(info.nal_count == 3u && info.has_sps && info.has_pps && info.has_idr && info.has_vcl,
          "IDR AU flags");
    CHECK(odji_annexb_au_is_keyframe(&info, 0) == 1, "IDR with SPS+PPS is keyframe");

    /* Valid P-slice with 3-byte start code */
    const uint8_t p_au[] = { 0, 0, 1, 0x41, 0x9a, 0x24 };
    CHECK(odji_annexb_scan_au(p_au, sizeof(p_au), &info) == 1, "valid P-slice AU");
    CHECK(info.nal_count == 1u && info.has_vcl && !info.has_idr, "P-slice flags");
    CHECK(odji_annexb_au_is_keyframe(&info, 1) == 0, "P-slice not keyframe");

    /* IDR without SPS/PPS: keyframe only when cached PS exists */
    const uint8_t idr_only[] = { 0, 0, 0, 1, 0x65, 0x88 };
    CHECK(odji_annexb_scan_au(idr_only, sizeof(idr_only), &info) == 1, "IDR-only valid");
    CHECK(odji_annexb_au_is_keyframe(&info, 0) == 0, "IDR-only needs PS");
    CHECK(odji_annexb_au_is_keyframe(&info, 1) == 1, "IDR-only keyframe with cached PS");

    /* Reject forbidden_zero_bit set */
    const uint8_t bad_fzb[] = { 0, 0, 0, 1, 0xe5, 0x88 };
    CHECK(odji_annexb_scan_au(bad_fzb, sizeof(bad_fzb), &info) == 0, "bad FZB rejected");
    CHECK(info.has_bad_fzb == 1u, "bad FZB flagged");

    /* Reject non-VCL-only AU */
    const uint8_t sps_only[] = { 0, 0, 0, 1, 0x67, 0x42, 0x00, 0x1e };
    CHECK(odji_annexb_scan_au(sps_only, sizeof(sps_only), &info) == 0, "non-VCL rejected");
    CHECK(info.has_sps == 1u && info.has_vcl == 0u, "SPS flag without VCL");

    /* Reject missing leading start code */
    const uint8_t no_sc[] = { 0x65, 0x88, 0x84, 0x00 };
    CHECK(odji_annexb_scan_au(no_sc, sizeof(no_sc), &info) == 0, "missing start code rejected");

    /* Reject truncated trailing start code */
    const uint8_t trunc_sc[] = { 0, 0, 0, 1, 0x65, 0x88, 0, 0, 0, 1 };
    CHECK(odji_annexb_scan_au(trunc_sc, sizeof(trunc_sc), &info) == 0, "truncated SC rejected");

    /* Reject too-short buffer */
    const uint8_t tiny[] = { 0, 0, 1 };
    CHECK(odji_annexb_scan_au(tiny, sizeof(tiny), &info) == 0, "tiny buffer rejected");

    if (g_fails) {
        fprintf(stderr, "test_dvr_au: %d FAILURE(S)\n", g_fails);
        return 1;
    }
    printf("dvr_au host test: ALL PASS\n");
    return 0;
}
