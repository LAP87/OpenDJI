/* Host test for the G2 head-track DUSS probe parser (no device). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ODJI_HT_TEST 1
#include "headtrack_probe.c"

static void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

int main(void)
{
    uint8_t buf[HT_HDR + 8];
    memset(buf, 0, sizeof buf);
    put32(buf + 0, HT_MSG_GLASS_IMU);
    put16(buf + 4, 0x1c01);
    put16(buf + 6, 0x1902);
    put16(buf + 8, 0x0040);
    put16(buf + 0xc, 0x1234);
    put32(buf + 0x10, 5);
    int16_t yaw = -123, pitch = 456;
    memcpy(buf + HT_HDR, &yaw, 2);
    memcpy(buf + HT_HDR + 2, &pitch, 2);
    buf[HT_HDR + 4] = 2;

    ht_msg_t m;
    if (ht_parse(buf, sizeof buf, &m) != 0) { printf("FAIL parse\n"); return 1; }
    if (m.msg_id != HT_MSG_GLASS_IMU || m.field4 != 0x1c01 ||
        m.field6 != 0x1902 || m.attrib != 0x0040 || m.seq != 0x1234 ||
        m.len != 5 || m.payload_len != 5) {
        printf("FAIL fields\n"); return 1;
    }
    if (!ht_is_glass_imu(&m) || ht_is_ht_condition(&m)) {
        printf("FAIL id predicates\n"); return 1;
    }
    int16_t dy = 0, dp = 0; uint8_t mode = 0;
    if (ht_decode_imu(&m, &dy, &dp, &mode) != 0 ||
        dy != -123 || dp != 456 || mode != 2) {
        printf("FAIL imu decode yaw=%d pitch=%d mode=%u\n", dy, dp, mode);
        return 1;
    }
    /* short payload rejected */
    ht_msg_t shortm = m;
    shortm.payload_len = 4;
    if (ht_decode_imu(&shortm, &dy, &dp, &mode) == 0) {
        printf("FAIL short imu accepted\n"); return 1;
    }
    /* truncated header rejected */
    if (ht_parse(buf, HT_HDR - 1, &m) == 0) {
        printf("FAIL short header accepted\n"); return 1;
    }
    /* header length clamp */
    put32(buf + 0x10, 0x100);
    if (ht_parse(buf, sizeof buf, &m) != 0 || m.payload_len != 8) {
        printf("FAIL length clamp len=%u\n", m.payload_len); return 1;
    }
    /* 0x15/0x08 condition payload */
    memset(buf, 0, sizeof buf);
    put32(buf + 0, HT_MSG_HT_COND);
    put16(buf + 4, 0x1c00);
    put16(buf + 6, 0x1902);
    put16(buf + 8, 0x0040);
    put32(buf + 0x10, 2);
    buf[HT_HDR] = 2;
    buf[HT_HDR + 1] = 1;
    if (ht_parse(buf, HT_HDR + 2, &m) != 0 || !ht_is_ht_condition(&m) ||
        ht_is_glass_imu(&m)) {
        printf("FAIL cond parse\n"); return 1;
    }
    uint8_t type = 0, value = 0;
    if (ht_decode_condition(&m, &type, &value) != 0 || type != 2 || value != 1) {
        printf("FAIL cond decode type=%u value=%u\n", type, value); return 1;
    }
    if (ht_decode_condition(&m, &type, &value) != 0) { /* still ok */ }
    m.payload_len = 1;
    if (ht_decode_condition(&m, &type, &value) == 0) {
        printf("FAIL short cond accepted\n"); return 1;
    }
    /* builder emits the same condition event framing */
    uint8_t built[HT_HDR + 2];
    if (ht_build_condition_event(built, sizeof built, 2, 1) != HT_HDR + 2) {
        printf("FAIL build length\n"); return 1;
    }
    if (ht_parse(built, sizeof built, &m) != 0 || !ht_is_ht_condition(&m) ||
        m.field4 != 0 || m.field6 != 0x1902 || m.attrib != 0x0040 ||
        m.len != 2 || m.payload_len != 2) {
        printf("FAIL build header\n"); return 1;
    }
    if (ht_decode_condition(&m, &type, &value) != 0 || type != 2 || value != 1) {
        printf("FAIL build payload\n"); return 1;
    }

    printf("test_headtrack_probe: OK (imu/condition parse, signed values, bounds, builder)\n");
    return 0;
}
