/* Host unit test for s2_addr_guard.h — the receive-only write guard and the
 * read allow-lists (CMD_READ_MEM, CMD_R32, r32, rd) shared by s2_ap_hook.c
 * and s2_sdr_agent.c.
 * Pure integer logic, so it runs on the host with no hardware. MIT. */
#include <stdio.h>
#include "s2_addr_guard.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("test_addr_guard: FAIL %s\n", msg); fails++; } } while (0)

int main(void)
{
    /* ---- write guard: TXDFE window [0x52080000, 0x520a0000) ---- */
    CHECK(s2_is_write_forbidden(0x52080000u), "TXDFE lo forbidden");
    CHECK(s2_is_write_forbidden(0x5208abcdu), "TXDFE mid forbidden");
    CHECK(s2_is_write_forbidden(0x5209ffffu), "TXDFE hi-1 forbidden");
    CHECK(!s2_is_write_forbidden(0x5207ffffu), "below TXDFE allowed");
    CHECK(!s2_is_write_forbidden(0x520a0000u), "at TXDFE hi allowed");

    /* ---- write guard: CP/TX release window [0x50013150, 0x50013160) ---- */
    CHECK(s2_is_write_forbidden(0x50013150u), "CPTX lo forbidden");
    CHECK(s2_is_write_forbidden(0x5001315fu), "CPTX hi-1 forbidden");
    CHECK(!s2_is_write_forbidden(0x5001314fu), "below CPTX allowed");
    CHECK(!s2_is_write_forbidden(0x50013160u), "at CPTX hi allowed");

    /* ---- write guard: legitimate RX/scan registers must stay writable ---- */
    CHECK(!s2_is_write_forbidden(0x52040000u), "RXDFE writable");
    CHECK(!s2_is_write_forbidden(0x731d8000u), "SHARERAM writable");
    CHECK(!s2_is_write_forbidden(0x71202e64u), "L1C scan reg writable");

    /* ---- range write guard (multi-offset register blocks) ---- */
    CHECK(s2_is_write_range_forbidden(0x50013128u, 0x60u), "iq block straddling CPTX forbidden");
    CHECK(s2_is_write_range_forbidden(0x50013100u, 0x60u), "iq block ending in CPTX forbidden");
    CHECK(s2_is_write_range_forbidden(0x5001315cu, 0x60u), "iq block starting in CPTX forbidden");
    CHECK(!s2_is_write_range_forbidden(0x500130f0u, 0x60u), "iq block just below CPTX allowed");
    CHECK(!s2_is_write_range_forbidden(0x50013160u, 0x60u), "iq block just above CPTX allowed");
    CHECK(s2_is_write_range_forbidden(0x5207ffc0u, 0x60u), "iq block straddling TXDFE lo forbidden");
    CHECK(s2_is_write_range_forbidden(0x52080000u, 0x60u), "iq block inside TXDFE forbidden");
    CHECK(s2_is_write_range_forbidden(0x5209ffd0u, 0x60u), "iq block straddling TXDFE hi forbidden");
    CHECK(!s2_is_write_range_forbidden(0x520a0000u, 0x60u), "iq block at TXDFE hi allowed");
    CHECK(!s2_is_write_range_forbidden(0x50020000u, 0x60u), "real RXDFE dump base allowed");
    CHECK(s2_is_write_range_forbidden(0xffffffe0u, 0x60u), "range wrap forbidden");

    /* ---- read allow-list: legitimate windows ---- */
    CHECK(s2_is_read_allowed(0x73000000u, 0x400000u), "whole SHARERAM allowed");
    CHECK(s2_is_read_allowed(0x731d8000u, 0x1000u), "IQ buffer allowed");
    CHECK(s2_is_read_allowed(0x50020000u, 4u), "dump-base MMIO allowed");
    CHECK(s2_is_read_allowed(0x52040000u, 4u), "RXDFE MMIO read allowed");
    CHECK(s2_is_read_allowed(0x71201ddcu, 4u), "L1C dump ptr allowed");

    /* ---- read allow-list: rejections ---- */
    CHECK(!s2_is_read_allowed(0x00010000u, 0x100u), "ITCM rejected");
    CHECK(!s2_is_read_allowed(0x61128000u, 0x100u), "LK SRAM rejected");
    CHECK(!s2_is_read_allowed(0x80000000u, 4u), "high addr rejected");
    CHECK(!s2_is_read_allowed(0x4ffffffcu, 8u), "just below MMIO rejected");
    CHECK(!s2_is_read_allowed(0x73000000u, 0u), "zero len rejected");
    CHECK(!s2_is_read_allowed(0xffffff00u, 0x200u), "32-bit wrap rejected");

    /* ---- read allow-list: must not straddle a window boundary ---- */
    CHECK(s2_is_read_allowed(0x733ffffcu, 4u), "last word of SHARERAM allowed");
    CHECK(!s2_is_read_allowed(0x733ffffcu, 8u), "read past SHARERAM end rejected");
    CHECK(!s2_is_read_allowed(0x733ff000u, 0x2000u), "span across SHARERAM end rejected");

    /* ---- debug register reads (r32 / CMD_R32) ---- */
    CHECK(s2_is_reg_read_allowed(0x40004020u, 4u), "CRG DSP PLL readable");
    CHECK(s2_is_reg_read_allowed(0x4000504cu, 0x6cu), "clock/reset block readable");
    CHECK(s2_is_reg_read_allowed(0x71201ddcu, 4u), "L1C dump ptr readable");
    CHECK(s2_is_reg_read_allowed(0x5211a010u, 4u), "RF AFE readable");
    CHECK(s2_is_reg_read_allowed(0x50020000u, 512u * 4u), "512-word R32 in MMIO");
    CHECK(!s2_is_reg_read_allowed(0x40006000u, 4u), "past CRG window refused");
    CHECK(!s2_is_reg_read_allowed(0x00000000u, 4u), "null refused");
    CHECK(!s2_is_reg_read_allowed(0x61100000u, 4u), "LK SRAM not via r32");
    CHECK(!s2_is_reg_read_allowed(0xe000ed98u, 4u), "SCB/MPU refused");
    CHECK(!s2_is_reg_read_allowed(0x52fffffcu, 8u), "straddling MMIO end refused");

    /* ---- LK agent rd (bring-up readback) ---- */
    CHECK(s2_is_lk_read_allowed(0x61100000u, 0x15430u), "LK SRAM benchmark allowed");
    CHECK(s2_is_lk_read_allowed(0x71200000u, 0x10000u), "L1C DTCM dump allowed");
    CHECK(s2_is_lk_read_allowed(0x731d8000u, 0x100000u), "1 MiB I/Q readback allowed");
    CHECK(!s2_is_lk_read_allowed(0x611ff000u, 0x2000u), "past LK SRAM refused");
    CHECK(!s2_is_lk_read_allowed(0x00010000u, 0x100u), "ITCM refused for rd");

    if (!fails) printf("test_addr_guard: ALL PASS\n");
    return fails ? 1 : 0;
}
