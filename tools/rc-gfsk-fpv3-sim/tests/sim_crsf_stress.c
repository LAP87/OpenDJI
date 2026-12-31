/* sim_crsf_stress.c -- host stress test of the CRSF (UARTE1 420k) input path.
 *  feed: valid frames (1M), byte-fragmented frames, garbage, bad-CRC, then valid again.
 *  checks: s_crsf_ok increment exact, channel mapping, s_crsf_badcrc behavior, no hang.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "sim.h"

void sniffer_setup(void);
void sniffer_test_sim_start(void);
void sniffer_test_command(char c, const char *arg);
void sniffer_test_sim_poll(void);
uint32_t sniffer_test_crsf_feed(const uint8_t *data, uint32_t len);
uint32_t sniffer_test_crsf_ok(void);
int sniffer_test_crsf_src(void);
int sniffer_test_dec_on(void);
uint16_t sniffer_test_sim_ch(int i);
uint16_t sniffer_test_crsf_ch(int i);
void sniffer_test_set_ch(int i, uint16_t v);
void sniffer_test_update_s13(void);
uint8_t sniffer_test_s13(int i);

/* sim.h API stubs (same as sim_live_test.c) */
void sim_reset(void) { }
void sim_load_frame(const sim_frame_t *f) { (void)f; }
bool sim_next_frame(sim_frame_t *out) { (void)out; return false; }
void sim_capture_write(const uint8_t *data, uint32_t len) { (void)data; (void)len; }
const uint8_t *sim_capture_data(uint32_t *len) { *len = 0; return NULL; }
void sim_note_freq(uint8_t freq) { (void)freq; }
void sim_note_led(uint8_t mask) { (void)mask; }
int usb_cdc_read_byte(void) { return -1; }

static uint8_t crc8_dvb(uint8_t crc, uint8_t b)
{
    crc ^= b;
    for (int i = 0; i < 8; i++) {
        crc = (uint8_t)((crc & 0x80u) ? ((uint8_t)(crc << 1) ^ 0xD5u) : (uint8_t)(crc << 1));
    }
    return crc;
}

static void build_rc_frame(uint8_t frame[26], const uint16_t ch[16])
{
    memset(frame, 0, 26u);
    frame[0] = 0xC8u;
    frame[1] = 24u;
    frame[2] = 0x16u;
    for (int i = 0; i < 16; i++) {
        for (int b = 0; b < 11; b++) {
            if ((ch[i] >> b) & 1u) {
                uint32_t bit = (uint32_t)i * 11u + (uint32_t)b;
                frame[3u + bit / 8u] |= (uint8_t)(1u << (bit % 8u));
            }
        }
    }
    uint8_t crc = 0u;
    for (int i = 2; i < 25; i++) { crc = crc8_dvb(crc, frame[i]); }
    frame[25] = crc;
}

static int failures;

int main(void)
{
    static uint16_t ch[16];
    static uint8_t frame[26];
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 0; i < 16; i++) ch[i] = (uint16_t)(172u + i * 100u);   /* 172..1672 */
    ch[5] = 1500u; ch[6] = 1500u; ch[7] = 900u; ch[8] = 900u; ch[9] = 900u; ch[10] = 992u; ch[15] = 1000u;
    build_rc_frame(frame, ch);

    sniffer_setup();
    sniffer_test_sim_start();
    sniffer_test_command('C', "1");
    printf("C1: src=%d dec=%d ok=%u\n", sniffer_test_crsf_src(), sniffer_test_dec_on(), sniffer_test_crsf_ok());
    if (sniffer_test_crsf_src() != 1) { printf("FAIL C1 did not select CRSF src\n"); failures++; }

    /* ---- 1) 1,000,000 valid frames (changing channel 0 each time) ---- */
    uint32_t ok0 = sniffer_test_crsf_ok();
    clock_t t0 = clock();
    uint32_t N = 1000000u;
    for (uint32_t k = 0; k < N; k++) {
        uint16_t c = (uint16_t)(172u + (k % 1639u));
        ch[0] = c;
        /* patch the 11-bit field of channel 0 directly: easiest rebuild */
        build_rc_frame(frame, ch);
        sniffer_test_crsf_feed(frame, 26u);
    }
    clock_t t1 = clock();
    uint32_t ok1 = sniffer_test_crsf_ok();
    double dt = (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
    printf("1M frames: ok %u->%u (delta %u) in %.2fs (%.0f frames/s)\n", ok0, ok1, ok1 - ok0, dt, N / dt);
    if (ok1 - ok0 != N) { printf("FAIL valid frame count mismatch\n"); failures++; }
    if (sniffer_test_crsf_ch(0) != ch[0]) { printf("FAIL ch0 mismatch got %u exp %u\n", sniffer_test_crsf_ch(0), ch[0]); failures++; }

    /* let sim copy CRSF ch -> sim ch (needs ok counter change + sim_poll) */
    sniffer_test_sim_poll();
    if (sniffer_test_sim_ch(0) != ch[0]) { printf("FAIL sim ch0 not updated: %u vs %u\n", sniffer_test_sim_ch(0), ch[0]); failures++; }
    printf("after poll: simch0=%u crsfch0=%u\n", sniffer_test_sim_ch(0), sniffer_test_crsf_ch(0));

    /* ---- 2) byte-fragmented 10000 frames ---- */
    for (int i = 0; i < 16; i++) ch[i] = (uint16_t)(300u + i * 60u);
    build_rc_frame(frame, ch);
    uint32_t ok2 = sniffer_test_crsf_ok();
    for (uint32_t k = 0; k < 10000u; k++) {
        for (int i = 0; i < 26; i++) sniffer_test_crsf_feed(&frame[i], 1u);
    }
    printf("fragmented: ok %u->%u (delta %u)\n", ok2, sniffer_test_crsf_ok(), sniffer_test_crsf_ok() - ok2);
    if (sniffer_test_crsf_ok() - ok2 != 10000u) { printf("FAIL fragmented count\n"); failures++; }

    /* ---- 3) garbage + bad CRC + recovery ---- */
    uint32_t okA = sniffer_test_crsf_ok();
    uint8_t garbage[4096];
    for (unsigned i = 0; i < sizeof garbage; i++) garbage[i] = (uint8_t)(i * 37u + 11u);
    sniffer_test_crsf_feed(garbage, sizeof garbage);
    uint32_t badA = 0; /* badcrc not exposed; use report only */
    (void)badA;
    /* corrupt one byte of a valid frame -> badcrc; then next frame must still count */
    uint8_t badf[26]; memcpy(badf, frame, 26); badf[10] ^= 0x01u;
    sniffer_test_crsf_feed(badf, 26u);
    uint32_t okB = sniffer_test_crsf_ok();
    sniffer_test_crsf_feed(frame, 26u);
    printf("garbage+badcrc: ok before=%u after bad=%u after good=%u\n", okA, okB, sniffer_test_crsf_ok());
    if (okB != okA) { printf("FAIL badcrc counted as ok\n"); failures++; }
    if (sniffer_test_crsf_ok() != okA + 1u) { printf("FAIL recovery after badcrc\n"); failures++; }

    /* ---- 4) 100k valid again (post-garbage recovery sustained) ---- */
    uint32_t okC = sniffer_test_crsf_ok();
    for (uint32_t k = 0; k < 100000u; k++) sniffer_test_crsf_feed(frame, 26u);
    printf("post-recovery 100k: delta %u\n", sniffer_test_crsf_ok() - okC);
    if (sniffer_test_crsf_ok() - okC != 100000u) { printf("FAIL post-recovery\n"); failures++; }

    /* ---- 5) C0 back to edge source ---- */
    sniffer_test_command('C', "0");
    if (sniffer_test_crsf_src() != 0) { printf("FAIL C0\n"); failures++; }

    printf("sim_crsf_stress: %s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
