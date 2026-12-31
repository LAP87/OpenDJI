/* sim_opt_test.c -- host test for the 2026-12-30 simulator changes:
 *   1) dial/channel_4 is mode-independent (mode4 centre S7=0x40 / c4=1024, not 0x3E/992)
 *   2) CRSF-loss failsafe: after timeout, g_fs_active=1 (ver1 replies gated -> FC failsafe)
 *   3) '7' S11 experiment: CH12..15 -> S11 2-bit x4 (mode4)
 *   4) '8' 3-pos AUX: mode4 S10 low6 = zone3 level (0/1/2)
 *   5) '9' extra-bit probe: S12 low byte OR, S8 byte 1, S7.7 from bit 23 (byte 2 bit 7),
 *      S9 byte 3 OR; clearing with 90 restores the baseline.
 *   6) mode-3 C1 single/double-click encoding (S11 0x0d/0x0e); host-side only,
 *      see findings for the live-capture evidence boundary.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "sim.h"

void sniffer_setup(void);
void sniffer_test_sim_start(void);
void sniffer_test_command(char c, const char *arg);
void sniffer_test_sim_poll(void);
uint32_t sniffer_test_crsf_feed(const uint8_t *data, uint32_t len);
uint32_t sniffer_test_crsf_ok(void);
int sniffer_test_crsf_src(void);
uint16_t sniffer_test_sim_ch(int i);
void sniffer_test_set_ch(int i, uint16_t v);
void sniffer_test_update_s13(void);
uint8_t sniffer_test_s13(int i);
int sniffer_test_fs_active(void);
uint16_t sniffer_test_fs_timeout_ms(void);
uint32_t sniffer_test_crsf_last_us(void);
int sniffer_test_s11_exp(void);
int sniffer_test_aux3pos(void);
void hw_delay_us(uint32_t us);

/* sim.h API stubs (same as sim_live_test/sim_crsf_stress) */
void sim_reset(void) { }
void sim_load_frame(const sim_frame_t *f) { (void)f; }
bool sim_next_frame(sim_frame_t *out) { (void)out; return false; }
void sim_capture_write(const uint8_t *data, uint32_t len) { (void)data; (void)len; }
const uint8_t *sim_capture_data(uint32_t *len) { *len = 0; return NULL; }
void sim_note_freq(uint8_t freq) { (void)freq; }
void sim_note_led(uint8_t mask) { (void)mask; }
int usb_cdc_read_byte(void) { return -1; }

static int failures;
static void check(int cond, const char *what)
{
    if (!cond) { failures++; printf("FAIL: %s\n", what); }
}

static uint8_t crc8_dvb(uint8_t crc, uint8_t b)
{
    crc ^= b;
    for (int i = 0; i < 8; i++)
        crc = (uint8_t)((crc & 0x80u) ? ((uint8_t)(crc << 1) ^ 0xD5u) : (uint8_t)(crc << 1));
    return crc;
}

static void build_rc_frame(uint8_t frame[26], const uint16_t ch[16])
{
    memset(frame, 0, 26u);
    frame[0] = 0xC8u; frame[1] = 24u; frame[2] = 0x16u;
    for (int i = 0; i < 16; i++)
        for (int b = 0; b < 11; b++)
            if ((ch[i] >> b) & 1u) {
                uint32_t bit = (uint32_t)i * 11u + (uint32_t)b;
                frame[3u + bit / 8u] |= (uint8_t)(1u << (bit % 8u));
            }
    uint8_t crc = 0u;
    for (int i = 2; i < 25; i++) crc = crc8_dvb(crc, frame[i]);
    frame[25] = crc;
}

/* channel_4 = 11-bit at bit offset 44 (payload[6] hi nibble = bits44..47, payload[7] = bits48..54) */
static uint16_t c4_from_s13(void)
{
    uint64_t v = 0;
    for (int i = 0; i < 6; i++) v |= (uint64_t)sniffer_test_s13(1 + i) << (8 * i);
    return (uint16_t)((((uint32_t)sniffer_test_s13(7) & 0x7Fu) << 4) | (uint16_t)((v >> 44) & 0xFu));
}

static void set_all_ch(uint16_t v)
{
    for (int i = 0; i < 16; i++) sniffer_test_set_ch(i, v);
}

int main(void)
{
    uint16_t ch[16];
    uint8_t frame[26];
    setvbuf(stdout, NULL, _IONBF, 0);

    sniffer_setup();
    sniffer_test_sim_start();

    /* ---------- 1) dial / channel_4: mode-independent 0x16..0x40..0x69 ---------- */
    sniffer_test_command('4', "");          /* mode4 */
    set_all_ch(992u);
    sniffer_test_update_s13();
    printf("mode4 dial centre: S7=0x%02X c4=%u (expect 0x40 / 1024)\n",
           sniffer_test_s13(7), c4_from_s13());
    check(sniffer_test_s13(7) == 0x40u, "mode4 dial centre S7 must be 0x40");
    check(c4_from_s13() == 1024u, "mode4 dial centre channel_4 must be 1024");

    sniffer_test_set_ch(10, 172u);          /* wheel min */
    sniffer_test_update_s13();
    printf("mode4 dial min: S7=0x%02X c4=%u (expect 0x16 / 364)\n", sniffer_test_s13(7), c4_from_s13());
    check(sniffer_test_s13(7) == 0x16u, "mode4 dial min S7 0x16");
    check(c4_from_s13() == 364u, "mode4 dial min c4 364");

    sniffer_test_set_ch(10, 1811u);         /* wheel max */
    sniffer_test_update_s13();
    printf("mode4 dial max: S7=0x%02X c4=%u (expect 0x69 / 1684)\n", sniffer_test_s13(7), c4_from_s13());
    check(sniffer_test_s13(7) == 0x69u, "mode4 dial max S7 0x69");
    check(c4_from_s13() == 1684u, "mode4 dial max c4 1684");

    set_all_ch(992u);
    sniffer_test_update_s13();
    sniffer_test_command('3', "");          /* mode3: same baseline (must be unchanged) */
    set_all_ch(992u);
    sniffer_test_update_s13();
    check(sniffer_test_s13(7) == 0x40u && c4_from_s13() == 1024u, "mode3 dial centre unchanged");
    sniffer_test_command('4', "");
    set_all_ch(992u);
    sniffer_test_update_s13();

    /* ---------- 2) S11 experiment ('7') ---------- */
    check(sniffer_test_s13(11) == 0x00u, "mode4 S11 baseline 0");
    sniffer_test_command('7', "");
    check(sniffer_test_s11_exp() == 1, "s11_exp on");
    sniffer_test_set_ch(11, 172u);          /* level 0 */
    sniffer_test_set_ch(12, 992u);          /* level 1 */
    sniffer_test_set_ch(13, 1500u);         /* level 2 */
    sniffer_test_set_ch(14, 992u);          /* level 1 */
    sniffer_test_update_s13();
    printf("S11 exp: 0x%02X (expect 0x64)\n", sniffer_test_s13(11));
    check(sniffer_test_s13(11) == 0x64u, "S11 exp value 0x64");
    sniffer_test_command('7', "");
    sniffer_test_update_s13();
    check(sniffer_test_s13(11) == 0x00u, "S11 back to 0 when exp off");
    for (int i = 11; i <= 14; i++) sniffer_test_set_ch(i, 992u);

    /* ---------- 3) 3-pos AUX ('8'): S10 low6 from level ---------- */
    sniffer_test_command('8', "");
    check(sniffer_test_aux3pos() == 1, "aux3pos on");
    set_all_ch(992u);
    sniffer_test_update_s13();
    printf("3pos idle S10=0x%02X (expect 0x55)\n", sniffer_test_s13(10));
    check(sniffer_test_s13(10) == 0x55u, "3pos idle S10 0x55");
    sniffer_test_set_ch(6, 172u);           /* C1 field level 0 */
    sniffer_test_set_ch(10, 992u);          /* start level 1 */
    sniffer_test_set_ch(8, 1811u);          /* pause level 2 */
    sniffer_test_update_s13();
    printf("3pos mixed S10=0x%02X (expect 0x46)\n", sniffer_test_s13(10));
    check(sniffer_test_s13(10) == 0x46u, "3pos mixed S10 0x46");
    sniffer_test_command('8', "");
    set_all_ch(992u);
    sniffer_test_update_s13();

    /* ---------- 4) CRSF-loss failsafe ('6') ---------- */
    printf("fs timeout default=%u\n", sniffer_test_fs_timeout_ms());
    check(sniffer_test_fs_timeout_ms() == 500u, "default fs timeout 500");
    check(sniffer_test_fs_active() == 0, "fs inactive before any CRSF");
    sniffer_test_sim_poll();
    check(sniffer_test_fs_active() == 0, "fs inactive with no CRSF seen");

    for (int i = 0; i < 16; i++) ch[i] = 992u;
    ch[0] = 1100u; ch[1] = 1200u; ch[2] = 800u; ch[3] = 1400u;
    build_rc_frame(frame, ch);
    sniffer_test_command('C', "1");         /* UARTE1 CRSF source */
    check(sniffer_test_crsf_src() == 1, "C1 selects CRSF src");
    sniffer_test_crsf_feed(frame, 26u);
    check(sniffer_test_crsf_last_us() != 0, "crsf timestamp set");
    sniffer_test_sim_poll();
    check(sniffer_test_fs_active() == 0, "fs inactive right after CRSF frame");

    hw_delay_us(400000u);
    sniffer_test_sim_poll();
    check(sniffer_test_fs_active() == 0, "fs still inactive at 400ms (<500)");
    hw_delay_us(200000u);
    sniffer_test_sim_poll();
    printf("after 600ms silence: fs_active=%d\n", sniffer_test_fs_active());
    check(sniffer_test_fs_active() == 1, "fs active after 600ms silence");

    sniffer_test_crsf_feed(frame, 26u);
    sniffer_test_sim_poll();
    check(sniffer_test_fs_active() == 0, "fs cleared by fresh CRSF frame");

    /* timeout 0 disables */
    sniffer_test_command('6', "0");
    check(sniffer_test_fs_timeout_ms() == 0, "6 0 sets timeout 0");
    hw_delay_us(2000000u);
    sniffer_test_sim_poll();
    check(sniffer_test_fs_active() == 0, "fs off when timeout=0");
    sniffer_test_command('6', "500");

    /* V command re-arms (manual injection path not blocked by an old timestamp) */
    sniffer_test_command('V', "0,1500");
    check(sniffer_test_crsf_last_us() == 0, "V resets failsafe anchor");

    /* ---------- 5) extra-bit probe ('9<8hex>') ---------- */
    sniffer_test_command('4', "");
    set_all_ch(992u);
    sniffer_test_command('9', "0");
    sniffer_test_update_s13();
    printf("probe baseline: S7=0x%02X S8=0x%02X S9=0x%02X S12=0x%02X\n",
           sniffer_test_s13(7), sniffer_test_s13(8),
           sniffer_test_s13(9), sniffer_test_s13(12));
    check(sniffer_test_s13(7) == 0x40u, "probe baseline S7 0x40");
    check(sniffer_test_s13(8) == 0x00u, "probe baseline S8 0");
    check(sniffer_test_s13(9) == 0x12u, "probe baseline S9 0x12");
    check(sniffer_test_s13(12) == 0x04u, "probe baseline S12 0x04");

    sniffer_test_command('9', "40");        /* low byte -> S12 OR: 0x04 | 0x40 = 0x44 */
    sniffer_test_update_s13();
    printf("extra 9 40: S12=0x%02X (expect 0x44)\n", sniffer_test_s13(12));
    check(sniffer_test_s13(12) == 0x44u, "probe low byte ORs S12");
    check(sniffer_test_s13(7) == 0x40u && sniffer_test_s13(8) == 0x00u,
          "probe low byte leaves S7/S8");

    sniffer_test_command('9', "00800000");  /* byte 2 bit 7 = bit 23 -> S7.7 */
    sniffer_test_update_s13();
    printf("extra 9 00800000: S7=0x%02X (expect 0xC0)\n", sniffer_test_s13(7));
    check(sniffer_test_s13(7) == 0xC0u, "probe bit 23 sets S7.7");
    check(sniffer_test_s13(12) == 0x04u, "probe bit 23 leaves S12");

    sniffer_test_command('9', "0000FF00");  /* byte 1 -> S8 */
    sniffer_test_update_s13();
    printf("extra 9 0000FF00: S8=0x%02X (expect 0xFF)\n", sniffer_test_s13(8));
    check(sniffer_test_s13(8) == 0xFFu, "probe byte 1 sets S8");
    check(sniffer_test_s13(7) == 0x40u, "probe byte 1 leaves S7");

    sniffer_test_command('9', "01000000");  /* byte 3 bit 0 -> S9 bit 0 OR */
    sniffer_test_update_s13();
    printf("extra 9 01000000: S9=0x%02X (expect 0x13)\n", sniffer_test_s13(9));
    check(sniffer_test_s13(9) == 0x13u, "probe byte 3 ORs S9");
    check(sniffer_test_s13(12) == 0x04u, "probe byte 3 leaves S12");

    sniffer_test_command('9', "0");
    sniffer_test_update_s13();
    check(sniffer_test_s13(7) == 0x40u && sniffer_test_s13(8) == 0x00u &&
          sniffer_test_s13(9) == 0x12u && sniffer_test_s13(12) == 0x04u,
          "probe cleared restores baseline");

    /* ---------- 6) mode-3 C1 single/double-click encoding (host only) ---------- */
    sniffer_test_command('3', "");
    set_all_ch(992u);
    sniffer_test_update_s13();
    check(sniffer_test_s13(11) == 0x0cu, "mode3 C1 idle 0x0c");
    sniffer_test_set_ch(6, 1800u);          /* first press */
    sniffer_test_update_s13();
    check(sniffer_test_s13(11) == 0x0du, "mode3 C1 single-press 0x0d");
    sniffer_test_set_ch(6, 992u);           /* release: single-click pulse */
    sniffer_test_update_s13();
    check(sniffer_test_s13(11) == 0x0du, "mode3 C1 single-release 0x0d");
    sniffer_test_set_ch(6, 1800u);          /* second press inside 350 ms */
    sniffer_test_update_s13();
    check(sniffer_test_s13(11) == 0x0eu, "mode3 C1 double-press 0x0e");
    sniffer_test_set_ch(6, 992u);           /* release: double-click pulse */
    sniffer_test_update_s13();
    check(sniffer_test_s13(11) == 0x0eu, "mode3 C1 double-release 0x0e");
    sniffer_test_update_s13();              /* next S13 build returns to idle */
    check(sniffer_test_s13(11) == 0x0cu, "mode3 C1 returns to idle 0x0c");

    printf("sim_opt_test: %s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
