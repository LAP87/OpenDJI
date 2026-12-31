/* sniffer_main.c -- DJI RC <-> Goggles 3 2.4G ESB sniffer firmware.
 *
 * Target : nRF52840 (also builds for nRF52832 / nRF52810 with a smaller
 *          channel table; the RADIO programming is identical)
 * Output : binary record stream on UARTE0 (PCA10056 Virtual COM Port)
 * Input  : one-line ASCII commands on the same UART (optional)
 *
 * What it does
 * ------------
 *   * configures the RADIO exactly like the DJI nRF52810 modem firmware does
 *     (address E7E7E7E7E7 / CRC-16-CCITT-FALSE / whitening / 1 Mbps GFSK),
 *   * hops over the channels of the DJI 2.4G plan (2402..2408 and
 *     2468..2474 MHz in 2 MHz steps) with a settable dwell time,
 *   * streams every received packet to the PC with channel, RSSI, timestamp,
 *     the on-air LENGTH byte and the received CRC bytes,
 *   * flags pairing frames (the 61-byte payload carrying the 48-byte
 *     AES-128-ECB protected conninfo) so the PC can pick them out instantly.
 *
 * The PC side (pc/pair_decode.py) does the AES-128-ECB_0 decryption and the
 * CRC-32/MPEG-2 self-check, see work/gfsk/nrf-sniffer.md.
 */
#include "usb_cdc.h"
#include "hw.h"
#include "sniffer_core.h"

#include "string_min.h"

/* ------------------------------------------------------------------ */
/* configuration                                                      */
/* ------------------------------------------------------------------ */
static radio_cfg_t g_cfg;
static uint8_t  g_ch_idx;
static uint8_t  g_table_id;
static stat_t   g_stat;
static bool     g_auto_lock;
static bool     g_manual;                  /* 1 = base set by command, sweep paused */
static uint8_t  g_lock_ch;
static uint32_t g_lock_until_us;
static uint32_t g_last_stat_us;
static uint32_t g_led_off_us;
static uint8_t  g_rssi_max[8];
static uint32_t g_rssi_cnt[8];

/* packet format variants: (has_len_field, len_off, payload_off)
 *
 * The on-air / packet-RAM field order on nRF52840 is
 *     Preamble | Address | S0 | LENGTH | S1 | PAYLOAD | CRC        (PS 6.20)
 * and the DJI modem firmware uses PCNF0 = 0x00050008, i.e.
 *     LFLEN=8, S0LEN=0, S1LEN=5, S1INCL=0, PLEN=0        (bitfields header)
 * => RAM layout [LENGTH][S1][payload][CRC] -> payload starts at buf[2].
 * That is fmt 1, the default.  The other entries cover the alternatives so a
 * field run can resolve any remaining doubt with the 'f' command.
 *
 *   f0 : LEN@0, payload@1   (LFLEN only, no S1 - not the DJI format)
 *   f1 : LEN@0, payload@2   (LEN + S1)                ** DJI default **
 *   f2 : LEN@1, payload@2   (S0 + LEN)
 *   f3 : LEN@1, payload@3   (S0 + LEN + S1)
 *   f4 : no LEN, payload@2, STATLEN bytes (PCNF0 = 0x00010100: S0 + S1)
 *   f5 : no LEN, payload@1, STATLEN bytes
 */
#define FMT_MAX 5u

typedef struct {
    bool    has_len;
    uint8_t len_off;
    uint8_t payload_off;
} fmt_desc_t;

static const fmt_desc_t k_fmt[FMT_MAX + 1] = {
    { true,  0, 1 },   /* f0 */
    { true,  0, 2 },   /* f1  DJI default */
    { true,  1, 2 },   /* f2 */
    { true,  1, 3 },   /* f3 */
    { false, 0, 2 },   /* f4 */
    { false, 0, 1 },   /* f5 */
};


/* ------------------------------------------------------------------ */
/* helpers                                                            */
/* ------------------------------------------------------------------ */
static uint8_t s_rec[320];

static void emit(const uint8_t *data, uint32_t len)
{
    hw_uart_write(data, len);
}

static void emit_text(const char *s)
{
    uint32_t n = core_build_text(s_rec, s);
    emit(s_rec, n);
}


/* ------------------------------------------------------------------ */
/* CRSF monitor on D0 = P0.02 = UARTE1 RXD (420000 8N1)  [2026-12-18]  */
/*   'C1' -> enable monitor ; 'C0' -> disable ; 'C' -> report once      */
/* ------------------------------------------------------------------ */
#include "nrf52840.h"

#define U1_BASE           0x40028000u
#define U1_TASKS_STARTRX  REG32(U1_BASE + 0x000u)
#define U1_TASKS_FLUSHRX  REG32(U1_BASE + 0x02Cu)
#define U1_EVENTS_ENDRX   REG32(U1_BASE + 0x110u)
#define U1_EVENTS_ERROR   REG32(U1_BASE + 0x124u)
#define U1_INTENSET       REG32(U1_BASE + 0x304u)
#define U1_INTENCLR       REG32(U1_BASE + 0x308u)
#define U1_ERRORSRC       REG32(U1_BASE + 0x480u)
#define U1_ENABLE         REG32(U1_BASE + 0x500u)
#define U1_PSEL_TXD       REG32(U1_BASE + 0x50Cu)
#define U1_PSEL_RXD       REG32(U1_BASE + 0x514u)
#define U1_BAUDRATE       REG32(U1_BASE + 0x524u)
#define U1_RXD_PTR        REG32(U1_BASE + 0x534u)
#define U1_RXD_MAXCNT     REG32(U1_BASE + 0x538u)
#define U1_RXD_AMOUNT     REG32(U1_BASE + 0x53Cu)

#define CRSF_IRQ_UARTE1   40u
#define CRSF_BAUD_420K    0x06B8A2ECu
#define CRSF_DMA_LEN      255u
#define CRSF_RING_LEN     1024u

static uint8_t  s_crsf_dma[CRSF_DMA_LEN] __attribute__((aligned(4)));
static uint8_t  s_crsf_ring[CRSF_RING_LEN];
static volatile uint16_t s_crsf_head, s_crsf_tail;
static volatile uint32_t s_crsf_rxbytes, s_crsf_rxerr, s_crsf_rxev;
static uint8_t  s_crsf_inited;
static uint8_t  s_crsf_on;
static uint8_t  s_crsf_pstate, s_crsf_plen, s_crsf_pidx;
static uint8_t  s_crsf_pbuf[64];
static uint16_t s_crsf_ch[16];
static uint32_t s_crsf_ok, s_crsf_badcrc, s_crsf_notrc;

/* 2026-12-30: CRSF-loss failsafe + mode4 experiments ---------------------- */
static uint16_t g_fs_timeout_ms = 500u;  /* CRSF 失联超过此 ms → 停发 ver1 (模拟遥控丢失 → FC failsafe)；0=关。'6<ms>' */
static uint8_t  g_fs_active;             /* 1 = 当前处于 failsafe (停发) */
static uint32_t g_crsf_last_ok_us;       /* 最近一次有效 CRSF 帧的 hw_time_us(); 0=还没收到过 */
static uint8_t  g_s11_exp;               /* '7': mode4 把 CH12..15 (idx11..14) 2-bit 编码进 S11 (实验) */
static uint8_t  g_aux3pos;               /* '8': mode4 S10 low6 三个 2-bit 字段按 3 档 level 直接编码 (0/1/2) */
static uint32_t g_extra_bits;            /* '9<8hex>': byte 0 ORs S12, byte 1 = S8, byte 2 bit 7 (bit 23) ORs S7.7, byte 3 ORs S9 */
static uint8_t  s_crsf_raw[64];
static volatile uint32_t s_crsf_rawlen;
static uint32_t s_crsf_last_report_us;

void UARTE1_IRQHandler(void)
{
    if (U1_EVENTS_ENDRX) {
        U1_EVENTS_ENDRX = 0;
        uint32_t n = U1_RXD_AMOUNT;
        for (uint32_t i = 0; i < n; i++) {
            uint16_t nx = (uint16_t)((s_crsf_head + 1u) % CRSF_RING_LEN);
            if (nx != s_crsf_tail) {
                s_crsf_ring[s_crsf_head] = s_crsf_dma[i];
                s_crsf_head = nx;
            }
        }
        s_crsf_rxbytes += n;
        s_crsf_rxev++;
        U1_RXD_PTR = (uint32_t)(uintptr_t)s_crsf_dma;
        U1_RXD_MAXCNT = CRSF_DMA_LEN;
        U1_TASKS_STARTRX = 1;
    }
    if (U1_EVENTS_ERROR) {
        U1_EVENTS_ERROR = 0;
        s_crsf_rxerr++;
        {
            /* what did the UART actually get before the error? keep it */
            uint32_t n = U1_RXD_AMOUNT;
            if (n > sizeof(s_crsf_raw)) { n = sizeof(s_crsf_raw); }
            for (uint32_t i = 0; i < n; i++) { s_crsf_raw[i] = s_crsf_dma[i]; }
            s_crsf_rawlen = n;
            /* also feed them to the CRSF parser so 'ok/bad' can react */
            for (uint32_t i = 0; i < n; i++) {
                uint16_t nx = (uint16_t)((s_crsf_head + 1u) % CRSF_RING_LEN);
                if (nx != s_crsf_tail) { s_crsf_ring[s_crsf_head] = s_crsf_dma[i]; s_crsf_head = nx; }
            }
            s_crsf_rxbytes += n;
        }
        U1_ERRORSRC = 0xFFFFFFFFu;
        U1_TASKS_FLUSHRX = 1;
        U1_RXD_PTR = (uint32_t)(uintptr_t)s_crsf_dma;
        U1_RXD_MAXCNT = CRSF_DMA_LEN;
        U1_TASKS_STARTRX = 1;
    }
}

static void crsf_hw_init(void)
{
    if (s_crsf_inited) { return; }
    GPIO_PIN_CNF(2u) = GPIO_CNF_INPUT_PULLUP;   /* D0 = P0.02 as UART RX */
    U1_ENABLE = 0u;
    U1_PSEL_TXD = 0xFFFFFFFFu;
    U1_PSEL_RXD = 2u;                      /* P0.02 = D0 */
    U1_BAUDRATE = CRSF_BAUD_420K;
    U1_EVENTS_ENDRX = 0; U1_EVENTS_ERROR = 0;
    U1_ERRORSRC = 0xFFFFFFFFu;
    U1_RXD_PTR = (uint32_t)(uintptr_t)s_crsf_dma;
    U1_RXD_MAXCNT = CRSF_DMA_LEN;
    U1_ENABLE = 8u;
    U1_TASKS_STARTRX = 1;
    /* NOTE: the sniffer's hand-written vector table is short/mis-indexed
     * after IRQ 25, so UARTE1 (CMSIS IRQ 40) cannot be taken - poll the
     * EVENTS_ENDRX flag from the main loop instead. */
    U1_INTENCLR = 0xFFFFFFFFu;
    s_crsf_inited = 1u;
}

static uint8_t crsf_crc8_dvb(uint8_t crc, uint8_t b)
{
    crc ^= b;
    for (int i = 0; i < 8; i++) {
        crc = (uint8_t)((crc & 0x80u) ? ((uint8_t)(crc << 1) ^ 0xD5u) : (uint8_t)(crc << 1));
    }
    return crc;
}

static void crsf_unpack11(const uint8_t *p, uint16_t out[16])
{
    uint32_t acc = 0, bits = 0, idx = 0;
    for (int i = 0; i < 16; i++) {
        while (bits < 11u) { acc |= ((uint32_t)p[idx++]) << bits; bits += 8u; }
        out[i] = (uint16_t)(acc & 0x7FFu); acc >>= 11; bits -= 11u;
    }
}

static void crsf_feed_byte(uint8_t b)
{
    if (s_crsf_pstate == 0) {
        if (b == 0xC8u || b == 0xEAu || b == 0xECu) { s_crsf_pbuf[0] = b; s_crsf_pstate = 1u; }
        return;
    }
    if (s_crsf_pstate == 1) {
        if (b < 2u || b > 62u) { s_crsf_pstate = 0u; return; }
        s_crsf_plen = b; s_crsf_pbuf[1] = b; s_crsf_pidx = 0u; s_crsf_pstate = 2u;
        return;
    }
    s_crsf_pbuf[2u + s_crsf_pidx++] = b;
    if (s_crsf_pidx < s_crsf_plen) { return; }
    s_crsf_pstate = 0u;
    {
        uint8_t crc = 0u;
        for (uint32_t i = 2u; i < 2u + s_crsf_plen - 1u; i++) { crc = crsf_crc8_dvb(crc, s_crsf_pbuf[i]); }
        if (crc != s_crsf_pbuf[2u + s_crsf_plen - 1u]) { s_crsf_badcrc++; return; }
        if (s_crsf_pbuf[2] != 0x16u || s_crsf_plen < 24u) { s_crsf_notrc++; return; }
        crsf_unpack11(&s_crsf_pbuf[3], s_crsf_ch);
        s_crsf_ok++;
        g_crsf_last_ok_us = hw_time_us();   /* 2026-12-30: failsafe 计时锚点 (UARTE1 源) */
    }
}

/* mapping mirror of rc-spoof-fw/src/rc_channels.c (2026-12-18 decode) */
static uint16_t crsf_axis_dji(uint16_t v)
{
    if (v < 172u) { v = 172u; }
    if (v > 1811u) { v = 1811u; }
    return (uint16_t)(364u + (uint32_t)(((uint32_t)(v - 172u) * 1320u + 819u) / 1639u));
}

static uint8_t crsf_wheel_pct(uint16_t v)
{
    if (v < 172u) { v = 172u; }
    if (v > 1811u) { v = 1811u; }
    return (uint8_t)(((uint32_t)(v - 172u) * 100u + 819u) / 1639u);
}

static uint8_t crsf_zone3(uint16_t v)
{
    return (v < 600u) ? 0u : ((v > 1400u) ? 2u : 1u);
}

static uint32_t crsf_app_s(char *b, uint32_t p, const char *s) { while (*s) { b[p++] = *s++; } return p; }
static uint32_t crsf_app_u(char *b, uint32_t p, uint32_t v)
{
    char t[12]; int n = 0;
    if (v == 0u) { t[n++] = '0'; }
    while (v) { t[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (n) { b[p++] = t[--n]; }
    return p;
}

static void crsf_report(void)
{
    char b[124];
    uint32_t p = 0;

    p = crsf_app_s(b, p, "CRSF ok="); p = crsf_app_u(b, p, s_crsf_ok);
    p = crsf_app_s(b, p, " bad=");   p = crsf_app_u(b, p, s_crsf_badcrc);
    p = crsf_app_s(b, p, " rx=");    p = crsf_app_u(b, p, s_crsf_rxbytes);
    p = crsf_app_s(b, p, " ch");
    for (int i = 0; i < 16; i++) { b[p++] = ' '; p = crsf_app_u(b, p, s_crsf_ch[i]); }
    b[p] = 0; emit_text(b);

    p = 0;
    p = crsf_app_s(b, p, "MAP s");
    for (int i = 0; i < 4; i++) { b[p++] = ' '; p = crsf_app_u(b, p, crsf_axis_dji(s_crsf_ch[i])); }
    p = crsf_app_s(b, p, " wp=");  p = crsf_app_u(b, p, crsf_wheel_pct(s_crsf_ch[4]));
    p = crsf_app_s(b, p, " S7=");  p = crsf_app_u(b, p, (uint32_t)(22u + (crsf_wheel_pct(s_crsf_ch[4]) * 83u + 50u) / 100u));
    p = crsf_app_s(b, p, " mode="); p = crsf_app_u(b, p, crsf_zone3(s_crsf_ch[5]));
    p = crsf_app_s(b, p, " un=");   p = crsf_app_u(b, p, crsf_zone3(s_crsf_ch[6]));
    p = crsf_app_s(b, p, " lv=");
    p = crsf_app_u(b, p, (s_crsf_ch[7] > 1400u) ? 1u : 0u); b[p++] = '/';
    p = crsf_app_u(b, p, (s_crsf_ch[8] > 1400u) ? 1u : 0u); b[p++] = '/';
    p = crsf_app_u(b, p, (s_crsf_ch[9] > 1400u) ? 1u : 0u);
    b[p] = 0; emit_text(b);
}

static void crsf_hw_poll(void)
{
    if (!s_crsf_inited) { return; }
    if (U1_EVENTS_ENDRX) {
        U1_EVENTS_ENDRX = 0;
        uint32_t n = U1_RXD_AMOUNT;
        for (uint32_t i = 0; i < n; i++) {
            uint16_t nx = (uint16_t)((s_crsf_head + 1u) % CRSF_RING_LEN);
            if (nx != s_crsf_tail) { s_crsf_ring[s_crsf_head] = s_crsf_dma[i]; s_crsf_head = nx; }
        }
        s_crsf_rxbytes += n;
        U1_RXD_PTR = (uint32_t)(uintptr_t)s_crsf_dma;
        U1_RXD_MAXCNT = CRSF_DMA_LEN;
        U1_TASKS_STARTRX = 1;
    }
    if (U1_EVENTS_ERROR) {
        U1_EVENTS_ERROR = 0;
        s_crsf_rxerr++;
        U1_ERRORSRC = 0xFFFFFFFFu;
        U1_TASKS_FLUSHRX = 1;
        U1_RXD_PTR = (uint32_t)(uintptr_t)s_crsf_dma;
        U1_RXD_MAXCNT = CRSF_DMA_LEN;
        U1_TASKS_STARTRX = 1;
    }
}


static uint32_t crsf_app_hex8(char *b, uint32_t p, uint32_t v)
{
    for (int k = 7; k >= 0; k--) { b[p++] = "0123456789abcdef"[(v >> (k * 4)) & 0xFu]; }
    return p;
}

/* 'D' command: what does the hardware actually see on D0 / P0.02 ? */
static void crsf_diag(void)
{
    char b[124];
    uint32_t p = 0;
    uint32_t cnf = GPIO_PIN_CNF(2u);
    uint32_t prev = (GPIO_IN >> 2) & 1u;
    uint32_t ones = 0u, toggles = 0u;
    for (uint32_t i = 0; i < 500000u; i++) {
        uint32_t v = (GPIO_IN >> 2) & 1u;
        if (v != prev) { toggles++; prev = v; }
        ones += v;
    }
    p = crsf_app_s(b, p, "DIAG cnf="); p = crsf_app_hex8(b, p, cnf);
    p = crsf_app_s(b, p, " lvl="); p = crsf_app_u(b, p, prev);
    p = crsf_app_s(b, p, " tog="); p = crsf_app_u(b, p, toggles);
    p = crsf_app_s(b, p, " ones="); p = crsf_app_u(b, p, ones);
    b[p] = 0; emit_text(b);

    p = 0;
    p = crsf_app_s(b, p, "DIAG2 en="); p = crsf_app_u(b, p, U1_ENABLE);
    p = crsf_app_s(b, p, " psel="); p = crsf_app_u(b, p, U1_PSEL_RXD);
    p = crsf_app_s(b, p, " baud="); p = crsf_app_hex8(b, p, U1_BAUDRATE);
    p = crsf_app_s(b, p, " ev="); p = crsf_app_u(b, p, U1_EVENTS_ENDRX);
    p = crsf_app_s(b, p, " amt="); p = crsf_app_u(b, p, U1_RXD_AMOUNT);
    p = crsf_app_s(b, p, " rx="); p = crsf_app_u(b, p, s_crsf_rxbytes);
    p = crsf_app_s(b, p, " rxerr="); p = crsf_app_u(b, p, s_crsf_rxerr);
    b[p] = 0; emit_text(b);
}


/* edge timing: measure the shortest/longest interval between pin transitions */
static void crsf_timing(void)
{
    char b[124];
    uint32_t p = 0;
    uint32_t prev = (GPIO_IN >> 2) & 1u;
    uint32_t last = hw_time_us();
    uint32_t t0 = last;
    uint32_t n = 0u, mn = 0xFFFFFFFFu, mx = 0u;
    while ((uint32_t)(hw_time_us() - t0) < 60000u) {   /* 60 ms window */
        uint32_t v = (GPIO_IN >> 2) & 1u;
        if (v != prev) {
            uint32_t now = hw_time_us();
            uint32_t d = (uint32_t)(now - last);
            if (n > 0u) { if (d < mn) mn = d; if (d > mx) mx = d; }
            last = now; prev = v; n++;
        }
    }
    p = crsf_app_s(b, p, "TIM n="); p = crsf_app_u(b, p, n);
    p = crsf_app_s(b, p, " min="); p = crsf_app_u(b, p, (mn == 0xFFFFFFFFu) ? 0u : mn);
    p = crsf_app_s(b, p, " max="); p = crsf_app_u(b, p, mx);
    b[p] = 0; emit_text(b);
}

/* baud -> UARTE BAUDRATE register value (round(b*2^28/1e6)); table avoids
 * the 64-bit division runtime (__aeabi_uldivmod) which we do not link */
static uint32_t crsf_baud_raw(uint32_t b)
{
    switch (b) {
        case 38400u:   return 0x009D4952u;
        case 57600u:   return 0x00EBEDFAu;
        case 115200u:  return 0x01D7DBF5u;
        case 230400u:  return 0x03AFB7E9u;
        case 250000u:  return 0x04000000u;
        case 400000u:  return 0x06666666u;
        case 420000u:  return 0x06B851ECu;
        case 460800u:  return 0x075F6FD2u;
        case 500000u:  return 0x08000000u;
        case 921600u:  return 0x0EBEDFA4u;
        case 1000000u: return 0x10000000u;
        default:       return 0u;
    }
}

/* set UARTE1 baudrate (decimal), restart RX, clear CRSF counters */
static void crsf_set_baud(uint32_t baud)
{
    crsf_hw_init();
    U1_ENABLE = 0u;
    U1_BAUDRATE = crsf_baud_raw(baud);
    U1_EVENTS_ENDRX = 0; U1_EVENTS_ERROR = 0;
    U1_ERRORSRC = 0xFFFFFFFFu;
    U1_RXD_PTR = (uint32_t)(uintptr_t)s_crsf_dma;
    U1_RXD_MAXCNT = CRSF_DMA_LEN;
    U1_ENABLE = 8u;
    U1_TASKS_FLUSHRX = 1;
    U1_TASKS_STARTRX = 1;
    s_crsf_pstate = 0; s_crsf_plen = 0; s_crsf_pidx = 0;
    s_crsf_ok = 0; s_crsf_badcrc = 0; s_crsf_notrc = 0;
    s_crsf_rxbytes = 0; s_crsf_rxerr = 0;
    s_crsf_head = s_crsf_tail = 0;
}


/* 'X': hex dump of the raw bytes captured on the last UARTE error */
static void crsf_dump_raw(void)
{
    char b[124];
    uint32_t p = 0, n = s_crsf_rawlen;
    if (n > 36u) { n = 36u; }
    p = crsf_app_s(b, p, "RAW n="); p = crsf_app_u(b, p, s_crsf_rawlen); b[p++] = ' ';
    for (uint32_t i = 0; i < n; i++) {
        b[p++] = "0123456789abcdef"[(s_crsf_raw[i] >> 4) & 0xF];
        b[p++] = "0123456789abcdef"[s_crsf_raw[i] & 0xF];
    }
    b[p] = 0; emit_text(b);
}


/* 'Y': wait for the first edge, then capture edge intervals (us) for 5 ms */
#define CRSF_EDGE_MAX 400u
static uint16_t s_edge_dt[CRSF_EDGE_MAX];
static uint32_t s_edge_n;
static uint32_t s_edge_lvl0;
static void crsf_edgecap(void)
{
    uint32_t prev = (GPIO_IN >> 2) & 1u;
    uint32_t lvl0 = prev;
    uint32_t tw = hw_time_us();
    while (((GPIO_IN >> 2) & 1u) == prev) {
        if ((uint32_t)(hw_time_us() - tw) >= 30000u) { emit_text("EDGE none"); return; }
    }
    prev ^= 1u;                      /* level after first edge */
    uint32_t t_last = hw_time_us();
    uint32_t t0 = t_last;
    uint32_t n = 0u, it = 0u;
    for (;;) {
        uint32_t v = (GPIO_IN >> 2) & 1u;
        if (v != prev) {
            uint32_t now = hw_time_us();
            uint32_t d = (uint32_t)(now - t_last);
            if (n < CRSF_EDGE_MAX) { s_edge_dt[n++] = (uint16_t)(d > 0xFFFFu ? 0xFFFFu : d); }
            t_last = now; prev = v;
            if (n >= CRSF_EDGE_MAX) { break; }
        }
        if ((++it & 0xFFu) == 0u) {
            if ((uint32_t)(hw_time_us() - t0) >= 5000u) { break; }
        }
    }
    s_edge_n = n; s_edge_lvl0 = lvl0;
    {
        char b[124];
        uint32_t p = 0;
        p = crsf_app_s(b, p, "EDGEF lvl0="); p = crsf_app_u(b, p, lvl0);
        p = crsf_app_s(b, p, " n="); p = crsf_app_u(b, p, n);
        b[p] = 0; emit_text(b);
        for (uint32_t i = 0; i < n; i += 12u) {
            p = 0;
            p = crsf_app_s(b, p, "EDGE ");
            p = crsf_app_u(b, p, i);
            b[p++] = ':';
            for (uint32_t k = i; k < i + 12u && k < n; k++) {
                b[p++] = ' ';
                p = crsf_app_u(b, p, s_edge_dt[k]);
            }
            b[p] = 0; emit_text(b);
        }
    }
}

static void crsf_monitor_poll(void)
{
    if (!s_crsf_on) { return; }
    crsf_hw_poll();
    while (s_crsf_tail != s_crsf_head) {
        uint8_t b = s_crsf_ring[s_crsf_tail];
        s_crsf_tail = (uint16_t)((s_crsf_tail + 1u) % CRSF_RING_LEN);
        crsf_feed_byte(b);
    }
    uint32_t now = hw_time_us();
    if ((int32_t)(now - s_crsf_last_report_us) >= 200000) {
        s_crsf_last_report_us = now;
        crsf_report();
    }
}

static void emit_info(void)
{
    info_t inf;
    memset(&inf, 0, sizeof inf);
    inf.ver_major = SNIFFER_VERSION_MAJOR;
    inf.ver_minor = SNIFFER_VERSION_MINOR;
    inf.n_ch = g_cfg.n_ch;
    inf.mode = g_cfg.mode;
    inf.whitening = g_cfg.whitening;
    inf.fmt = g_cfg.fmt;
    inf.crc_cfg = g_cfg.crc_cfg;
    inf.dwell_us_div100 = (uint8_t)(g_cfg.dwell_us / 100u);
    inf.address[0] = (uint8_t)(g_cfg.base0 & 0xFF);   /* on-air LSB first */
    for (int i = 0; i < 4; i++) {
        inf.address[1 + i] = (uint8_t)((g_cfg.base0 >> (8 * i)) & 0xFF);
    }
    for (uint8_t i = 0; i < g_cfg.n_ch; i++) {
        inf.ch[i] = g_cfg.ch[i];
    }
    uint32_t n = core_build_info(s_rec, &inf);
    emit(s_rec, n);
}

static void emit_stat(void)
{
    g_stat.t_us = hw_time_us();
    uint32_t n = core_build_stat(s_rec, &g_stat);
    emit(s_rec, n);
}

/* ------------------------------------------------------------------ */
/* radio sequencing                                                   */
/* ------------------------------------------------------------------ */
static void apply_config(void)
{
    hw_radio_apply(&g_cfg);
    hw_radio_set_freq(g_cfg.ch[g_ch_idx]);
    hw_radio_rx_start();
    hw_timer_arm(g_cfg.dwell_us);
}

static uint8_t g_sim_follow = 1u;   /* follow poll activity-set hopping: default ON */
static uint8_t g_follow_valid;
static uint8_t g_follow_ch[3];
static uint8_t g_follow_i;
static uint8_t g_follow_scan;
static uint32_t g_follow_last;
static uint32_t g_follow_tx;
static uint8_t  g_fcand[8];        /* candidate channel order for the next poll slot */
static uint8_t  g_fcand_n, g_fcand_i, g_follow_retry;
static uint32_t g_f_poll, g_f_miss, g_f_expire;
static uint32_t g_f_ci[9];         /* polls received on candidate index k (8 = no follow) */
static uint32_t g_f_gap[8], g_f_gap_last;
static uint32_t g_dbg_tx[16], g_dbg_txn[16];   /* per-hi: max/avg time from poll to follow re-arm (TX cost) */
/* diagnostic: on the FIRST recall rotation (c0 miss), did a CRC-error / address event occur in the window? */
static uint32_t g_dbg_crc0, g_dbg_adr0;
static uint32_t g_dbg_m1, g_dbg_m1_crc, g_dbg_m1_adr, g_dbg_m1_crcsum, g_dbg_m1_adrsum;
static uint32_t g_dbg_m1_ch[8], g_dbg_crc_ch[8], g_dbg_adr_ch[8];   /* per c0 channel (g_cfg.ch index) */
/* CRC-error packet capture: last 8 frames that failed CRC (to identify the "late CRC-bad" packet) */
static uint32_t g_cre_n, g_cre_lastt;
static uint32_t g_cre_rel[8];
static uint16_t g_cre_dt[8];
static uint8_t  g_cre_f[8], g_cre_c0[8], g_cre_len[8], g_cre_s1[8], g_cre_b[8][10], g_cre_w;
static uint16_t g_cre_txg[8];   /* round16: time since last TX end when the CRC-bad frame was seen */
static uint32_t g_poll_dump;     /* round16: dump first polls' payload for comparison with CRC-bad ones */
static uint8_t  g_rev_left;   /* remaining reverse hops after a hi=14 transition poll */
typedef struct { uint32_t t; uint16_t dt; uint8_t f, ci, hi, ixn, b6, b7, b8, b9, retry, pad; } sim_tr_t;
static sim_tr_t g_tr[512];
static uint32_t g_tr_n, g_tr_i, g_tr_lastt;
static uint8_t  g_sim_cur_t[3], g_sim_cur_ok;   /* tuple of latest poll (new tuple after hi=14) */
static uint8_t  g_sim_old_t[3], g_sim_old_ok;   /* tuple before latest hi=14 (used during countdown) */

static void follow_arm_next(uint32_t now)
{
    uint32_t el = now - g_follow_last;
    uint32_t k = el / 2500u + 1u;
    uint32_t tgt = g_follow_last + k * 2500u + 250u;
    if ((int32_t)(tgt - now) > 0) { hw_timer_arm(tgt - now); } else { hw_timer_arm(1u); }
}

/* Build the candidate channel order from a poll / extended-poll header.
 * hi = s5>>4: 8 = steady (successor), 11/14 also successor, 9/12 = back
 * into the tuple (12 unknown index), 13/10 = next channel is outside tuple. */
static void sim_follow_from(const uint8_t *pl, uint32_t hnow)
{
    uint8_t hi = (uint8_t)(pl[5] >> 4);
    uint8_t b6 = pl[6], b7 = pl[7], b8 = pl[8], b9 = pl[9];
    int ix = -1;
    uint8_t t[3];
    uint8_t k;
    if (b6 == b7) ix = 0; else if (b6 == b8) ix = 1; else if (b6 == b9) ix = 2;
    g_follow_ch[0] = b7; g_follow_ch[1] = b8; g_follow_ch[2] = b9;
    t[0] = b7; t[1] = b8; t[2] = b9;
    /* v6: at hi=14 the poll carries the NEW tuple, but the hop cycle keeps
     * following the OLD (pre-h14) tuple for the whole countdown hi 13..9
     * (e.g. new (72,70,4), old (72,70,74): 72,70,74,72,70,74,72(h8),70,4,...).
     * Only from hi=8 on does the new tuple's cycle apply. */
    if (hi == 14u) {
        if (g_sim_cur_ok) { memcpy(g_sim_old_t, g_sim_cur_t, 3u); g_sim_old_ok = 1u; }
    }
    memcpy(g_sim_cur_t, t, 3u); g_sim_cur_ok = 1u;
    g_fcand_n = 0u;
    {
        uint8_t pred;
        const uint8_t *ut = t;
        int ux = ix;
        if (hi >= 9u && hi <= 13u && g_sim_old_ok) {
            int j = -1;
            if (b6 == g_sim_old_t[0]) j = 0;
            else if (b6 == g_sim_old_t[1]) j = 1;
            else if (b6 == g_sim_old_t[2]) j = 2;
            if (j >= 0) { ut = g_sim_old_t; ux = j; }
        }
        if (ux >= 0 && hi >= 9u && hi <= 13u) {
            uint8_t s1 = ut[(ux + 1) % 3];
            uint8_t s2 = ut[(ux + 2) % 3];
            uint8_t x = ut[ux];
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
            g_fcand[g_fcand_n++] = x;
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
            g_fcand[g_fcand_n++] = x;
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
        } else if (ix >= 0) {
            /* v7: for hi=8/14 also use the successor-cycle order [succ, succ2, X].
             * In the v6 trace the only c0 misses were two "surprise" transitions;
             * afterwards the real next channels followed the current cycle, so
             * c1=succ2 (at +2.5ms after miss) / c2=X would catch much sooner than
             * rotating through g_cfg.ch order and waiting for the expiry scan. */
            uint8_t s1 = t[(ix + 1) % 3];
            uint8_t s2 = t[(ix + 2) % 3];
            uint8_t x = t[ix];
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
            g_fcand[g_fcand_n++] = x;
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
            g_fcand[g_fcand_n++] = x;
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
        } else if (ix < 0 && g_sim_old_ok &&
                   (b6 == g_sim_old_t[0] || b6 == g_sim_old_t[1] || b6 == g_sim_old_t[2])) {
            /* round31 (sdr-hop P1): SDR-on 跳 slot 让 hi 倒计时落后 hop cycle -> hi=8 时 b6 属于 old tuple
             * （b6 不在新 T）。旧 cycle 仍在走：用 old tuple 的 [s1,s2,x]，不用 g_cfg.ch 全信道兜底
             * （之前落 else → c0 后全错 → 8 次 timeout → expire → 7–17 slot 长黑障）。 */
            int j = (b6 == g_sim_old_t[0]) ? 0 : (b6 == g_sim_old_t[1]) ? 1 : 2;
            uint8_t s1 = g_sim_old_t[(j + 1) % 3];
            uint8_t s2 = g_sim_old_t[(j + 2) % 3];
            uint8_t x = g_sim_old_t[j];
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
            g_fcand[g_fcand_n++] = x;
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
            g_fcand[g_fcand_n++] = x;
            g_fcand[g_fcand_n++] = s1;
            g_fcand[g_fcand_n++] = s2;
        } else {
            pred = t[0];
            g_fcand[g_fcand_n++] = pred;
            for (k = 0u; k < g_cfg.n_ch && g_fcand_n < 8u; k++) {
                uint8_t c = g_cfg.ch[k];
                if (c == pred) { continue; }
                g_fcand[g_fcand_n++] = c;
            }
        }
    }
    g_fcand_i = 0u;
    g_follow_retry = 0u;
    g_follow_valid = 1u;
    g_follow_last = hnow;
    g_dbg_crc0 = hw_crc_errors();
    g_dbg_adr0 = hw_addr_events();
}

static void sim_trace_rec(const uint8_t *pl, uint32_t hnow, uint8_t kind)
{
    sim_tr_t *e = &g_tr[g_tr_i];
    uint8_t b6 = pl[6], b7 = pl[7], b8 = pl[8], b9 = pl[9];
    uint8_t ixn = 255u;
    if (b6 == b7) ixn = 1u; else if (b6 == b8) ixn = 2u; else if (b6 == b9) ixn = 3u;
    e->t = hnow;
    e->dt = (uint16_t)((hnow - g_tr_lastt) > 60000u ? 60000u : (hnow - g_tr_lastt));
    e->f = (uint8_t)hw_radio_reg(3);
    e->ci = g_follow_valid ? g_fcand_i : 255u;
    e->hi = (uint8_t)(pl[5] >> 4);
    e->ixn = ixn;
    e->b6 = b6; e->b7 = b7; e->b8 = b8; e->b9 = b9;
    e->retry = g_follow_retry;
    e->pad = kind;
    g_tr_lastt = hnow;
    g_tr_i++;
    if (g_tr_i >= 512u) { g_tr_i = 0u; }
    g_tr_n++;
}

static void do_hop(void)
{
    uint32_t now = hw_time_us();
    if (g_sim_follow && g_follow_valid && (int32_t)(now - g_follow_last) < 22000) {
        {
            /* v8: first-window dwell +1.2ms (2.75->3.95ms) before rotating to c1.
             * SIMCH showed most c0 misses (esp. channel 8) had NO crc/adr event
             * at the old 2.75ms sample; maybe the poll is simply late.  A longer
             * c0 window still leaves c1 covering the next 2.5ms slot (5.0ms). */
            int32_t el = (int32_t)(now - g_follow_last);
            int32_t thr = (g_follow_retry == 0u) ? 3350 : 2600;
            if (el < thr) {
                hw_timer_arm(1200u);
                if (hw_radio_disabled()) { hw_radio_rx_start(); }
                return;
            }
        }
        if (g_follow_retry < g_fcand_n) {
            if (g_follow_retry == 0u) {
                uint32_t dc = hw_crc_errors() - g_dbg_crc0;
                uint32_t da = hw_addr_events() - g_dbg_adr0;
                g_dbg_m1++;
                if (dc) { g_dbg_m1_crc++; g_dbg_m1_crcsum += dc; }
                if (da) { g_dbg_m1_adr++; g_dbg_m1_adrsum += da; }
                {
                    int ci0 = -1, q;
                    for (q = 0; q < (int)g_cfg.n_ch && q < 8; q++) {
                        if (g_cfg.ch[q] == g_fcand[0]) { ci0 = q; break; }
                    }
                    if (ci0 >= 0) {
                        g_dbg_m1_ch[ci0]++;
                        if (dc) g_dbg_crc_ch[ci0]++;
                        if (da) g_dbg_adr_ch[ci0]++;
                    }
                }
            }
            g_follow_retry++;
            g_fcand_i = (uint8_t)(g_fcand_i + 1u);
            if (g_fcand_i >= g_fcand_n) { g_fcand_i = 0u; }
            hw_radio_set_freq(g_fcand[g_fcand_i]);
            hw_radio_rx_start();
            follow_arm_next(now);
            g_f_miss++;
            return;
        }
        g_f_expire++;
    }
    if (g_sim_follow) { g_follow_valid = 0u; }
    if (g_lock_ch != 0xFF) {
        /* locked: stay on one channel, just re-arm */
        hw_timer_arm(g_cfg.dwell_us);
        if (hw_radio_disabled()) {
            hw_radio_rx_start();
        }
        return;
    }
    if (g_auto_lock && g_lock_until_us && (int32_t)(hw_time_us() - g_lock_until_us) < 0) {
        /* still inside the post-pairing lock window */
        hw_timer_arm(g_cfg.dwell_us);
        if (hw_radio_disabled()) {
            hw_radio_rx_start();
        }
        return;
    }
    g_ch_idx = (uint8_t)((g_ch_idx + 1u) % g_cfg.n_ch);
    g_stat.hops++;
    hw_radio_stop();
    hw_radio_set_freq(g_cfg.ch[g_ch_idx]);
    hw_timer_arm(g_cfg.dwell_us);
    hw_radio_rx_start();
    hw_led_set((uint8_t)((g_ch_idx & 1u) ? 4u : 0u));
}

/* ================================================================== */
/* 2026-12-18  standalone FPV3 RC simulation (all in firmware)        */
/*   GPIOTE edge IRQ -> software CRSF decode -> S13 ->                 */
/*   61B -> B -> 20B -> 10B polls -> ver1 replies (CCM, soft)          */
/* ================================================================== */
#include "crypto_sim.h"
static uint32_t g_ph_max[6];
static uint32_t g_ph_prev;

static uint8_t g_sim_sk[16] = {
    0xa5u, 0x9au, 0xd6u, 0x75u, 0x66u, 0xa9u, 0x15u, 0x5du,
    0x12u, 0xe4u, 0x53u, 0x3du, 0x40u, 0xccu, 0x0eu, 0xa8u
};
static uint8_t g_sim_base[4] = {0x3fu, 0xa3u, 0x7au, 0x37u};
static uint8_t g_rc_c2map;   /* persisted C2 top/mid/bottom map (last 0x2d set value) */

/* ---- GPIOTE: P0.02 (D0) both-edge events ------------------------- */
#define SIM_GPIO_PIN     2u
#define GPIOTE_BASE_ADDR 0x40006000u
#define GPIOTE_EV_IN0    REG32(GPIOTE_BASE_ADDR + 0x100u)
#define GPIOTE_INTENSET_ REG32(GPIOTE_BASE_ADDR + 0x304u)
#define GPIOTE_INTENCLR_ REG32(GPIOTE_BASE_ADDR + 0x308u)
#define GPIOTE_CONFIG0_  REG32(GPIOTE_BASE_ADDR + 0x510u)

#define SIM_EDGE_N    8192u
static volatile uint32_t g_se_t[SIM_EDGE_N];
static volatile uint8_t  g_se_lvl[SIM_EDGE_N];
static volatile uint16_t g_se_head, g_se_tail;
static volatile uint32_t g_se_drop;
static volatile uint32_t g_se_irq;

void GPIOTE_IRQHandler(void)
{
    if (GPIOTE_EV_IN0) {
        GPIOTE_EV_IN0 = 0;
        g_se_irq++;
        uint32_t t = hw_time_us();
        uint32_t lvl = (GPIO_IN >> SIM_GPIO_PIN) & 1u;
        uint16_t h = g_se_head;
        uint16_t nx = (uint16_t)((h + 1u) % SIM_EDGE_N);
        if (nx != g_se_tail) {
            g_se_t[h] = t; g_se_lvl[h] = (uint8_t)lvl; g_se_head = nx;
        } else {
            g_se_drop++;
        }
    }
}

/* ---- decoder state ------------------------------------------------ */
static uint8_t  g_dec_on;
static uint8_t  g_dec_anch;
static uint32_t g_dec_anchor;
static uint32_t g_dec_next_us;
static uint32_t g_dec_k;
static uint32_t g_dec_bit_ns = 2500u;   /* round12 P3: edge-decoder bit period (ns), default 2500 = 400k; 's<ns>' sweep */
static uint32_t g_dec_phase_ns = 1250u; /* round13: sample offset inside the bit (ns, default ns/2); 'n<ns>' sweep */
static uint8_t  g_dec_lvl;
static uint32_t g_dec_drop_seen;

static uint32_t g_bitwin;
static uint8_t  g_bitn;
static uint32_t g_sync_pat;
static uint8_t  g_fbuf[27];
static uint8_t  g_fidx, g_fbit, g_fbyte, g_inframe;

static uint32_t g_sim_frames, g_sim_badcrc;
static uint32_t g_last_txend_us, g_bad_ntx, g_bad_ftx, g_ok_ntx, g_ok_ftx, g_bad_dump;   /* round14 P3: bad-vs-TX correlation */
static uint16_t g_sim_ch[16];
static uint8_t  g_wheel_idx = 10u;  /* CRSF CH11 (user-confirmed) -> S13 channel_4 = 波轮 (bits44..54); 'i<idx>' to change */
static uint8_t  g_sim_s13[13];
static uint8_t  g_sim_s13_valid;
static uint32_t g_sim_s13_changes;

static uint8_t  g_sim_on;
static uint8_t  g_sim_silent;   /* 'I' toggle: listen-only (follow polls, never TX) — for capturing REAL RC */
static uint8_t  g_sim_stage;      /* 0 wait 61B; 1 have B send 20B; 2 session */
static uint8_t  g_sim_iv[8], g_sim_key[16], g_sim_seed[16];
static uint8_t  g_sim_b20[20];
static uint8_t  g_sim_ver1[21];
static uint8_t  g_sim_cnt;
static uint32_t g_sim_last_us;
static uint32_t g_sim_b20_next;
static uint32_t g_sim_61b_cnt, g_sim_poll_cnt, g_sim_ver1_tx, g_sim_ack_tx;

static void sim_report(void);
static void sim_gpiote_dump(void);
static uint8_t g_dbg_v, g_dbg_r;
static uint32_t g_sim_stage0_since;
static uint32_t g_sim_stage1_since;
static uint16_t g_sim_dly = 58u;
static uint8_t g_sim_dly_i;
static const uint16_t k_sim_dly[] = {5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u};   /* round29: default 5 (dly scan 2026-12-19 14:4x best ~0.782 vs 20 ~0.732) */
static const uint8_t k_sim_snd[30] = {
    0x55u, 0x1eu, 0x04u, 0x8au, 0x06u, 0x6eu, 0x26u, 0x00u, 0x80u, 0x00u,
    0x51u, 0x00u, 0x0eu, 0x00u, 0x37u, 0x5au, 0x56u, 0x58u, 0x4eu, 0x36u,
    0x37u, 0x30u, 0x30u, 0x33u, 0x36u, 0x5au, 0x56u, 0x37u, 0xd5u, 0x07u
};
static uint8_t g_sim_f58[58];
static uint32_t g_sim_snack_until;
static uint32_t g_sim_f58_tx;
static const uint8_t k_sim_du1a[19] = {0x55u,0x13u,0x04u,0x03u,0x06u,0x1cu,0xeau,0x01u,0x80u,0x06u,0x1au,0x00u,0x02u,0x00u,0x00u,0x00u,0x00u,0xb2u,0x40u};
static const uint8_t k_sim_rcinfo[63] = {
    0x55u, 0x3fu, 0x04u, 0x8fu, 0x2du, 0x1cu, 0x2bu, 0x00u, 0x80u, 0x00u, 0xffu, 0x4eu, 0x41u, 0x56u, 0x49u, 0x20u,
    0x72u, 0x63u, 0x31u, 0x37u, 0x31u, 0x20u, 0x32u, 0x30u, 0x32u, 0x34u, 0x30u, 0x38u, 0x33u, 0x30u, 0x7cu, 0x32u,
    0x32u, 0x30u, 0x39u, 0x30u, 0x35u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x61u, 0x29u,
};
static const uint8_t k_sim_hmsack[14] = {
    0x55u, 0x0eu, 0x04u, 0x66u, 0x06u, 0x1cu, 0x49u, 0x00u, 0x80u, 0x21u, 0x05u, 0x00u, 0xf5u, 0x65u,
};
static uint8_t g_sim_du1a[27];
static uint32_t g_sim_du1a_tx;
static const uint8_t k_sim_hb[13] = {0x01u,0x91u,0x00u,0x00u,0x00u,0x00u,0x00u,0x00u,0x00u,0x1cu,0xeeu,0x2au,0x00u};
static uint8_t g_sim_allver1 = 1u;   /* 1 = reply ver1 to every poll (raise recv/ratio) -- default ON */
static uint8_t g_sim_dbl;   /* W: send a second ver1 right after a plain ver1 reply */
static uint32_t g_sim_dbl_tx;
static uint8_t g_sim_jitter;   /* J: toggle s13 low-bit jitter each CRSF frame (does 'new stick data' raise recv?) */
static uint8_t g_sim_jit;
static uint8_t g_sim_dirty = 1u;
static uint8_t g_sim_dstage;
static uint8_t g_sim_hb_v1[21];
static uint8_t g_sim_hb_v1_ok;
static uint32_t g_sim_build_us;
static uint32_t g_sim_hb_next;
/* round32: heartbeat cadence randomization (real RC: intervals 1-53 s, median ~4 s, mean ~11-12 s; sim used fixed 11.0 s) */
static uint32_t g_sim_rng = 0x2545F491u;
static uint32_t sim_rng(void) { g_sim_rng = g_sim_rng * 1103515245u + 12345u; return (g_sim_rng >> 16); }
static uint32_t sim_hb_gap_us(void) {
    if ((sim_rng() % 100u) < 70u) { return 1000000u + (sim_rng() % 5000u) * 1000u; }   /* 1-6 s (70%) */
    return 10000000u + (sim_rng() % 43000u) * 1000u;                                   /* 10-53 s (30%) */
}
static uint32_t g_sim_hb_tx;
static uint8_t g_crsf_freeze;      /* 1 = decode CRSF but do not update S13 (experiment) */
static uint8_t g_crsf_src;         /* 1 = UARTE1 420000 (ELRS), 0 = GPIOTE edge 115200 inverted */
static uint32_t g_crsf_src_t0;
static uint32_t g_crsf_last_ok;

/* C1 selects UARTE1 CRSF; stop the edge queue first (420k edges would flood
 * the 8192-edge ring). C0 / 500 ms without frames returns to DJI S.Port. */
static void sim_edge_stop(void)
{
    g_dec_on = 0u;
    GPIOTE_INTENCLR_ = 1u;
    nvic_disable_irq(6u);
    GPIOTE_EV_IN0 = 0;
    g_se_tail = g_se_head;
    g_dec_anch = 0u; g_bitwin = 0u; g_bitn = 0u; g_inframe = 0u;
}

static void sim_edge_start(void)
{
    GPIO_PIN_CNF(2u) = GPIO_CNF_INPUT_PULLUP;
    GPIOTE_CONFIG0_ = 1u | (2u << 8) | (3u << 16);
    GPIOTE_EV_IN0 = 0;
    GPIOTE_INTENSET_ = 1u;
    nvic_enable_irq(6u);
    g_se_tail = g_se_head;
    g_dec_drop_seen = g_se_drop;
    g_dec_anch = 0u; g_bitwin = 0u; g_bitn = 0u; g_inframe = 0u;
    g_dec_on = 1u;
}

#define SIM_KEY_IDLE 0u
#define SIM_KEY_LONG 1u
#define SIM_KEY_SHORT 2u
#define SIM_BTN_LONG_MS 600u
#define SIM_BTN_DOUBLE_MS 350u
static uint8_t g_bphoto, g_bstop, g_bc1;
static uint8_t g_btn_photo_down, g_btn_photo_long; static uint32_t g_btn_photo_td;
static uint8_t g_btn_stop_down, g_btn_stop_long;   static uint32_t g_btn_stop_td;
static uint8_t g_btn_c1_down; static uint32_t g_btn_c1_td, g_btn_c1_tu;
static uint8_t g_c1_dbl;           /* 1 = this held press is the 2nd of a double-click (mode3 S11=0x0e) */

static uint8_t sim_crc8(const uint8_t *d, uint32_t n)
{
    uint8_t c = 0;
    while (n--) {
        c ^= *d++;
        for (int k = 0; k < 8; k++) {
            c = (uint8_t)((c & 0x80u) ? ((c << 1) ^ 0xD5u) : (c << 1));
        }
    }
    return c;
}

static uint32_t sim_crc32_mpeg2(const uint8_t *d, uint32_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= (uint32_t)(*d++) << 24;
        for (int k = 0; k < 8; k++) {
            crc = (crc & 0x80000000u) ? ((crc << 1) ^ 0x04C11DB7u) : (crc << 1);
        }
    }
    return crc;
}

static uint8_t sim_zone3(uint16_t v)
{
    return (v < 600u) ? 0u : (v > 1400u ? 2u : 1u);
}

/* 2026-12-27: runtime stick mode. 1 = mode3 (Avata2/wa520), 0 = mode4 (O3/O4 air unit).
 * serial cmd '3' / '4' toggles; default = mode3. */
static uint8_t g_sim_mode3 = 1u;
static uint8_t g_sim_auto = 1u;   /* 1 = auto stick mode from poll byte2 (default ON, '3'/'4' disables) */

static uint16_t sim_axis(uint16_t v)
{
    if (v < 172u) { v = 172u; }
    if (v > 1811u) { v = 1811u; }
    if (g_sim_mode3) {
        /* mode3: 364..1684, centre 1024 */
        return (uint16_t)(364u + ((uint32_t)(v - 172u) * 1320u + 819u) / 1639u);
    }
    /* mode4: 192..1792, centre 992 */
    return (uint16_t)(192u + ((uint32_t)(v - 172u) * 1600u + 819u) / 1639u);
}

/* 2026-12-30: 拨轮/channel_4 与 stick mode 无关 — 真 RC 两模式都是 0x16..0x40..0x69
 * (channel_4 364..1024..1684; REAL-RC-S13-MODE4 基线 S7=0x40, rc_bridge 的 dial 也恒定 0x16..0x69)。
 * 之前 mode4 也套 sim_axis 的 192..1792 → 中心发 0x3E/992 (47%)，与真机 0x40/1024 不符。 */
static uint16_t sim_axis_dial(uint16_t v)
{
    if (v < 172u) { v = 172u; }
    if (v > 1811u) { v = 1811u; }
    return (uint16_t)(364u + ((uint32_t)(v - 172u) * 1320u + 819u) / 1639u);
}

/* ================================================================== */
/* bind button: CRSF CH16 (index 15) > 1600 for >= 5 s -> pairing      */
/*   pairs: APP_PAIR config -> 13B -> 06 bursts -> 45B(A) ->           */
/*   slotkey=CMAC(A[0:8]x2, 01"GFSK KEY"00 A[8:12] 80) -> AES(sk,A[12:28]) */
/*   -> 07 -> type-02 13B -> adopt new rtc4(A[8:12]) & slotkey         */
/* ================================================================== */
static uint8_t  g_bind_on, g_bind_state;
static uint32_t g_bind_t0, g_bind_next06;
static uint32_t g_bind_cnt13, g_bind_cnt45, g_bind_cnt07, g_bind_ok;
static uint8_t  g_bind_hold, g_bind_latch;
static uint32_t g_bind_hold_t0;
static uint8_t  g_bind_rtc4[4];
static uint8_t  g_bind_sk[16];
static uint8_t  g_bind_chall[16];
static uint8_t  g_bind_req06[19];
static uint8_t  g_bind_req07[27];

static void sim_cmac_dbl(const uint8_t in[16], uint8_t out[16])
{
    uint8_t msb = (uint8_t)(in[0] & 0x80u);
    for (int i = 0; i < 15; i++) { out[i] = (uint8_t)((in[i] << 1) | (in[i + 1] >> 7)); }
    out[15] = (uint8_t)(in[15] << 1);
    if (msb) { out[15] ^= 0x87u; }
}

static void sim_cmac(const uint8_t key[16], const uint8_t *msg, uint32_t len, uint8_t out[16])
{
    aes128_ctx_t ctx;
    uint8_t z[16] = {0}, L[16], K1[16], K2[16], X[16], m[16];
    uint32_t n = (len + 15u) / 16u;

    aes128_set_key(&ctx, key);
    aes128_encrypt_block(&ctx, z, L);
    sim_cmac_dbl(L, K1);
    sim_cmac_dbl(K1, K2);

    (void)memset(X, 0, 16);
    for (uint32_t i = 0; i + 1u < n; i++) {
        for (int k = 0; k < 16; k++) { X[k] ^= msg[i * 16u + (uint32_t)k]; }
        aes128_encrypt_block(&ctx, X, X);
    }
    if (n > 0u && (len % 16u) == 0u) {
        (void)memcpy(m, msg + (n - 1u) * 16u, 16);
        for (int k = 0; k < 16; k++) { m[k] ^= K1[k]; }
    } else {
        uint32_t rem = len - ((n > 0u) ? (n - 1u) * 16u : 0u);
        (void)memset(m, 0, 16);
        if (rem) { (void)memcpy(m, msg + ((n > 0u) ? (n - 1u) * 16u : 0u), rem); }
        m[rem] = 0x80u;
        for (int k = 0; k < 16; k++) { m[k] ^= K2[k]; }
    }
    for (int k = 0; k < 16; k++) { X[k] ^= m[k]; }
    aes128_encrypt_block(&ctx, X, out);
}

static void sim_slotkey_from_A(const uint8_t A[32], uint8_t sk[16])
{
    uint8_t key[16], msg[15];
    (void)memcpy(key, A, 8);
    (void)memcpy(key + 8, A, 8);
    msg[0] = 0x01u;
    (void)memcpy(msg + 1, "GFSK KEY", 8);
    msg[9] = 0x00u;
    (void)memcpy(msg + 10, A + 8, 4);
    msg[14] = 0x80u;
    sim_cmac(key, msg, 15u, sk);
}

/* ---- pairing persistence: flash page 0xF0000 (free app page) ---- */
#define SIM_PAIR_ADDR   0x000F0000u
#define SIM_PAIR_MAGIC  0x31504D53u   /* "SMP1" */
#define NVMC_BASE_      0x4001E000u
#define NVMC_READY_     REG32(NVMC_BASE_ + 0x400u)
#define NVMC_CONFIG_    REG32(NVMC_BASE_ + 0x504u)
#define NVMC_ERASEPAGE_ REG32(NVMC_BASE_ + 0x508u)

static void sim_pair_save(void)
{
    uint32_t rec[7];
    rec[0] = SIM_PAIR_MAGIC;
    (void)memcpy((uint8_t *)rec + 4, g_sim_base, 4u);
    (void)memcpy((uint8_t *)rec + 8, g_sim_sk, 16u);
    rec[6] = sim_crc32_mpeg2((const uint8_t *)rec, 24u);
    NVMC_CONFIG_ = 2u;            /* erase */
    while (!NVMC_READY_) { }
    NVMC_ERASEPAGE_ = SIM_PAIR_ADDR;
    while (!NVMC_READY_) { }
    NVMC_CONFIG_ = 0u;
    NVMC_CONFIG_ = 1u;            /* write words */
    for (uint32_t i = 0; i < 7u; i++) {
        *(volatile uint32_t *)(uintptr_t)(SIM_PAIR_ADDR + 4u * i) = rec[i];
        while (!NVMC_READY_) { }
    }
    NVMC_CONFIG_ = 0u;
}

static void sim_pair_load(void)
{
#ifdef SIM_BUILD
    /* host has no flash mapping at SIM_PAIR_ADDR */
    return;
#else
    uint32_t rec[7];
    for (uint32_t i = 0; i < 7u; i++) {
        rec[i] = *(const volatile uint32_t *)(uintptr_t)(SIM_PAIR_ADDR + 4u * i);
    }
    if (rec[0] != SIM_PAIR_MAGIC) { return; }
    if (sim_crc32_mpeg2((const uint8_t *)rec, 24u) != rec[6]) { return; }
    (void)memcpy(g_sim_base, (const uint8_t *)rec + 4, 4u);
    (void)memcpy(g_sim_sk, (const uint8_t *)rec + 8, 16u);
#endif
}

/* ---- RC customized-btn (C2 map) persistence: flash page 0xF1000 ---- */
#define SIM_C2_ADDR     0x000F1000u
#define SIM_C2_MAGIC    0x31433253u   /* "S2C1" */

static void sim_c2_save(void)
{
    uint32_t rec[4];
    rec[0] = SIM_C2_MAGIC;
    rec[1] = (uint32_t)g_rc_c2map | 0x00000100u;
    rec[2] = sim_crc32_mpeg2((const uint8_t *)rec, 8u);
    rec[3] = 0u;
    NVMC_CONFIG_ = 2u;            /* erase */
    while (!NVMC_READY_) { }
    NVMC_ERASEPAGE_ = SIM_C2_ADDR;
    while (!NVMC_READY_) { }
    NVMC_CONFIG_ = 0u;
    NVMC_CONFIG_ = 1u;            /* write words */
    for (uint32_t i = 0; i < 4u; i++) {
        *(volatile uint32_t *)(uintptr_t)(SIM_C2_ADDR + 4u * i) = rec[i];
        while (!NVMC_READY_) { }
    }
    NVMC_CONFIG_ = 0u;
}

static void sim_c2_load(void)
{
#ifdef SIM_BUILD
    return;
#else
    uint32_t rec[4];
    for (uint32_t i = 0; i < 4u; i++) {
        rec[i] = *(const volatile uint32_t *)(uintptr_t)(SIM_C2_ADDR + 4u * i);
    }
    if (rec[0] != SIM_C2_MAGIC) { return; }
    if (sim_crc32_mpeg2((const uint8_t *)rec, 8u) != rec[2]) { return; }
    g_rc_c2map = (uint8_t)(rec[1] & 0xFFu);
#endif
}

static void sim_pair_report(void)
{
    char b[124]; uint32_t p = 0;
    uint32_t m = *(const volatile uint32_t *)(uintptr_t)SIM_PAIR_ADDR;
    p = crsf_app_s(b, p, "PAIR magic="); p = crsf_app_hex8(b, p, m);
    p = crsf_app_s(b, p, " base=");
    for (int i = 0; i < 4; i++) { b[p++] = "0123456789abcdef"[(g_sim_base[i] >> 4) & 0xF]; b[p++] = "0123456789abcdef"[g_sim_base[i] & 0xF]; }
    p = crsf_app_s(b, p, " sk=");
    for (int i = 0; i < 16; i++) { b[p++] = "0123456789abcdef"[(g_sim_sk[i] >> 4) & 0xF]; b[p++] = "0123456789abcdef"[g_sim_sk[i] & 0xF]; }
    b[p] = 0; emit_text(b);
}

static void sim_cfg_normal(void)
{
    uint32_t bv = ((uint32_t)g_sim_base[0] << 24) | ((uint32_t)g_sim_base[1] << 16) |
                  ((uint32_t)g_sim_base[2] << 8) | (uint32_t)g_sim_base[3];
    g_manual = true;
    g_cfg.base0 = bv; g_cfg.base1 = bv;
    g_cfg.prefix0 = DJI_PREFIX0; g_cfg.prefix1 = DJI_PREFIX1;
    g_cfg.rxaddresses = 0xFFu;
    g_cfg.mode = 1u; g_cfg.fmt = 1u; g_cfg.crc_cfg = 2u; g_cfg.whitening = 0x40u;
    g_lock_ch = 0xFFu;
    apply_config();
}

static void sim_cfg_pair(void)
{
    g_manual = true;
    g_cfg.base0 = 0xdadadadau; g_cfg.base1 = 0xdadadadau;
    g_cfg.prefix0 = 0x00000080u; g_cfg.prefix1 = 0u;
    g_cfg.rxaddresses = 0x01u;
    g_cfg.mode = 3u; g_cfg.fmt = 1u; g_cfg.crc_cfg = 2u; g_cfg.whitening = 0x40u;
    g_lock_ch = 0xFFu;
    apply_config();
}

static void sim_bind_send06(void)
{
    (void)memset(g_bind_req06, 0, sizeof g_bind_req06);
    g_bind_req06[4] = 2u; g_bind_req06[8] = 0xABu; g_bind_req06[9] = 0x01u; g_bind_req06[10] = 0x06u;
    hw_radio_tx(g_bind_req06, 19u, 0u);
}

static void sim_bind_send07(void)
{
    (void)memset(g_bind_req07, 0, sizeof g_bind_req07);
    g_bind_req07[4] = 2u; g_bind_req07[8] = 0xABu; g_bind_req07[9] = 0x01u; g_bind_req07[10] = 0x07u;
    (void)memcpy(g_bind_req07 + 11, g_bind_chall, 16u);
    hw_radio_tx(g_bind_req07, 27u, 0u);
}

static void sim_bind_start(uint32_t now)
{
    emit_text("SIMBIND trig");
    g_bind_on = 1u; g_bind_state = 0u;
    g_bind_t0 = now; g_bind_next06 = now + 20000u;
    g_bind_cnt13 = 0u; g_bind_cnt45 = 0u; g_bind_cnt07 = 0u; g_bind_ok = 0u;
    g_sim_stage = 0u;
    sim_cfg_pair();
}

static void sim_bind_done(void)
{
    g_bind_ok = 1u;
    (void)memcpy(g_sim_sk, g_bind_sk, 16u);
    (void)memcpy(g_sim_base, g_bind_rtc4, 4u);
    g_bind_on = 0u;
    g_sim_stage = 0u;
    g_sim_stage0_since = hw_time_us();
    g_sim_dirty = 1u;
    g_sim_hb_v1_ok = 0u;
    g_sim_du1a_tx = 0u;
    sim_cfg_normal();
    sim_pair_save();
    emit_text("SIMBIND ok");
}

static void sim_bind_check(uint32_t now)
{
    if (g_sim_ch[15] > 1600u) {
        if (!g_bind_hold) { g_bind_hold = 1u; g_bind_hold_t0 = now; }
        else if (!g_bind_latch && !g_bind_on && (uint32_t)(now - g_bind_hold_t0) >= 5000000u) {
            g_bind_latch = 1u;
            sim_bind_start(now);
        }
    } else {
        g_bind_hold = 0u; g_bind_latch = 0u;
    }
}

static void sim_bind_rx(const uint8_t *pl, const rx_info_t *ri)
{
    if (ri->plen == 13u) {
        g_bind_cnt13++;
        if (pl[12] == 2u && g_bind_state >= 2u) {
            sim_bind_done();
        }
    } else if (ri->plen == 45u) {
        const uint8_t *cand = pl + 13;
        uint32_t cc = sim_crc32_mpeg2(cand, 28u);
        uint32_t got = (uint32_t)cand[28] | ((uint32_t)cand[29] << 8) |
                       ((uint32_t)cand[30] << 16) | ((uint32_t)cand[31] << 24);
        g_bind_cnt45++;
        if (cc == got) {
            aes128_ctx_t kc;
            (void)memcpy(g_bind_rtc4, cand + 8, 4u);
            sim_slotkey_from_A(cand, g_bind_sk);
            aes128_set_key(&kc, g_bind_sk);
            aes128_encrypt_block(&kc, cand + 12, g_bind_chall);
            g_bind_state = 2u;
            sim_bind_send07();
            g_bind_cnt07++;
        }
    }
}

static void sim_bind_poll(uint32_t now)
{
    if (!g_bind_on) { return; }
    if (g_bind_state <= 2u && (int32_t)(now - g_bind_next06) >= 0) {
        sim_bind_send06();
        g_bind_next06 = now + 10000u;
    }
    if ((int32_t)(now - g_bind_t0) > 30000000u) {
        g_bind_on = 0u;
        g_sim_stage = 0u;
        g_sim_stage0_since = now;
        sim_cfg_normal();
        emit_text("SIMBIND timeout");
    }
}

/* ---- stick mode 3/4 encoding, channel order 2026-12-28 -------------------
   ch1..4 = Roll, Pitch, Throttle, Yaw
   ch5  mode -> S12 bits2-3
   ch6  C2   -> S10 bits7-6
   ch8  Shutter/Record (CRSF idx7)  S12 bit0 short / bit5 long  (both modes)   [12:2x split]
   ch9  pause / RTH    (CRSF idx8)  mode3: S12 bit4 short / bit7 long; mode4: S10 b1b0 toggle
   ch7  C1             (CRSF idx6)  mode3: S11 0x0d/0x0e; mode4: S10 b5b4 toggle
   ch10 Start/Stop     (CRSF idx9)  mode4: S10 b3b2 toggle (mode3: no S13 encoding in captures)
   mode3 (S9=0x0c, axes 364..1024..1684):
     S10 bits7-6 = C2: low 0x80 / mid 0x40 / high 0x00
     S12 = mode bits (low 0x00, mid 0x08, high 0x04) | pause short 0x10 / long 0x80
           | photo short 0x01 / long 0x20
     S11 = 0x0c idle | 0x0d single click | 0x0e double click (ch7 C1)
   mode4 (S9=0x12, axes 192..992..1792):
     S10 bits7-6 = C2: low 0x00 / mid 0x40 / high 0x80 (with low6 0x15 -> 0x15/0x55/0x95)
     S10 low6 = C1 b5b4 | Start/Stop b3b2 | pause b1b0   (2-bit: 01 idle <-> 10 toggled, rising edge)
     S11 = 0x00; S12 = mode bits (low 0x00, mid 0x04, high 0x08) | photo short 0x01 / long 0x20
     S7=0x40, S8=0x00.
   ---------------------------------------------------------------------- */
static uint8_t g_m4_c1, g_m4_start, g_m4_pause;
static uint8_t g_m4_prev_p, g_m4_prev_s, g_m4_prev_c;   /* prev ch9/ch10/ch7 level (rising-edge toggles) */
static void sim_m4_latches_reset(void)
{
    g_m4_c1 = 0u; g_m4_start = 0u; g_m4_pause = 0u;
    g_m4_prev_p = 0u; g_m4_prev_s = 0u; g_m4_prev_c = 0u;
}

static void sim_buttons_update(uint32_t now_ms)
{
    /* 2026-12-28 12:2x: split the two buttons that used to share ch8:
     *   ch8  (idx7) = Shutter/Record  -> S12 bit0 short / bit5 long  (both modes)
     *   ch9  (idx8) = pause / RTH
     *   ch7  (idx6) = C1
     *   ch10 (idx9) = Start/Stop      -> mode4 S10 b3b2 toggle only (mode3: unused) */
    uint8_t pl = (uint8_t)(g_sim_ch[7] > 1400u);
    uint8_t sl = (uint8_t)(g_sim_ch[8] > 1400u);
    uint8_t cl = (uint8_t)(g_sim_ch[6] > 1400u);

    g_bphoto = SIM_KEY_IDLE; g_bstop = SIM_KEY_IDLE; g_bc1 = 0u;

    if (pl && !g_btn_photo_down) { g_btn_photo_down = 1u; g_btn_photo_td = now_ms; g_btn_photo_long = 0u; }
    if (pl && g_btn_photo_down) {
        if (!g_btn_photo_long && (uint32_t)(now_ms - g_btn_photo_td) >= SIM_BTN_LONG_MS) {
            g_btn_photo_long = 1u; g_bphoto = SIM_KEY_LONG;
        }
    }
    if (!pl && g_btn_photo_down) {
        g_btn_photo_down = 0u;
        if (!g_btn_photo_long) { g_bphoto = SIM_KEY_SHORT; }
    }

    if (sl && !g_btn_stop_down) { g_btn_stop_down = 1u; g_btn_stop_td = now_ms; g_btn_stop_long = 0u; }
    if (sl && g_btn_stop_down) {
        if ((uint32_t)(now_ms - g_btn_stop_td) >= SIM_BTN_LONG_MS) {
            g_btn_stop_long = 1u; g_bstop = SIM_KEY_LONG;
        }
    }
    if (!sl && g_btn_stop_down) {
        g_btn_stop_down = 0u;
        if (!g_btn_stop_long) { g_bstop = SIM_KEY_SHORT; }
    }

    if (cl && !g_btn_c1_down) {
        g_btn_c1_down = 1u; g_btn_c1_td = now_ms;
        g_c1_dbl = (g_btn_c1_tu != 0u && (uint32_t)(now_ms - g_btn_c1_tu) <= SIM_BTN_DOUBLE_MS) ? 1u : 0u;
    }
    if (!cl && g_btn_c1_down) {
        uint32_t dur = (uint32_t)(now_ms - g_btn_c1_td);
        g_btn_c1_down = 0u;
        if (dur < SIM_BTN_LONG_MS) {
            if (g_btn_c1_tu != 0u && (uint32_t)(now_ms - g_btn_c1_tu) <= SIM_BTN_DOUBLE_MS) {
                g_bc1 = 2u; g_btn_c1_tu = 0u;
            } else {
                g_bc1 = 1u; g_btn_c1_tu = now_ms;
            }
        } else {
            g_btn_c1_tu = 0u;
        }
        g_c1_dbl = 0u;
    }
}

/* Real mode4 S10 low-6 states captured from the RC (REAL-RC-S13-MODE4):
 * idle 0x15, stop long 0x16, photo short 0x26, photo long 0x2a. */
static void sim_m4_buttons_update(uint32_t now_ms)
{
    /* 2026-12-28: mode4 only.  Toggle on the RISING edge of the channel (press moment):
     *   ch9 (idx8) pause/RTH  -> S10 b1b0
     *   ch10(idx9) Start/Stop -> S10 b3b2
     *   ch7 (idx6) C1         -> S10 b5b4
     * S10 low6 = three 2-bit fields (01 idle <-> 10 toggled); idle 0x15.
     * (was: toggled on g_bstop/g_bphoto SIM_KEY_SHORT — only after release; C1 not wired.) */
    uint8_t p = (uint8_t)(g_sim_ch[8] > 1400u);
    uint8_t s = (uint8_t)(g_sim_ch[9] > 1400u);
    uint8_t c = (uint8_t)(g_sim_ch[6] > 1400u);
    (void)now_ms;
    if (p && !g_m4_prev_p) { g_m4_pause ^= 1u; }
    if (s && !g_m4_prev_s) { g_m4_start ^= 1u; }
    if (c && !g_m4_prev_c) { g_m4_c1 ^= 1u; }
    g_m4_prev_p = p; g_m4_prev_s = s; g_m4_prev_c = c;
}

static void sim_update_s13(void)
{
    uint16_t st[4];
    uint64_t val;
    uint8_t s7, s10, s11, s12, u, lo;
    uint8_t ns[13];

    /* 2026-12-26 曾短暂 swap（slot2=idx3, slot3=idx2）；2026-12-27 用户要求两模式都改回原序（见下）。 */
    st[0] = sim_axis(g_sim_ch[0]);   /* CH1 Roll */
    st[1] = sim_axis(g_sim_ch[1]);   /* CH2 Pitch */
    /* 2026-12-27: user asked to switch BOTH modes back to the original channel order
     * (no mode-dependent swap): slot2 (throttle) = CRSF idx2 (CH3), slot3 (yaw) = CRSF idx3 (CH4). */
    st[2] = sim_axis(g_sim_ch[2]);   /* CH3 -> Throttle */
    st[3] = sim_axis(g_sim_ch[3]);   /* CH4 -> Yaw */
    val = (uint64_t)st[0] | ((uint64_t)st[1] << 11) | ((uint64_t)st[2] << 22) | ((uint64_t)st[3] << 33);
    /* mode4: 波轮 = S13 channel_4 (bits44..54, cross payload[6]hi-nibble + payload[7]); was left 1024 (never connected) */
    { uint16_t wv = sim_axis_dial(g_sim_ch[g_wheel_idx]);
      val |= (uint64_t)(wv & 0x7FFu) << 44;
      s7 = (uint8_t)((wv >> 4) & 0x7Fu); }

    /* 2026-12-27: dual stick-mode layout (g_sim_mode3). */
    u = (uint8_t)(2u - sim_zone3(g_sim_ch[5]));   /* ch6 = C2 (mode3 order) */
    if (g_sim_mode3) {
        sim_buttons_update(hw_time_us() / 1000u);
        /* mode3: ch6=C2 -> S10 bits7-6 (0x00/0x40/0x80); ch9=C1 -> S11 0x0c/0x0d;
         * ch5=mode -> S12 bits2-3 (mid=0x08->ch0=N, high=0x04->ch2=M, low=0x00->ch7=31);
         * ch7=pause -> S12 bit4(short)/bit7(long); ch8=photo -> S12 bit0(short)/bit5(long). */
        s10 = (uint8_t)(u << 6);
        { uint8_t c1b = 0u;
          if (g_btn_c1_down) { c1b = g_c1_dbl ? 0x02u : 0x01u; }        /* held: 0x0d single / 0x0e double */
          else if (g_bc1 != 0u) { c1b = (uint8_t)(g_bc1 & 0x03u); }   /* release pulse: 1 -> 0x0d, 2 -> 0x0e */
          s11 = (uint8_t)(0x0cu | c1b); }
        sim_bind_check(hw_time_us());
        {
          uint8_t z7 = sim_zone3(g_sim_ch[4]);
          uint8_t mv3 = (z7 == 1u) ? 2u : ((z7 == 2u) ? 1u : 0u);
          s12 = (uint8_t)((mv3 & 3u) << 2);
          if (g_bstop == SIM_KEY_SHORT) { s12 |= 0x10u; } else if (g_bstop == SIM_KEY_LONG) { s12 |= 0x80u; }
          if (g_bphoto == SIM_KEY_SHORT) { s12 |= 0x01u; } else if (g_bphoto == SIM_KEY_LONG) { s12 |= 0x20u; }
        }
    } else {
        /* mode4 (O3/O4 air unit): original layout. */
        uint8_t zc = sim_zone3(g_sim_ch[5]);   /* 2026-12-28: mode4 C2 = plain order: low 0x00 (0x15), mid 0x40 (0x55), high 0x80 (0x95) */
        sim_buttons_update(hw_time_us() / 1000u);   /* 2026-12-28: ch8 Shutter/Record -> S12 b0/b5 in mode4 too */
        sim_m4_buttons_update(hw_time_us() / 1000u);
        if (g_aux3pos) {
            /* '8' 3-档 AUX 实验: 三个 2-bit 字段按 sim_zone3 level 直编 (0/1/2 → 00/01/10)
             *   CH7  → b5b4 (C1 位),  CH10 → b3b2 (start 位),  CH9 → b1b0 (pause 位)
             *   中位 level1 → 0x15, 高位 level2 → 0x2a; 低位 level0 → 0x00/0x04/0x10 (第 3 档) */
            lo = (uint8_t)((sim_zone3(g_sim_ch[6]) << 4) |
                           (sim_zone3(g_sim_ch[9]) << 2) |
                            sim_zone3(g_sim_ch[8]));
        } else {
            lo = (uint8_t)((g_m4_c1 ? 0x20u : 0x10u) | (g_m4_start ? 0x08u : 0x04u) | (g_m4_pause ? 0x02u : 0x01u));
        }
        s10 = (uint8_t)((zc << 6) | lo);
        sim_bind_check(hw_time_us());
        if (g_s11_exp) {
            /* '7' 实验: CH12..15 (idx11..14) 的 3 档 level → S11 2-bit×4 (0/1/2 → 00/01/10) */
            s11 = (uint8_t)((sim_zone3(g_sim_ch[11]) & 3u) |
                            ((sim_zone3(g_sim_ch[12]) & 3u) << 2) |
                            ((sim_zone3(g_sim_ch[13]) & 3u) << 4) |
                            ((sim_zone3(g_sim_ch[14]) & 3u) << 6));
        } else {
            s11 = 0x00u;
        }
        { uint8_t z7 = sim_zone3(g_sim_ch[4]);   /* ch5 = mode 3-pos */
          /* 2026-12-28: mode4 (O3) uses the plain order: low 0x00, mid 0x04, high 0x08.
           * The mode3 mid<->high swap must NOT be applied here (O3 read mid as 2000 before). */
          s12 = (uint8_t)((z7 & 3u) << 2);
          /* 2026-12-28: mode4 S12 bit0/bit5 = 拍摄/录像 (full5 83.90->0x05, 87.86->0x24) */
          if (g_bphoto == SIM_KEY_SHORT) { s12 |= 0x01u; } else if (g_bphoto == SIM_KEY_LONG) { s12 |= 0x20u; } }
    }

    ns[0] = 0u;
    for (int i = 0; i < 6; i++) { ns[1 + i] = (uint8_t)((val >> (8 * i)) & 0xFFu); }
    ns[7] = (uint8_t)(s7 | ((g_extra_bits >> 16) & 0x80u));   /* bit 23 (byte 2 bit 7) -> S7.7 */
    ns[8] = (uint8_t)((g_extra_bits >> 8) & 0xFFu);
    ns[9] = (uint8_t)((g_sim_mode3 ? 0x0cu : 0x12u) | ((g_extra_bits >> 24) & 0xFFu));
    ns[10] = s10; ns[11] = s11;
    ns[12] = (uint8_t)(s12 | (g_extra_bits & 0xFFu));
    if (g_sim_jitter) { g_sim_jit++; ns[1] = (uint8_t)(ns[1] ^ (g_sim_jit & 1u)); }

    if (!g_sim_s13_valid || memcmp(ns, g_sim_s13, 13u) != 0u) {
        memcpy(g_sim_s13, ns, 13u);
        g_sim_s13_valid = 1u;
        g_sim_s13_changes++;
        g_sim_dirty = 1u; g_sim_dstage = 0u;
        {
            char b[124];
            uint32_t p = 0;
            p = crsf_app_s(b, p, "SIM5 ");
            for (int i = 0; i < 13; i++) {
                b[p++] = "0123456789abcdef"[(g_sim_s13[i] >> 4) & 0xFu];
                b[p++] = "0123456789abcdef"[g_sim_s13[i] & 0xFu];
            }
            b[p] = 0;
            emit_text(b);
        }
    }
}

static void sim_frame_done(void)
{
    uint32_t i, acc = 0, nb = 0, idx = 3;
    uint32_t tnow = hw_time_us();
    uint8_t near = ((uint32_t)(tnow - g_last_txend_us) < 1500u) ? 1u : 0u;

    if (sim_crc8(g_fbuf + 2, 24u) != g_fbuf[26]) {
        g_sim_badcrc++;
        if (near) { g_bad_ntx++; } else { g_bad_ftx++; }
        if (g_bad_dump < 8u) {
            char db[124]; uint32_t dq = 0; uint8_t dk;
            g_bad_dump++;
            dq = crsf_app_s(db, dq, "BADC ");
            for (dk = 0; dk < 27u && dq < 110u; dk++) { db[dq++] = "0123456789abcdef"[(g_fbuf[dk] >> 4) & 0xF]; db[dq++] = "0123456789abcdef"[g_fbuf[dk] & 0xF]; }
            db[dq] = 0; emit_text(db);
        }
        return;
    }
    for (i = 0; i < 16u; i++) {
        while (nb < 11u) { acc |= (uint32_t)g_fbuf[idx++] << nb; nb += 8u; }
        g_sim_ch[i] = (uint16_t)(acc & 0x7FFu);
        acc >>= 11; nb -= 11u;
    }
    g_sim_frames++;
    g_crsf_last_ok_us = hw_time_us();   /* 2026-12-30: failsafe 计时锚点 (edge 源) */
    if (near) { g_ok_ntx++; } else { g_ok_ftx++; }
    if (!g_crsf_freeze) { sim_update_s13(); }
}

static void sim_feed_bit(uint8_t bit)
{
    bit &= 1u;
    if (!g_inframe) {
        g_bitwin = (g_bitwin << 1) | bit;
        if (g_bitn < 31u) { g_bitn++; }
        if (g_bitn >= 30u && (g_bitwin & 0x3FFFFFFFu) == g_sync_pat) {
            g_inframe = 1u;
            g_fbuf[0] = 0xEEu; g_fbuf[1] = 0x19u; g_fbuf[2] = 0x16u;
            g_fidx = 3u; g_fbit = 0u; g_bitwin = 0u; g_bitn = 0u;
        }
        return;
    }
    if (g_fbit == 0u) {
        if (bit != 0u) { g_inframe = 0u; g_bitwin = 0u; g_bitn = 0u; return; }
        g_fbyte = 0u; g_fbit = 1u; return;
    }
    if (g_fbit <= 8u) {
        if (bit) { g_fbyte = (uint8_t)(g_fbyte | (1u << (g_fbit - 1u))); }
        g_fbit++;
        return;
    }
    /* bit 9 = stop */
    if (bit != 1u) { g_inframe = 0u; return; }
    if (g_fidx < 27u) { g_fbuf[g_fidx] = g_fbyte; }
    g_fidx++;
    g_fbit = 0u;
    if (g_fidx >= 27u) {
        g_inframe = 0u;
        sim_frame_done();
    }
}

static void sim_decode_poll(void)
{
    uint32_t now;

    if (!g_dec_on) { return; }
    if (g_se_drop != g_dec_drop_seen) {
        g_dec_drop_seen = g_se_drop;
        g_se_tail = g_se_head;      /* discard the stale queue: re-anchor on a fresh edge */
        g_dec_anch = 0u; g_bitwin = 0u; g_bitn = 0u; g_inframe = 0u;
    }
    if (!g_dec_anch) {
        if (g_se_tail != g_se_head) {
            uint16_t i = g_se_tail;
            g_dec_anchor = g_se_t[i];
            g_dec_lvl = (uint8_t)(1u - g_se_lvl[i]);
            g_se_tail = (uint16_t)((i + 1u) % SIM_EDGE_N);
            g_dec_anch = 1u;
            g_dec_k = 0u;
            g_dec_next_us = g_dec_anchor + 4u;
        }
        return;
    }
    now = hw_time_us();
    if ((int32_t)(now - g_dec_next_us) > 40000) {
        /* far behind: drop backlog, re-anchor on a fresh edge (avoid runaway catch-up) */
        g_se_tail = g_se_head;
        g_dec_anch = 0u; g_bitwin = 0u; g_bitn = 0u; g_inframe = 0u;
        return;
    }
    if (g_se_tail == g_se_head && (int32_t)(now - g_dec_next_us) > 2000) {
        /* line went idle (signal lost): stop timer-driven free-run, wait for next edge */
        g_dec_anch = 0u; g_bitwin = 0u; g_bitn = 0u; g_inframe = 0u;
        return;
    }
    { uint32_t wguard = 0u;
    while ((int32_t)(now - g_dec_next_us) >= 0) {
        while (g_se_tail != g_se_head) {
            uint32_t et = g_se_t[g_se_tail];
            if ((int32_t)(et - g_dec_next_us) > 0) { break; }
            g_dec_lvl = g_se_lvl[g_se_tail];
            g_se_tail = (uint16_t)((g_se_tail + 1u) % SIM_EDGE_N);
        }
        sim_feed_bit((uint8_t)(1u - g_dec_lvl));   /* t = flip(s): std UART polarity */
        g_dec_k++;
        if (g_dec_k > 300000u) { g_dec_anch = 0u; g_bitwin = 0u; g_bitn = 0u; g_inframe = 0u; return; }
        g_dec_next_us = g_dec_anchor + (g_dec_k * g_dec_bit_ns + g_dec_phase_ns) / 1000u;
        if (++wguard >= 384u) { break; }
    }
    }
}

static void sim_ver1_build(const uint8_t *s13s, uint8_t out[21])
{
    uint8_t ct[13], tag[4];
    sim_ccm_encrypt(g_sim_key, g_sim_iv, s13s, 13u, ct, tag);
    out[0] = 0x28u; out[1] = 0x00u; out[2] = 0x10u; out[3] = 0x11u;
    (void)memcpy(out + 4, ct, 13u);
    (void)memcpy(out + 17, tag, 4u);
}

static void sim_build_f58(void)
{
    uint8_t ct[30], tag[4];
    sim_ccm_encrypt(g_sim_key, g_sim_iv, k_sim_snd, 30u, ct, tag);
    (void)memcpy(g_sim_f58, g_sim_ver1, 21u);
    g_sim_f58[21] = 0x80u; g_sim_f58[22] = 0x20u; g_sim_f58[23] = 0x22u;
    (void)memcpy(g_sim_f58 + 24, ct, 30u);
    (void)memcpy(g_sim_f58 + 54, tag, 4u);
    {
        if (g_dbg_v < 1u) {
            char vb[124]; uint32_t q = 0;
            g_dbg_v++;
            q = crsf_app_s(vb, q, "SIMV ");
            for (int i = 0; i < 21; i++) { vb[q++] = "0123456789abcdef"[(g_sim_ver1[i] >> 4) & 0xF]; vb[q++] = "0123456789abcdef"[g_sim_ver1[i] & 0xF]; }
            vb[q] = 0; emit_text(vb);
        }
    }
}

static void sim_build_du1a(void)
{
    uint8_t ct[19], tag[4];
    sim_ccm_encrypt(g_sim_key, g_sim_iv, k_sim_du1a, 19u, ct, tag);
    g_sim_du1a[0] = 0x4eu;
    g_sim_du1a[1] = 0x80u; g_sim_du1a[2] = 0x20u; g_sim_du1a[3] = 0x17u;
    (void)memcpy(g_sim_du1a + 4, ct, 19u);
    (void)memcpy(g_sim_du1a + 23, tag, 4u);
}


/* ================= periodic 0x2106 heartbeat (real-RC capture) ======== */
static const uint16_t k_crc16_3692[256] = {
    0x0000u, 0x1189u, 0x2312u, 0x329bu, 0x4624u, 0x57adu, 0x6536u, 0x74bfu, 0x8c48u, 0x9dc1u, 0xaf5au, 0xbed3u, 0xca6cu, 0xdbe5u, 0xe97eu, 0xf8f7u, 0x1081u, 0x0108u,
    0x3393u, 0x221au, 0x56a5u, 0x472cu, 0x75b7u, 0x643eu, 0x9cc9u, 0x8d40u, 0xbfdbu, 0xae52u, 0xdaedu, 0xcb64u, 0xf9ffu, 0xe876u, 0x2102u, 0x308bu, 0x0210u, 0x1399u,
    0x6726u, 0x76afu, 0x4434u, 0x55bdu, 0xad4au, 0xbcc3u, 0x8e58u, 0x9fd1u, 0xeb6eu, 0xfae7u, 0xc87cu, 0xd9f5u, 0x3183u, 0x200au, 0x1291u, 0x0318u, 0x77a7u, 0x662eu,
    0x54b5u, 0x453cu, 0xbdcbu, 0xac42u, 0x9ed9u, 0x8f50u, 0xfbefu, 0xea66u, 0xd8fdu, 0xc974u, 0x4204u, 0x538du, 0x6116u, 0x709fu, 0x0420u, 0x15a9u, 0x2732u, 0x36bbu,
    0xce4cu, 0xdfc5u, 0xed5eu, 0xfcd7u, 0x8868u, 0x99e1u, 0xab7au, 0xbaf3u, 0x5285u, 0x430cu, 0x7197u, 0x601eu, 0x14a1u, 0x0528u, 0x37b3u, 0x263au, 0xdecdu, 0xcf44u,
    0xfddfu, 0xec56u, 0x98e9u, 0x8960u, 0xbbfbu, 0xaa72u, 0x6306u, 0x728fu, 0x4014u, 0x519du, 0x2522u, 0x34abu, 0x0630u, 0x17b9u, 0xef4eu, 0xfec7u, 0xcc5cu, 0xddd5u,
    0xa96au, 0xb8e3u, 0x8a78u, 0x9bf1u, 0x7387u, 0x620eu, 0x5095u, 0x411cu, 0x35a3u, 0x242au, 0x16b1u, 0x0738u, 0xffcfu, 0xee46u, 0xdcddu, 0xcd54u, 0xb9ebu, 0xa862u,
    0x9af9u, 0x8b70u, 0x8408u, 0x9581u, 0xa71au, 0xb693u, 0xc22cu, 0xd3a5u, 0xe13eu, 0xf0b7u, 0x0840u, 0x19c9u, 0x2b52u, 0x3adbu, 0x4e64u, 0x5fedu, 0x6d76u, 0x7cffu,
    0x9489u, 0x8500u, 0xb79bu, 0xa612u, 0xd2adu, 0xc324u, 0xf1bfu, 0xe036u, 0x18c1u, 0x0948u, 0x3bd3u, 0x2a5au, 0x5ee5u, 0x4f6cu, 0x7df7u, 0x6c7eu, 0xa50au, 0xb483u,
    0x8618u, 0x9791u, 0xe32eu, 0xf2a7u, 0xc03cu, 0xd1b5u, 0x2942u, 0x38cbu, 0x0a50u, 0x1bd9u, 0x6f66u, 0x7eefu, 0x4c74u, 0x5dfdu, 0xb58bu, 0xa402u, 0x9699u, 0x8710u,
    0xf3afu, 0xe226u, 0xd0bdu, 0xc134u, 0x39c3u, 0x284au, 0x1ad1u, 0x0b58u, 0x7fe7u, 0x6e6eu, 0x5cf5u, 0x4d7cu, 0xc60cu, 0xd785u, 0xe51eu, 0xf497u, 0x8028u, 0x91a1u,
    0xa33au, 0xb2b3u, 0x4a44u, 0x5bcdu, 0x6956u, 0x78dfu, 0x0c60u, 0x1de9u, 0x2f72u, 0x3efbu, 0xd68du, 0xc704u, 0xf59fu, 0xe416u, 0x90a9u, 0x8120u, 0xb3bbu, 0xa232u,
    0x5ac5u, 0x4b4cu, 0x79d7u, 0x685eu, 0x1ce1u, 0x0d68u, 0x3ff3u, 0x2e7au, 0xe70eu, 0xf687u, 0xc41cu, 0xd595u, 0xa12au, 0xb0a3u, 0x8238u, 0x93b1u, 0x6b46u, 0x7acfu,
    0x4854u, 0x59ddu, 0x2d62u, 0x3cebu, 0x0e70u, 0x1ff9u, 0xf78fu, 0xe606u, 0xd49du, 0xc514u, 0xb1abu, 0xa022u, 0x92b9u, 0x8330u, 0x7bc7u, 0x6a4eu, 0x58d5u, 0x495cu,
    0x3de3u, 0x2c6au, 0x1ef1u, 0x0f78u,
};
static const uint8_t k_crc8_77[256] = {
    0x00u, 0x5eu, 0xbcu, 0xe2u, 0x61u, 0x3fu, 0xddu, 0x83u, 0xc2u, 0x9cu, 0x7eu, 0x20u, 0xa3u, 0xfdu, 0x1fu, 0x41u, 0x9du, 0xc3u,
    0x21u, 0x7fu, 0xfcu, 0xa2u, 0x40u, 0x1eu, 0x5fu, 0x01u, 0xe3u, 0xbdu, 0x3eu, 0x60u, 0x82u, 0xdcu, 0x23u, 0x7du, 0x9fu, 0xc1u,
    0x42u, 0x1cu, 0xfeu, 0xa0u, 0xe1u, 0xbfu, 0x5du, 0x03u, 0x80u, 0xdeu, 0x3cu, 0x62u, 0xbeu, 0xe0u, 0x02u, 0x5cu, 0xdfu, 0x81u,
    0x63u, 0x3du, 0x7cu, 0x22u, 0xc0u, 0x9eu, 0x1du, 0x43u, 0xa1u, 0xffu, 0x46u, 0x18u, 0xfau, 0xa4u, 0x27u, 0x79u, 0x9bu, 0xc5u,
    0x84u, 0xdau, 0x38u, 0x66u, 0xe5u, 0xbbu, 0x59u, 0x07u, 0xdbu, 0x85u, 0x67u, 0x39u, 0xbau, 0xe4u, 0x06u, 0x58u, 0x19u, 0x47u,
    0xa5u, 0xfbu, 0x78u, 0x26u, 0xc4u, 0x9au, 0x65u, 0x3bu, 0xd9u, 0x87u, 0x04u, 0x5au, 0xb8u, 0xe6u, 0xa7u, 0xf9u, 0x1bu, 0x45u,
    0xc6u, 0x98u, 0x7au, 0x24u, 0xf8u, 0xa6u, 0x44u, 0x1au, 0x99u, 0xc7u, 0x25u, 0x7bu, 0x3au, 0x64u, 0x86u, 0xd8u, 0x5bu, 0x05u,
    0xe7u, 0xb9u, 0x8cu, 0xd2u, 0x30u, 0x6eu, 0xedu, 0xb3u, 0x51u, 0x0fu, 0x4eu, 0x10u, 0xf2u, 0xacu, 0x2fu, 0x71u, 0x93u, 0xcdu,
    0x11u, 0x4fu, 0xadu, 0xf3u, 0x70u, 0x2eu, 0xccu, 0x92u, 0xd3u, 0x8du, 0x6fu, 0x31u, 0xb2u, 0xecu, 0x0eu, 0x50u, 0xafu, 0xf1u,
    0x13u, 0x4du, 0xceu, 0x90u, 0x72u, 0x2cu, 0x6du, 0x33u, 0xd1u, 0x8fu, 0x0cu, 0x52u, 0xb0u, 0xeeu, 0x32u, 0x6cu, 0x8eu, 0xd0u,
    0x53u, 0x0du, 0xefu, 0xb1u, 0xf0u, 0xaeu, 0x4cu, 0x12u, 0x91u, 0xcfu, 0x2du, 0x73u, 0xcau, 0x94u, 0x76u, 0x28u, 0xabu, 0xf5u,
    0x17u, 0x49u, 0x08u, 0x56u, 0xb4u, 0xeau, 0x69u, 0x37u, 0xd5u, 0x8bu, 0x57u, 0x09u, 0xebu, 0xb5u, 0x36u, 0x68u, 0x8au, 0xd4u,
    0x95u, 0xcbu, 0x29u, 0x77u, 0xf4u, 0xaau, 0x48u, 0x16u, 0xe9u, 0xb7u, 0x55u, 0x0bu, 0x88u, 0xd6u, 0x34u, 0x6au, 0x2bu, 0x75u,
    0x97u, 0xc9u, 0x4au, 0x14u, 0xf6u, 0xa8u, 0x74u, 0x2au, 0xc8u, 0x96u, 0x15u, 0x4bu, 0xa9u, 0xf7u, 0xb6u, 0xe8u, 0x0au, 0x54u,
    0xd7u, 0x89u, 0x6bu, 0x35u,
};
static uint8_t  g_sim_2106[44];
static uint16_t g_sim_2106_seq;
static uint32_t g_sim_2106_next, g_sim_2106_t0;
static uint8_t  g_sim_2106_send;
static uint32_t g_sim_2106_tx;

static uint16_t sim_crc16_3692(const uint8_t *d, uint32_t n)
{
    uint16_t r = 0x3692u;
    for (uint32_t i = 0; i < n; i++) { r = (uint16_t)(k_crc16_3692[(uint8_t)(r ^ d[i])] ^ (r >> 8)); }
    return r;
}

static uint8_t sim_crc8_77(const uint8_t *d, uint32_t n)
{
    uint8_t r = 0x77u;
    for (uint32_t i = 0; i < n; i++) { r = k_crc8_77[r ^ d[i]]; }
    return r;
}

static void sim_build_2106(uint32_t now)
{
    uint8_t d[16], ct[16], tag[4];
    uint16_t c;
    d[0] = 0x55u; d[1] = 0x10u; d[2] = 0x04u; d[3] = 0x56u;
    d[4] = 0x06u; d[5] = 0x02u;
    d[6] = (uint8_t)(g_sim_2106_seq & 0xFFu); d[7] = (uint8_t)(g_sim_2106_seq >> 8);
    d[8] = 0x00u; d[9] = 0x21u; d[10] = 0x06u;
    d[11] = 0x01u;
    d[12] = (uint8_t)(0x8eu + (uint8_t)((now - g_sim_2106_t0) / 1000000u));
    d[13] = 0x80u;
    d[3] = sim_crc8_77(d, 3u);
    c = sim_crc16_3692(d, 14u);
    d[14] = (uint8_t)(c & 0xFFu); d[15] = (uint8_t)(c >> 8);
    sim_ccm_encrypt(g_sim_key, g_sim_iv, d, 16u, ct, tag);
    (void)memcpy(g_sim_2106, g_sim_ver1, 21u);
    g_sim_2106[21] = 0x80u; g_sim_2106[22] = 0x20u; g_sim_2106[23] = 0x14u;
    (void)memcpy(g_sim_2106 + 24, ct, 16u);
    (void)memcpy(g_sim_2106 + 40, tag, 4u);
}

/* ===== 9-slot 1 Hz periodic DUML scheduler (real-RC capture spec) ===== */
#define SIM_DM_TICK_US 995827u
static const uint8_t k_dm_order[5] = {0u, 1u, 4u, 5u, 7u};
static const uint8_t k_dm_p82[64] = {
    0x72u, 0x63u, 0x31u, 0x37u, 0x31u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x06u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
};
static const uint8_t k_dm_p81[64] = {
    0x72u, 0x63u, 0x31u, 0x37u, 0x31u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x1cu, 0x05u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x06u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
};
static const uint8_t k_dm_p1e[6] = {0xd2u,0x07u,0x00u,0x00u,0x4du,0x00u};   /* round30: raw2/3 real value (was paircap old 88 08..54 00) */
static uint8_t  g_dm_block[112];
static uint16_t g_dm_block_len;
static uint8_t  g_dm_ready;
static uint32_t g_dm_t0;
static uint32_t g_dm_tick;
/* round32: per-session random seq base (multiple of 9) instead of replaying paircap's 5934 */
static uint16_t g_dm_base = 5934u;
static uint8_t  g_dm_hb0 = 0x8eu;
static uint8_t  g_dm_i;
static uint32_t g_dm_tx;
static uint32_t g_sim_oth_cnt;
static uint8_t  g_sim_oth_n;
static uint8_t  g_sim_oth_len[12];
static uint8_t  g_sim_oth_buf[12][48];
static uint8_t  g_qrep_blk[96];
static uint16_t g_qrep_blklen;
static uint8_t  g_qrep_kind;   /* 1 = du1a 27B (1B base), 2 = snd 58B (ver1 base) */
static uint32_t g_qrep_tx;
static uint8_t  g_qrep_rep;   /* extra repeats of the same qrep block (ack redundancy for 0x60003) */
static uint32_t g_qrep_due_us; /* round9: time-spread ack repeats - next send due time (hw_time_us) */
static const uint32_t k_ack_gap_us[3] = { 20000u, 45000u, 90000u };   /* after 1st: +20ms, +45ms, +90ms */

/* round30 (ack-fail subagent P0): dedicated repeat slot for 0x60003 ack.
 * Never overwritten by generic qrep (q01/q4f bursts); 12 copies spread over ~760ms
 * (t0, +20,+45,+75,+110,+155,+210,+280,+370,+480,+610,+760 ms). */
static uint8_t  g_aq_blk[32];
static uint16_t g_aq_blklen;
static uint8_t  g_aq_left;
static uint32_t g_aq_due_us;
static uint8_t  g_aq_on;
static uint32_t g_aq_tx;
static uint16_t g_aq_seq;   /* round32: seq of the ack currently being repeated */
static uint32_t g_qrep_ovw;   /* diagnostic: non-10B frame arrived while a qrep was pending */
static const uint32_t k_aq_gap_us[11] = {
    20000u, 25000u, 30000u, 35000u, 45000u, 55000u, 70000u, 90000u, 110000u, 130000u, 150000u };
static uint32_t g_q03_n;      /* # of 0x60003 queries received (calibration ack requests) */
static uint32_t g_q4f_n, g_q67_n;
static uint32_t g_q350_n, g_qb1_n;   /* NEW 2026-12-26: Avata2 SDR-up queries 0x0300/0x50, 0x0600/0xb1 (trial echo replies) */   /* replied 0x00/0x4f (tarfile version) and 0x19/0x67 (extend push) */
static uint32_t g_q01_n, g_q2e_n, g_q2d_n;   /* 0x2d = RC Self Defined Key Func SET */   /* replied 0x00/0x01 (get_version) and 0x06/0x2e (customized btn func) */
static uint16_t g_q4f_k;            /* candidate payload offset of the version field in the last 0x4f reply */
/* ---- RC calibration: 0x0605 RC parameter push stream (real RC sends 38B DUML v1 every 60ms) ---- */
static uint8_t  g_cali_on;
static uint32_t g_cali_until;
static uint32_t g_cali_next;
static uint32_t g_cali_period_us = 30000u;   /* user 12:14: keep o30 -> default 30ms (33Hz); was 60ms. 'o<ms>' runtime override */
static uint32_t g_cali_t0;
static uint8_t  g_cali_done;
static uint16_t g_cali_seq = 0x55E6u;   /* real RC calib 0x0605 seq ran 21990..23072; start high (was 0) */
static uint32_t g_cali_n;
static uint8_t  g_cali_blk[64];
static uint16_t g_cali_blklen;
#define SIM_CALI_0605_STREAM 1u   /* re-enable: 0 disabled the whole stage>=2 ack/flip + 0x0605 attach (E1-B/E1-A attempts after it were bogus) */
/* H-B'/H-C telemetry: hw_radio_tx result for reply frames / 605-attached frames */
static uint32_t g_tx_all, g_tx_failall, g_tx_att, g_tx_failatt, g_tx_dt;
static uint16_t g_tx_lastlen, g_tx_lasts1;
static uint32_t g_lat_att_last, g_lat_att_max, g_lat_norm_last, g_lat_norm_max;
static uint32_t g_lat_slow;      /* count of replies with lat > 150 us (jitter indicator) */
static uint8_t  g_cali_ready;   /* 605 block pre-built in sim_poll (like DM) so reply path is just a memcpy */
static uint8_t  g_cali_force;   /* serial '5': finish calibration now (ack 3 on next 0x60003) */
#define CALI_ACK3_US 19000000u  /* real RC: stage2 first ack=2 23:26:47.721 -> ack=3 23:27:06.713 = 18.99 s; '5' finishes early */

static void sim_dm_build_one(uint32_t tick, uint8_t slot)
{
    uint8_t pt[80], ct[80], tag[4];
    uint16_t n = 0u, c = 0u;
    uint16_t seq = (uint16_t)(g_dm_base + 9u * tick + slot);
    uint8_t hb = (uint8_t)(g_dm_hb0 + tick);
    (void)memset(pt, 0, sizeof pt);
    if (slot == 0u || slot == 1u) {
        n = 16u;
        pt[0]=0x55u; pt[1]=0x10u; pt[2]=0x04u; pt[4]=0x06u; pt[5]=(slot==0u)?0x02u:0x1cu;
        pt[6]=(uint8_t)(seq & 0xFFu); pt[7]=(uint8_t)(seq >> 8);
        pt[8]=0x00u; pt[9]=0x21u; pt[10]=0x06u; pt[11]=0x01u; pt[12]=hb; pt[13]=0x80u;
    } else if (slot == 4u) {
        n = 77u;
        pt[0]=0x55u; pt[1]=0x4du; pt[2]=0x04u; pt[4]=0x06u; pt[5]=0xbcu;
        pt[6]=(uint8_t)(seq & 0xFFu); pt[7]=(uint8_t)(seq >> 8);
        pt[8]=0x40u; pt[9]=0x00u; pt[10]=0x81u;
        (void)memcpy(pt + 11, k_dm_p81, 64u);
    } else if (slot == 5u) {
        n = 77u;
        pt[0]=0x55u; pt[1]=0x4du; pt[2]=0x04u; pt[4]=0x06u; pt[5]=0x02u;
        pt[6]=(uint8_t)(seq & 0xFFu); pt[7]=(uint8_t)(seq >> 8);
        pt[8]=0x40u; pt[9]=0x00u; pt[10]=0x82u;
        (void)memcpy(pt + 11, k_dm_p82, 64u);
    } else {
        n = 19u;
        pt[0]=0x55u; pt[1]=0x13u; pt[2]=0x04u; pt[4]=0x06u; pt[5]=0x02u;
        pt[6]=(uint8_t)(seq & 0xFFu); pt[7]=(uint8_t)(seq >> 8);
        pt[8]=0x00u; pt[9]=0x06u; pt[10]=0x1eu;
        (void)memcpy(pt + 11, k_dm_p1e, 6u);
    }
    pt[3] = sim_crc8_77(pt, 3u);
    c = sim_crc16_3692(pt, (uint32_t)(n - 2u));
    pt[n - 2u] = (uint8_t)(c & 0xFFu); pt[n - 1u] = (uint8_t)(c >> 8);
    sim_ccm_encrypt(g_sim_key, g_sim_iv, pt, (uint32_t)n, ct, tag);
    g_dm_block[0] = 0x80u; g_dm_block[1] = 0x20u; g_dm_block[2] = (uint8_t)(n + 4u);
    (void)memcpy(g_dm_block + 3, ct, n);
    (void)memcpy(g_dm_block + 3 + n, tag, 4u);
    g_dm_block_len = (uint16_t)(3u + n + 4u);
    g_dm_ready = 1u;
}

/* 0x0605 payload (25B dji_rc_channel_params_push_t):
 *   u16 LE ch_a@0, ch_e@2, ch_t@4, ch_r@6, GYRO@8 ; u8 flags@0x0c ; rest 0
 * values are in the "calibration" 364..1024..1684 scale.
 *  mode4: s13 axes are 192..992..1792 -> v = 1024 + (s13 - 992) * 0.825
 *  mode3: s13 axes are already 364..1024..1684 -> use raw (v = s13)
 *  (2026-12-27 F1: mode3 wrongly used the mode4 formula -> 506..1050..1594; fixed to raw) */
static void sim_cali_build_605(void)
{
    uint8_t pt[48], ct[48], tag[4];
    uint16_t n = 38u, c;   /* E2: back to full 38B 0x0605; DM allowed to co-attach (same frame) */
    uint64_t v = 0u;
    uint16_t ax[5];
    int k;
    for (k = 0; k < 8; k++) { v |= (uint64_t)g_sim_s13[1 + k] << (8 * k); }
    for (k = 0; k < 4; k++) { ax[k] = (uint16_t)((v >> (11 * k)) & 0x7FFu); }
    ax[4] = (uint16_t)((v >> 44) & 0x7FFu);
    (void)memset(pt, 0, sizeof pt);
    pt[0] = 0x55u; pt[1] = 0x26u; pt[2] = 0x04u;
    pt[4] = 0x06u; pt[5] = 0x1cu;
    pt[6] = (uint8_t)(g_cali_seq & 0xFFu); pt[7] = (uint8_t)(g_cali_seq >> 8);
    pt[8] = 0x00u; pt[9] = 0x06u; pt[10] = 0x05u;   /* E2: full 0x0605 */
    if (n >= 38u) {
        for (k = 0; k < 5; k++) {
            int32_t cval = g_sim_mode3 ? (int32_t)ax[k]
                                       : 1024 + ((int32_t)ax[k] - 992) * 33 / 40;
            uint16_t uv;
            if (cval < 0) { cval = 0; }
            if (cval > 0xFFFF) { cval = 0xFFFF; }
            uv = (uint16_t)cval;
            pt[11 + 2 * k] = (uint8_t)(uv & 0xFFu);
            pt[12 + 2 * k] = (uint8_t)(uv >> 8);
        }
    } else {
        pt[11] = 0x00u; pt[12] = 0x04u; pt[13] = 0x00u;   /* 3-byte payload: invalid for the 25B struct -> "invalid msg" if it arrives */
    }
    /* flags byte at payload[12] = pt[23] stays 0 */
    pt[3] = sim_crc8_77(pt, 3u);
    c = sim_crc16_3692(pt, (uint32_t)(n - 2u));
    pt[n - 2u] = (uint8_t)(c & 0xFFu); pt[n - 1u] = (uint8_t)(c >> 8);
    sim_ccm_encrypt(g_sim_key, g_sim_iv, pt, (uint32_t)n, ct, tag);
    g_cali_blk[0] = 0x80u; g_cali_blk[1] = 0x20u; g_cali_blk[2] = (uint8_t)(n + 4u);
    (void)memcpy(g_cali_blk + 3, ct, n);
    (void)memcpy(g_cali_blk + 3 + n, tag, 4u);
    g_cali_blklen = (uint16_t)(3u + n + 4u);
}

static void sim_take_61b(const uint8_t *pl)
{
    uint8_t out[48];
    aes128_ctx_t ctx, kctx;
    uint32_t cc, got;

    g_sim_61b_cnt++;
    if (g_sim_stage != 0u) { return; }
    if ((uint32_t)(hw_time_us() - g_sim_stage0_since) < 100000u) { return; }
    aes128_set_key(&ctx, g_sim_sk);
    for (uint32_t i = 0; i < 3u; i++) {
        aes128_decrypt_block(&ctx, pl + 13u + 16u * i, out + 16u * i);
    }
    cc = sim_crc32_mpeg2(out, 40u);
    got = (uint32_t)out[40] | ((uint32_t)out[41] << 8) | ((uint32_t)out[42] << 16) | ((uint32_t)out[43] << 24);
    if (cc != got) { return; }
    (void)memcpy(g_sim_iv, out, 8u);
    (void)memcpy(g_sim_key, out + 8, 16u);
    (void)memcpy(g_sim_seed, out + 24, 16u);
    g_sim_b20[0] = 0x68u; g_sim_b20[1] = 0x80u; g_sim_b20[2] = 0x92u; g_sim_b20[3] = 0x10u;
    aes128_set_key(&kctx, g_sim_key);
    aes128_encrypt_block(&kctx, g_sim_seed, g_sim_b20 + 4u);
    g_sim_stage = 1u;
    g_sim_stage1_since = hw_time_us();
    g_sim_b20_next = g_sim_stage1_since;
    g_sim_cnt = 0u;
    g_dbg_v = 0u; g_dbg_r = 0u;
    g_sim_dirty = 1u;
    g_sim_hb_v1_ok = 0u;
    g_sim_dly = k_sim_dly[g_sim_dly_i % 12u];
    g_sim_dly_i++;
}

/* 2026-12-27: self-contained auto stick mode from goggles 10B poll byte2 (empirical, _modecap2/3):
 *   0xf2 = SDR down (hold), 0x33 = Avata2 connected -> mode3, 0x58 = O3 connected -> mode4.
 * Debounced: 20 consecutive identical-byte polls (~50 ms) before switching. */
static uint8_t  g_sim_poll_b2_last = 0u;
static uint8_t  g_sim_poll_b2_cand = 0u;
static uint16_t g_sim_poll_b2_candn = 0u;

static void sim_auto_mode_from_poll(const uint8_t *pl)
{
    uint8_t b2 = pl[2], want;
    if (!g_sim_auto) { return; }
    if (b2 != 0x33u && b2 != 0x58u) { g_sim_poll_b2_candn = 0u; return; }  /* 0xf2: SDR down -> hold */
    if (b2 != g_sim_poll_b2_cand) { g_sim_poll_b2_cand = b2; g_sim_poll_b2_candn = 1u; return; }
    if (g_sim_poll_b2_candn < 20u) { g_sim_poll_b2_candn++; return; }
    if (g_sim_poll_b2_last == b2) { return; }
    g_sim_poll_b2_last = b2;
    want = (b2 == 0x58u) ? 0u : 1u;   /* 0x58 -> mode4 (O3); 0x33 -> mode3 (Avata2) */
    if (g_sim_mode3 != want) {
        g_sim_mode3 = want;
        sim_m4_latches_reset();          /* clean mode4 AUX latches on every mode switch */
        g_sim_s13_valid = 0u;
        sim_update_s13();
        emit_text(want ? "SIMMODE 3 (auto poll_b2=0x33 Avata2)" : "SIMMODE 4 (auto poll_b2=0x58 O3)");
    }
}

static void sim_rx(const uint8_t *pl, const rx_info_t *ri)
{
    uint32_t hnow;
    uint8_t outb, s1u, is_ack, ackb;
    uint16_t dly;

    if (!ri->crc_ok) { return; }
    if (g_bind_on) { sim_bind_rx(pl, ri); return; }
    if (ri->plen == 10u) { sim_auto_mode_from_poll(pl); }
    if (g_sim_stage == 0u || g_sim_silent) {
        if (ri->plen == 61u) {
            if (!g_sim_silent) { sim_take_61b(pl); }
            return;
        }
        /* silent (listen-only): let 10B polls drive the follow logic even from stage 0 */
        if (!(g_sim_silent && ri->plen == 10u)) { return; }
    }
    if (ri->plen != 10u) {
        if (g_sim_stage == 2u) {
            if (g_qrep_kind != 0u) { g_qrep_ovw++; }
            g_sim_oth_cnt++;
            if (g_sim_oth_n < 12u) {
                uint32_t k; uint8_t n = (uint8_t)(ri->plen > 44u ? 44u : ri->plen);
                g_sim_oth_len[g_sim_oth_n] = n;
                for (k = 0; k < n; k++) { g_sim_oth_buf[g_sim_oth_n][k] = pl[k]; }
                g_sim_oth_n++;
            }
            {   /* decrypt DUML query from goggles and build a seq-echo reply */
                uint32_t qn = (uint32_t)ri->plen, qi;
                for (qi = 0u; qi + 3u <= qn; qi++) {
                    if (pl[qi] == 0x80u && pl[qi + 1u] == 0x20u) {
                        uint32_t ll = (uint32_t)pl[qi + 2u];
                        if (ll >= 4u && qi + 3u + ll == qn && (ll - 4u) <= 60u) {
                            uint8_t qp[64], qct[64], qtag[4];
                            uint16_t cl = (uint16_t)(ll - 4u);
                            sim_ccm_decrypt_pt(g_sim_key, g_sim_iv, pl + qi + 3u, cl, qp);
                            if (qp[0] == 0x55u && (uint16_t)qp[1] == cl) {
                                uint16_t qseq = (uint16_t)(qp[6] | ((uint16_t)qp[7] << 8));
                                uint16_t c;
                                if (qp[9] == 0x00u && qp[10] == 0x01u) {
                                    /* 40/00/01 get_version (28->06) -> 80/00/01 44B Version Inquiry response (real RC template) */
                                    static const uint8_t k_ver_pay[31] = {
                                        0x00,0x00,'r','c','1','7','1',0,0,0,0,0,0,0,0,0,0,0,
                                        0x09,0x00,0x00,0x06,   /* loader 06.00.00.09 */
                                        0x22,0x03,0x00,0x06,   /* app    06.00.03.22 */
                                        0x00,0x00,0x00,0xc0, 0x00
                                    };
                                    uint8_t p[44];
                                    (void)memset(p, 0, sizeof p);
                                    p[0] = 0x55u; p[1] = 44u; p[2] = 0x04u;
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[8] = 0x80u; p[9] = 0x00u; p[10] = 0x01u;
                                    (void)memcpy(p + 11, k_ver_pay, 31u);
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 42u); p[42] = (uint8_t)(c & 0xFFu); p[43] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 44u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 48u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 44u); (void)memcpy(g_qrep_blk + 47, qtag, 4u);
                                    g_qrep_blklen = 51u; g_qrep_kind = 1u;
                                    g_q01_n++;
                                } else if (qp[9] == 0x06u && qp[10] == 0x2eu) {
                                    /* 40/06/2e get_customized_btn_function (1c->06) -> 3B payload, resp[0]=0 */
                                    uint8_t p[16];
                                    (void)memset(p, 0, sizeof p);
                                    p[0] = 0x55u; p[1] = 16u; p[2] = 0x04u;
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[8] = 0x80u; p[9] = 0x06u; p[10] = 0x2eu;
                                    p[11] = 0x00u; p[12] = 0x00u;
                                    /* rsp[2] = C2 top/mid/bottom mapping (bits[1:0], [3:2], [5:4]);
                                     * echo back the last 0x2d-set value so the mapping survives re-entering the page */
                                    p[13] = g_rc_c2map;
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 14u); p[14] = (uint8_t)(c & 0xFFu); p[15] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 16u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 20u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 16u); (void)memcpy(g_qrep_blk + 19, qtag, 4u);
                                    /* round19: get_customized_btn_function timed out 9x in old sim logs -> same redundancy as the ack */
                                    g_qrep_blklen = 23u; g_qrep_kind = 2u;
                                    g_qrep_rep = 3u; g_qrep_due_us = hw_time_us();
                                    g_q2e_n++;
                                } else if (qp[9] == 0x06u && qp[10] == 0x2du) {
                                    /* 40/06/2d RC Self Defined Key Func SET (1c->06), payload [ff, value].
                                     * goggles setCustomizedBtnFunctionSync() reads resp_buf[0]: 0 => success
                                     * (was timing out -1002 -> "RCUI set customized_btn2 failed"). */
                                    uint8_t p[16];
                                    (void)memset(p, 0, sizeof p);
                                    p[0] = 0x55u; p[1] = 14u; p[2] = 0x04u;
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[8] = 0x80u; p[9] = 0x06u; p[10] = 0x2du; p[11] = 0x00u;
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 12u); p[12] = (uint8_t)(c & 0xFFu); p[13] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 14u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 18u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 14u); (void)memcpy(g_qrep_blk + 17, qtag, 4u);
                                    g_qrep_blklen = 21u; g_qrep_kind = 1u;
                                    if (cl > 12u) { g_rc_c2map = qp[12]; sim_c2_save(); }   /* payload = [ff, value] */
                                    g_q2d_n++;
                                } else if (qp[9] == 0x06u && qp[10] == 0x1au) {
                                    uint8_t p[19];
                                    (void)memcpy(p, k_sim_du1a, 19u);
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 17u); p[17] = (uint8_t)(c & 0xFFu); p[18] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 19u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 0x17u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 19u); (void)memcpy(g_qrep_blk + 22, qtag, 4u);
                                    /* round18: RCUI 0x6001a answers also time out ~29% in sim (37 ok / 15 failed events; real 3 ok / 0 failed)
                                     * -> same treatment as 0x60003 ack: full ver1+block frame (kind 2) + time-spread repeats */
                                    g_qrep_blklen = 26u; g_qrep_kind = 2u;
                                    g_qrep_rep = 3u; g_qrep_due_us = hw_time_us();
                                } else if (qp[9] == 0x00u && qp[10] == 0x51u && qp[5] == 0x06u) {
                                    uint8_t p[30];
                                    (void)memcpy(p, k_sim_snd, 30u);
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 28u); p[28] = (uint8_t)(c & 0xFFu); p[29] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 30u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 0x22u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 30u); (void)memcpy(g_qrep_blk + 33, qtag, 4u);
                                    g_qrep_blklen = 37u; g_qrep_kind = 2u; g_qrep_rep = 0u;   /* round30: clear leaked rep */
                                } else if (qp[9] == 0x00u && qp[10] == 0xFFu) {
                                    uint8_t p[63];
                                    (void)memcpy(p, k_sim_rcinfo, 63u);
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 61u); p[61] = (uint8_t)(c & 0xFFu); p[62] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 63u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 0x43u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 63u); (void)memcpy(g_qrep_blk + 66, qtag, 4u);
                                    g_qrep_blklen = 70u; g_qrep_kind = 2u; g_qrep_rep = 0u;   /* round30: clear leaked rep */
                                } else if (qp[9] == 0x21u && qp[10] == 0x05u) {
                                    uint8_t p[14];
                                    (void)memcpy(p, k_sim_hmsack, 14u);
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 12u); p[12] = (uint8_t)(c & 0xFFu); p[13] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 14u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 0x12u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 14u); (void)memcpy(g_qrep_blk + 17, qtag, 4u);
                                    g_qrep_blklen = 21u; g_qrep_kind = 1u;
                                } else if (qp[9] == 0x06u && qp[10] == 0x03u) {
                                    /* RC calibration 0x60003 set throttle cali stage -> 3B ack: stg = payload[0] (qp[11]).
                                     * (was qp[12] = query CRC low byte -> goggles got ack=98/73/52 -> invalid stage 0) */
                                    uint8_t p[16]; uint8_t stg = (cl > 11u) ? qp[11] : 0u;
                                    uint8_t ackb = stg;
                                    if (stg <= 1u) { g_cali_done = 0u; g_cali_on = 0u; g_cali_ready = 0u; g_cali_force = 0u; }
                                    if (stg >= 2u && SIM_CALI_0605_STREAM) {
                                        /* Real RC keeps acking 2 for a while (stage in progress) and only later acks 3
                                         * -> goggles "get current rc calibrate stage 3, push 4 to EW" -> cali finished.
                                         * Echo 2 first so CalibratePage gets stage 3 and opens RCCalibrateStepsPage,
                                         * then flip to 3 after CALI_ACK3_US while streaming 0x0605 every 60ms. */
                                        uint32_t cn = hw_time_us();
                                        g_cali_until = cn + 4000000u;   /* round6: refresh also when done -> 真机 ack3 后仍持续发 0605 */
                                        if (!g_cali_done) {
                                            if (!g_cali_on) { g_cali_on = 1u; g_cali_t0 = cn; g_cali_next = cn; g_cali_ready = 0u; }
                                            if (g_cali_force || (uint32_t)(cn - g_cali_t0) >= CALI_ACK3_US) { g_cali_done = 1u; ackb = 3u; }
                                            else { ackb = stg; }
                                        } else {
                                            ackb = 3u;
                                        }
                                    }
                                    { char cb[120]; uint32_t cq=0, ck; cq=crsf_app_s(cb,cq,"SIMC "); for (ck=0; ck < (uint32_t)cl && ck < 30u && cq < 108u; ck++) { cb[cq++]="0123456789abcdef"[(qp[ck]>>4)&0xF]; cb[cq++]="0123456789abcdef"[qp[ck]&0xF]; } cb[cq]=0; emit_text(cb); }
                                    (void)memset(p, 0, 16u);
                                    /* 真机 0x0603 ack = DUML 15B, payload 2B [00,ack] (55 0f 04 .. 06 1c seq 80 06 03 00 ack crc16) +1 pad;
                                     * 空口 44B = 21B ver1 + 80 20 14 + ct16 + tag4 (qrep kind 2) — 与真机校准抓包里的 44B 帧一致。
                                     * (旧: 16B DUML 3B payload + kind=1 的 24B 帧) */
                                    p[0] = 0x55u; p[1] = 0x0fu; p[2] = 0x04u;
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[8] = 0x80u; p[9] = 0x06u; p[10] = 0x03u; p[11] = 0x00u;
                                    p[12] = ackb;
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 13u); p[13] = (uint8_t)(c & 0xFFu); p[14] = (uint8_t)(c >> 8);
                                    p[15] = 0u;   /* pad to 16 for CCM */
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 16u, qct, qtag);
                                    /* round30: 0x60003 ack -> dedicated g_aq_* repeat slot (not the shared g_qrep_*) */
                                    g_aq_blk[0] = 0x80u; g_aq_blk[1] = 0x20u; g_aq_blk[2] = 0x14u;
                                    (void)memcpy(g_aq_blk + 3, qct, 16u); (void)memcpy(g_aq_blk + 19, qtag, 4u);
                                    g_aq_blklen = 23u;
                                    /* round32: a repeat of the SAME query (same seq) keeps the running 12-copy schedule
                                     * (was: every query restarted it -> aq=258 for q03=91 = 2.8 copies/query) */
                                    if (!(g_aq_on && g_aq_seq == qseq)) { g_aq_left = 12u; g_aq_due_us = hw_time_us(); g_aq_on = 1u; }
                                    g_aq_seq = qseq;
                                    g_q03_n++;
                                } else if (qp[9] == 0x00u && qp[10] == 0x51u && qp[5] == 0x2du) {
                                    /* SN query addressed 1c->2d (host 0xd01 pack form) */
                                    uint8_t p[30];
                                    (void)memcpy(p, k_sim_snd, 30u);
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, 28u); p[28] = (uint8_t)(c & 0xFFu); p[29] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, 30u, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = 0x22u;
                                    (void)memcpy(g_qrep_blk + 3, qct, 30u); (void)memcpy(g_qrep_blk + 33, qtag, 4u);
                                    g_qrep_blklen = 37u; g_qrep_kind = 2u; g_qrep_rep = 0u;   /* round30: clear leaked rep */
                                } else if (qp[9] == 0x00u && qp[10] == 0x4Fu) {
                                    /* 0x4f = getDeviceTarfileVersion (tarfile version): 1c -> 2d(host 0xd01).
                                     * Real RC answers version 0x01000300. Handler requires payload len > 9 and
                                     * reads the u32 version at event+0x1d. Experiment: rotate candidate payload
                                     * offset k=0,2,4,6,8,10 (q4fk reports the last one tried). */
                                    uint8_t p[64]; uint16_t pn = 26u; uint16_t k = 9u;   /* round30: real sample = 26B / 13B payload (was 28B/15B) */
                                    (void)memset(p, 0, sizeof p);
                                    p[0] = 0x55u; p[1] = (uint8_t)pn; p[2] = 0x04u;
                                    p[4] = qp[5]; p[5] = qp[4];
                                    p[6] = (uint8_t)(qseq & 0xFFu); p[7] = (uint8_t)(qseq >> 8);
                                    p[8] = 0x80u; p[9] = 0x00u; p[10] = 0x4Fu;
                                    /* real payload 13B: 00 04 00 00 00 00 00 00 00 00 03 00 01 (ver u32@payload[9..12]) */
                                    p[12u] = 0x04u; p[21u] = 0x03u; p[23u] = 0x01u;
                                    p[3] = sim_crc8_77(p, 3u);
                                    c = sim_crc16_3692(p, (uint16_t)(pn - 2u));
                                    p[pn - 2u] = (uint8_t)(c & 0xFFu); p[pn - 1u] = (uint8_t)(c >> 8);
                                    sim_ccm_encrypt(g_sim_key, g_sim_iv, p, pn, qct, qtag);
                                    g_qrep_blk[0] = 0x80u; g_qrep_blk[1] = 0x20u; g_qrep_blk[2] = (uint8_t)(pn + 4u);
                                    (void)memcpy(g_qrep_blk + 3, qct, pn); (void)memcpy(g_qrep_blk + 3 + pn, qtag, 4u);
                                    g_qrep_blklen = (uint16_t)(pn + 7u); g_qrep_kind = 1u;
                                    g_q4f_k = k;
                                    g_q4f_n++;
                                } else if (qp[9] == 0x19u && qp[10] == 0x67u) {
                                    /* 0x19/0x67: die(0x0e00) -> RC(0x0600) extend/flight-auth push.
                                     * Real-RC read-stream captures (nrf_raw*) contain no reply -> stay silent. */
                                    g_q67_n++;
                                } else if ((qp[9] == 0x03u && qp[10] == 0x50u) || (qp[9] == 0x06u && qp[10] == 0xb1u)) {
                                    /* 0x0300/0x50 = FlyC PUSH from hdvt_gnd (200ms periodic); 0x0600/0xb1 = MCPointer
                                     * state request (1=OFF,2=ON). Neither expects a reply (goggles-side dig).
                                     * Count only -> do NOT touch the shared qrep slot: the 25/s replies were
                                     * displacing the 0x2e (get customized btn) kind-2 repeats -> -1002 timeouts. */
                                    if (qp[9] == 0x03u) { g_q350_n++; } else { g_qb1_n++; }
                                } else {
                                    char qb[200]; uint32_t qq = 0; uint32_t kk;
                                    qq = crsf_app_s(qb, qq, "SIMQ ");
                                    for (kk = 0; kk < (uint32_t)cl && kk < 50u && qq < 190u; kk++) {
                                        qb[qq++] = "0123456789abcdef"[(qp[kk] >> 4) & 0xF];
                                        qb[qq++] = "0123456789abcdef"[qp[kk] & 0xF];
                                    }
                                    qb[qq] = 0; emit_text(qb);
                                }
                            }
                        }
                        break;
                    }
                }
            }
        }
        if (g_sim_follow) {
            uint32_t hn = hw_time_us();
            sim_trace_rec(pl, hn, 1u);
            sim_follow_from(pl, hn);
            hw_radio_set_freq(g_fcand[0]);
            hw_radio_rx_start();
            follow_arm_next(hn);
        }
        return;
    }

    hnow = hw_time_us();
    if (g_sim_follow) {
        uint32_t gap;
        g_f_poll++;
        if (g_poll_dump < 6u) {
            char pb[80]; uint32_t pq = 0; uint8_t pk;
            g_poll_dump++;
            pq = crsf_app_s(pb, pq, "POLL ");
            for (pk = 0; pk < 10u && pq < 70u; pk++) { pb[pq++] = "0123456789abcdef"[(pl[pk] >> 4) & 0xF]; pb[pq++] = "0123456789abcdef"[pl[pk] & 0xF]; }
            pb[pq] = 0; emit_text(pb);
        }
        gap = hnow - g_f_gap_last;
        if (g_f_gap_last != 0u) {
            uint8_t bi = (gap < 4000u) ? 0u : (gap < 8000u) ? 1u : (gap < 12000u) ? 2u : (gap < 20000u) ? 3u : (gap < 40000u) ? 4u : (gap < 100000u) ? 5u : (gap < 300000u) ? 6u : 7u;
            g_f_gap[bi]++;
        }
        g_f_gap_last = hnow;
        g_f_ci[g_follow_valid ? g_fcand_i : 8u]++;
        sim_trace_rec(pl, hnow, 0u);
        sim_follow_from(pl, hnow);
    }
    if (g_sim_stage == 1u) { g_sim_snack_until = hnow + 2000000u; g_sim_hb_next = hnow + 11000000u; g_sim_2106_next = hnow + 300000u; g_sim_2106_t0 = hnow; g_sim_2106_seq = 5934u; g_sim_2106_send = 0u; g_dm_t0 = 0u; g_dm_tick = 0u; g_dm_i = 0u; g_dm_ready = 0u; }
    outb = (uint8_t)(pl[0] ^ 0x03u);
    if (g_sim_cnt < 16u) { outb = (uint8_t)(outb ^ 0x60u); }
    s1u = (uint8_t)((ri->s1 - 1u) & 0x1Fu);
    is_ack = (uint8_t)(((ri->s1 & 3u) == 1u) && !g_sim_allver1);
    {
        int snack = ((g_sim_stage == 2u) && ((int32_t)(g_sim_snack_until - hnow) > 0));
        if (!snack && g_sim_stage == 2u && g_dm_t0 == 0u) {
            g_dm_t0 = hnow; g_dm_tick = 0u; g_dm_i = 0u;
            /* round32: pick a random (multiple-of-9) seq base for this session; HB follows HB=(seq//9-5)&0xff */
            g_dm_base = (uint16_t)(9u * (60u + (uint16_t)((hnow >> 11) % 520u)));
            g_dm_hb0 = (uint8_t)(((g_dm_base / 9u) - 5u) & 0xFFu);
        }
        dly = (uint16_t)(snack ? 0u : g_sim_dly);
        if (is_ack) { dly = (uint16_t)(dly + 90u); }
        if (g_dbg_r < 6u) {
            char rb[124]; uint32_t q = 0;
            g_dbg_r++;
            q = crsf_app_s(rb, q, "SIMR pl0=");
            rb[q++] = "0123456789abcdef"[(pl[0] >> 4) & 0xF]; rb[q++] = "0123456789abcdef"[pl[0] & 0xF];
            q = crsf_app_s(rb, q, " s1="); q = crsf_app_u(rb, q, (uint32_t)ri->s1);
            q = crsf_app_s(rb, q, " outb=");
            rb[q++] = "0123456789abcdef"[(outb >> 4) & 0xF]; rb[q++] = "0123456789abcdef"[outb & 0xF];
            q = crsf_app_s(rb, q, " s1u="); q = crsf_app_u(rb, q, (uint32_t)s1u);
            q = crsf_app_s(rb, q, " ack="); q = crsf_app_u(rb, q, (uint32_t)is_ack);
            q = crsf_app_s(rb, q, " snk="); q = crsf_app_u(rb, q, (uint32_t)snack);
            rb[q] = 0; emit_text(rb);
        }
        /* 卡顿 fix: removed the synchronous rebuild here.  When S13 changed (stick moving) this did
         * sim_ver1_build + sim_build_f58 (~0.8 ms) inside the reply window -> lat spikes 700-1027 us.
         * Rely on the staged sim_poll rebuild; a reply during the sub-ms staging uses the previous ver1. */
        if (g_sim_silent || g_fs_active) { goto sim_reply_done; }   /* listen-only / failsafe: follow the poll but never TX */
        while ((int32_t)(hw_time_us() - hnow) < (int32_t)dly) { }
        {
            uint8_t rbuf[128];
            uint16_t rlen = 0u;
            uint8_t attach = 0u;
            uint8_t cali_att = 0u;
            if (g_aq_on && (int32_t)(hnow - g_aq_due_us) >= 0) {
                /* round30: 0x60003 ack copies: 12 sends over ~760ms (was 4 / 155ms inside a bad window) */
                (void)memcpy(rbuf, g_sim_ver1, 21u); rbuf[0] = outb;
                (void)memcpy(rbuf + 21, g_aq_blk, g_aq_blklen);
                rlen = (uint16_t)(21u + g_aq_blklen);
                if (g_aq_left > 1u) {
                    g_aq_left--;
                    g_aq_due_us = hnow + (uint32_t)k_aq_gap_us[11u - g_aq_left];
                } else {
                    g_aq_left = 0u; g_aq_on = 0u;
                }
                g_aq_tx++;
            } else if (g_qrep_kind != 0u && (g_qrep_kind != 2u || (int32_t)(hnow - g_qrep_due_us) >= 0)) {
                if (g_qrep_kind == 1u) {
                    rbuf[0] = outb;
                    (void)memcpy(rbuf + 1, g_qrep_blk, g_qrep_blklen);
                    rlen = (uint16_t)(1u + g_qrep_blklen);
                } else {
                    (void)memcpy(rbuf, g_sim_ver1, 21u); rbuf[0] = outb;
                    (void)memcpy(rbuf + 21, g_qrep_blk, g_qrep_blklen);
                    rlen = (uint16_t)(21u + g_qrep_blklen);
                }
                if (g_qrep_kind == 2u && g_qrep_rep > 0u) {
                    /* round9: ack repeats spread in time (was 3 consecutive polls ~15ms; a short bad window ate all 3) */
                    g_qrep_rep--;
                    g_qrep_due_us = hnow + (uint32_t)k_ack_gap_us[2u - g_qrep_rep];
                } else {
                    g_qrep_kind = 0u;
                }
                g_qrep_tx++;
            } else if (is_ack) {
                rbuf[0] = outb; rlen = 1u;
                g_sim_ack_tx++;
                attach = 1u;
            } else if (snack) {
                if (g_sim_du1a_tx < 3u) {
                    (void)memcpy(rbuf, g_sim_du1a, 27u); rbuf[0] = outb; rlen = 27u;
                    g_sim_du1a_tx++;
                } else {
                    (void)memcpy(rbuf, g_sim_f58, 58u); rbuf[0] = outb; rlen = 58u;
                    g_sim_f58_tx++;
                }
            } else if (g_sim_stage == 2u && g_sim_hb_v1_ok && (int32_t)(hnow - g_sim_hb_next) >= 0) {
                (void)memcpy(rbuf, g_sim_hb_v1, 21u); rbuf[0] = outb; rlen = 21u;
                g_sim_hb_next = hnow + sim_hb_gap_us();   /* round32: random cadence (was fixed 11.0s) */
                g_sim_hb_tx++;
                g_sim_ver1_tx++;
            } else {
                (void)memcpy(rbuf, g_sim_ver1, 21u); rbuf[0] = outb; rlen = 21u;
                g_sim_ver1_tx++;
                attach = 1u;
            }
            if (attach && g_dm_ready && (uint16_t)(rlen + g_dm_block_len) <= (uint16_t)sizeof(rbuf)) {
                (void)memcpy(rbuf + rlen, g_dm_block, g_dm_block_len);
                rlen = (uint16_t)(rlen + g_dm_block_len);
                g_dm_ready = 0u;
                g_dm_tx++;
                g_dm_i++;
                if (g_dm_i >= 5u) { g_dm_i = 0u; g_dm_tick++; }
            }
            /* calibration 0x0605 stream: attach a fresh 38B DUML block every ~60ms while armed */
            /* H-C': the 605 block is PRE-BUILT in sim_poll (g_cali_ready).  Building it here after the
             * dly wait cost ~0.5 ms of AES-CCM and pushed the reply past the goggles' RX window. */
            if (SIM_CALI_0605_STREAM && attach && g_cali_on && g_cali_ready) {
                if ((int32_t)(hnow - g_cali_until) >= 0) {
                    g_cali_on = 0u; g_cali_ready = 0u;
                } else if ((uint16_t)(rlen + g_cali_blklen) <= (uint16_t)sizeof(rbuf)) {
                    (void)memcpy(rbuf + rlen, g_cali_blk, g_cali_blklen);
                    rlen = (uint16_t)(rlen + g_cali_blklen);
                    cali_att = 1u;
                    g_cali_seq++;
                    g_cali_n++;
                    g_cali_ready = 0u;
                }
            }
            {
                uint32_t ttx = hw_time_us();
                uint32_t lat = ttx - hnow;   /* latency from poll RX to TX start (includes dly + build) */
                if (lat > 150u) { g_lat_slow++; }
                bool txok = hw_radio_tx(rbuf, rlen, s1u);
                uint32_t tdt = hw_time_us() - ttx;
                g_last_txend_us = hw_time_us();
                g_tx_all++;
                if (!txok) { g_tx_failall++; }
                if (cali_att) {
                    g_tx_att++;
                    if (!txok) { g_tx_failatt++; }
                    g_tx_dt = tdt; g_tx_lastlen = rlen; g_tx_lasts1 = (uint16_t)s1u;
                    g_lat_att_last = lat; if (lat > g_lat_att_max) { g_lat_att_max = lat; }
                    if (g_tx_att <= 20u) {
                        char xb[96]; uint32_t xq = 0;
                        xq = crsf_app_s(xb, xq, "SIMX att n="); xq = crsf_app_u(xb, xq, g_tx_att);
                        xq = crsf_app_s(xb, xq, " len="); xq = crsf_app_u(xb, xq, (uint32_t)rlen);
                        xq = crsf_app_s(xb, xq, " s1="); xq = crsf_app_u(xb, xq, (uint32_t)s1u);
                        xq = crsf_app_s(xb, xq, " ok="); xq = crsf_app_u(xb, xq, txok ? 1u : 0u);
                        xq = crsf_app_s(xb, xq, " dt="); xq = crsf_app_u(xb, xq, tdt);
                        xq = crsf_app_s(xb, xq, " lat="); xq = crsf_app_u(xb, xq, lat);
                        xb[xq] = 0; emit_text(xb);
                    }
                } else {
                    g_lat_norm_last = lat; if (lat > g_lat_norm_max) { g_lat_norm_max = lat; }
                }
            }
            if (g_sim_dbl && attach && rlen == 21u) { uint32_t t2 = hw_time_us() + 800u; while ((int32_t)(hw_time_us() - t2) < 0) { } hw_radio_tx(rbuf, rlen, (uint8_t)((s1u + 1u) & 0x1Fu)); g_sim_dbl_tx++; }
        }
    sim_reply_done:
        if (g_sim_follow && g_follow_valid) {
            hw_radio_set_freq(g_fcand[g_fcand_i]);
            hw_radio_rx_start();
            follow_arm_next(hw_time_us());
            g_follow_tx++;
        }
        if (g_sim_follow) {
            uint32_t dtx = hw_time_us() - hnow;
            uint8_t hb = (uint8_t)(pl[5] >> 4);
            if (hb < 16u) { if (dtx > g_dbg_tx[hb]) g_dbg_tx[hb] = dtx; g_dbg_txn[hb]++; }
        }
    }
    g_sim_cnt++;
    g_sim_poll_cnt++;
    g_sim_last_us = hw_time_us();
    g_sim_stage = 2u;
}

static void sim_poll(void)
{
    uint32_t now;
    if (!g_sim_on) { return; }
    {   /* 2026-12-30: CRSF 失联 → failsafe (停发 ver1；goggles 判 RC 丢失 → FC failsafe)。
         * 仅当收到过至少一帧 CRSF 后才计时 (用 V<ch>,<val> 手动注入时不受影响)。 */
        uint32_t fnow = hw_time_us();
        g_fs_active = (uint8_t)((g_fs_timeout_ms != 0u && g_crsf_last_ok_us != 0u &&
                                 (uint32_t)(fnow - g_crsf_last_ok_us) > (uint32_t)g_fs_timeout_ms * 1000u) ? 1u : 0u);
    }
    sim_decode_poll();
    if (g_sim_dirty) {
        uint32_t tb = hw_time_us();
        if (g_sim_dstage == 0u) { sim_ver1_build(g_sim_s13, g_sim_ver1); g_sim_dstage = 1u; }
        else if (g_sim_dstage == 1u) { sim_build_f58(); g_sim_dstage = 2u; }
        else { sim_build_du1a(); g_sim_dstage = 0u; g_sim_dirty = 0u; }
        g_sim_build_us = hw_time_us() - tb;
    }
    if (g_sim_stage == 2u && !g_sim_hb_v1_ok) {
        sim_ver1_build(k_sim_hb, g_sim_hb_v1);
        g_sim_hb_v1_ok = 1u;
    }
    now = hw_time_us();
    if (g_sim_on) { sim_bind_check(now); }
    sim_bind_poll(now);
    if (g_sim_stage == 2u && g_dm_t0 != 0u && !g_dm_ready) {
        uint32_t tk = (now - g_dm_t0) / SIM_DM_TICK_US;
        if ((int32_t)(tk - g_dm_tick) >= 0) { sim_dm_build_one(g_dm_tick, k_dm_order[g_dm_i]); }
    }
    /* H-C' fix: pre-build the calibration 0x0605 block in the polling loop (same as DM), not in the reply window */
    if (g_cali_on && !g_cali_ready) {
        if ((int32_t)(now - g_cali_until) >= 0) {
            g_cali_on = 0u;
        } else if ((int32_t)(now - g_cali_next) >= 0) {
            sim_cali_build_605();
            g_cali_ready = 1u;
            g_cali_next = now + g_cali_period_us;   /* 60 ms like the real RC (was 200 ms -> choppy UI); 'o<ms>' override */
        }
    }
    if (g_crsf_src == 1u) {
        if (s_crsf_ok != g_crsf_last_ok) {
            g_crsf_last_ok = s_crsf_ok;
            g_crsf_src_t0 = now + 500000u;
            if (!g_crsf_freeze) {
                for (int i = 0; i < 16; i++) { g_sim_ch[i] = s_crsf_ch[i]; }
                sim_update_s13();
            }
        } else if ((int32_t)(now - g_crsf_src_t0) >= 0) {
            g_crsf_src = 0u;
            s_crsf_on = 0u;
            U1_ENABLE = 0u;
            g_crsf_last_ok = 0u;
            sim_edge_start();
            emit_text("CRSF edge mode");
        }
    }
    if (g_sim_stage == 1u && !g_sim_silent && (int32_t)(now - g_sim_b20_next) >= 0) {
        hw_radio_tx(g_sim_b20, 20u, 0u);
        g_sim_b20_next = now + 12000u;
    }
    if (g_sim_stage == 1u && (int32_t)(now - g_sim_stage1_since) > 1500000) {
        g_sim_stage = 0u;
        g_sim_stage0_since = now;
    }
    if (g_sim_stage == 2u && (int32_t)(now - g_sim_last_us) > 400000) {
        g_sim_stage = 0u;
        g_sim_stage0_since = now;
    }
}

static void sim_report(void)
{
    char b[124];
    uint32_t p = 0;
    p = crsf_app_s(b, p, "SIM on=");  p = crsf_app_u(b, p, g_sim_on);
    p = crsf_app_s(b, p, " st=");     p = crsf_app_u(b, p, g_sim_stage);
    p = crsf_app_s(b, p, " fr=");     p = crsf_app_u(b, p, g_sim_frames);
    p = crsf_app_s(b, p, " bad=");    p = crsf_app_u(b, p, g_sim_badcrc);
    p = crsf_app_s(b, p, " chg=");    p = crsf_app_u(b, p, g_sim_s13_changes);
    p = crsf_app_s(b, p, " v1=");     p = crsf_app_u(b, p, g_sim_ver1_tx);
    p = crsf_app_s(b, p, " ak=");     p = crsf_app_u(b, p, g_sim_ack_tx);
    p = crsf_app_s(b, p, " p61=");    p = crsf_app_u(b, p, g_sim_61b_cnt);
    p = crsf_app_s(b, p, " pl=");     p = crsf_app_u(b, p, g_sim_poll_cnt);
    p = crsf_app_s(b, p, " drop=");   p = crsf_app_u(b, p, g_se_drop);
    p = crsf_app_s(b, p, " dly=");    p = crsf_app_u(b, p, g_sim_dly);
    p = crsf_app_s(b, p, " di=");     p = crsf_app_u(b, p, g_sim_dly_i);
    b[p] = 0;
    emit_text(b);
    {
        char b1b[512];
        uint32_t q = 0;
        q = crsf_app_s(b1b, q, "SIM2 f58="); q = crsf_app_u(b1b, q, g_sim_f58_tx);
        q = crsf_app_s(b1b, q, " hb=");  q = crsf_app_u(b1b, q, g_sim_hb_tx);
        q = crsf_app_s(b1b, q, " bu=");  q = crsf_app_u(b1b, q, g_sim_build_us);
        q = crsf_app_s(b1b, q, " bp=");  q = crsf_app_u(b1b, q, g_bphoto);
        q = crsf_app_s(b1b, q, " bs=");  q = crsf_app_u(b1b, q, g_bstop);
        q = crsf_app_s(b1b, q, " bc=");  q = crsf_app_u(b1b, q, g_bc1);
        q = crsf_app_s(b1b, q, " bon="); q = crsf_app_u(b1b, q, g_bind_on);
        q = crsf_app_s(b1b, q, " bst="); q = crsf_app_u(b1b, q, g_bind_state);
        q = crsf_app_s(b1b, q, " b13="); q = crsf_app_u(b1b, q, g_bind_cnt13);
        q = crsf_app_s(b1b, q, " b45="); q = crsf_app_u(b1b, q, g_bind_cnt45);
        q = crsf_app_s(b1b, q, " b07="); q = crsf_app_u(b1b, q, g_bind_cnt07);
        q = crsf_app_s(b1b, q, " bok="); q = crsf_app_u(b1b, q, g_bind_ok);
        q = crsf_app_s(b1b, q, " d1a="); q = crsf_app_u(b1b, q, g_sim_du1a_tx);
        q = crsf_app_s(b1b, q, " a06="); q = crsf_app_u(b1b, q, g_sim_2106_tx);
        q = crsf_app_s(b1b, q, " dm="); q = crsf_app_u(b1b, q, g_dm_tx);
        q = crsf_app_s(b1b, q, " oth="); q = crsf_app_u(b1b, q, g_sim_oth_cnt);
        q = crsf_app_s(b1b, q, " qr="); q = crsf_app_u(b1b, q, g_qrep_tx);
        q = crsf_app_s(b1b, q, " q4f="); q = crsf_app_u(b1b, q, g_q4f_n);
        q = crsf_app_s(b1b, q, " q4fk="); q = crsf_app_u(b1b, q, g_q4f_k);
        q = crsf_app_s(b1b, q, " q01="); q = crsf_app_u(b1b, q, g_q01_n);
        q = crsf_app_s(b1b, q, " q2e="); q = crsf_app_u(b1b, q, g_q2e_n);
        q = crsf_app_s(b1b, q, " q2d="); q = crsf_app_u(b1b, q, g_q2d_n);
        q = crsf_app_s(b1b, q, " c2m="); q = crsf_app_u(b1b, q, (uint32_t)g_rc_c2map);
        q = crsf_app_s(b1b, q, " q67="); q = crsf_app_u(b1b, q, g_q67_n);
        q = crsf_app_s(b1b, q, " q350="); q = crsf_app_u(b1b, q, g_q350_n);
        q = crsf_app_s(b1b, q, " qb1="); q = crsf_app_u(b1b, q, g_qb1_n);
        q = crsf_app_s(b1b, q, " ei=");  q = crsf_app_u(b1b, q, g_se_irq);
        q = crsf_app_s(b1b, q, " ek=");  q = crsf_app_u(b1b, q, g_dec_k);
        q = crsf_app_s(b1b, q, " ea=");  q = crsf_app_u(b1b, q, g_dec_anch);
        q = crsf_app_s(b1b, q, " c605="); q = crsf_app_u(b1b, q, g_cali_n);
        q = crsf_app_s(b1b, q, " cst="); q = crsf_app_u(b1b, q, g_cali_on);
        q = crsf_app_s(b1b, q, " cdn="); q = crsf_app_u(b1b, q, g_cali_done);
        q = crsf_app_s(b1b, q, " fs="); q = crsf_app_u(b1b, q, g_fs_active);
        q = crsf_app_s(b1b, q, " fsm="); q = crsf_app_u(b1b, q, g_fs_timeout_ms);
        q = crsf_app_s(b1b, q, " s11e="); q = crsf_app_u(b1b, q, g_s11_exp);
        q = crsf_app_s(b1b, q, " a3p="); q = crsf_app_u(b1b, q, g_aux3pos);
        q = crsf_app_s(b1b, q, " e9="); q = crsf_app_hex8(b1b, q, g_extra_bits);
        b1b[q] = 0;
        emit_text(b1b);
        {
            char b1t[280]; uint32_t tq = 0;
            tq = crsf_app_s(b1t, tq, "SIMT cto="); tq = crsf_app_u(b1t, tq, g_tx_att - g_tx_failatt);
            tq = crsf_app_s(b1t, tq, " ctf="); tq = crsf_app_u(b1t, tq, g_tx_failatt);
            tq = crsf_app_s(b1t, tq, " cdt="); tq = crsf_app_u(b1t, tq, g_tx_dt);
            tq = crsf_app_s(b1t, tq, " cln="); tq = crsf_app_u(b1t, tq, (uint32_t)g_tx_lastlen);
            tq = crsf_app_s(b1t, tq, " la="); tq = crsf_app_u(b1t, tq, g_lat_att_last);
            tq = crsf_app_s(b1t, tq, " lam="); tq = crsf_app_u(b1t, tq, g_lat_att_max);
            tq = crsf_app_s(b1t, tq, " ln="); tq = crsf_app_u(b1t, tq, g_lat_norm_last);
            tq = crsf_app_s(b1t, tq, " lnm="); tq = crsf_app_u(b1t, tq, g_lat_norm_max);
            tq = crsf_app_s(b1t, tq, " slow="); tq = crsf_app_u(b1t, tq, g_lat_slow);
            tq = crsf_app_s(b1t, tq, " txo="); tq = crsf_app_u(b1t, tq, g_tx_all - g_tx_failall);
            tq = crsf_app_s(b1t, tq, " txf="); tq = crsf_app_u(b1t, tq, g_tx_failall);
            tq = crsf_app_s(b1t, tq, " rdy="); tq = crsf_app_u(b1t, tq, (uint32_t)g_cali_ready);
            tq = crsf_app_s(b1t, tq, " q03="); tq = crsf_app_u(b1t, tq, g_q03_n);
            tq = crsf_app_s(b1t, tq, " aq="); tq = crsf_app_u(b1t, tq, g_aq_tx);
            tq = crsf_app_s(b1t, tq, " ovw="); tq = crsf_app_u(b1t, tq, g_qrep_ovw);
            tq = crsf_app_s(b1t, tq, " per="); tq = crsf_app_u(b1t, tq, g_cali_period_us);
            tq = crsf_app_s(b1t, tq, " bit="); tq = crsf_app_u(b1t, tq, g_dec_bit_ns);
            tq = crsf_app_s(b1t, tq, " bt="); tq = crsf_app_u(b1t, tq, g_bad_ntx); tq = crsf_app_s(b1t, tq, "/"); tq = crsf_app_u(b1t, tq, g_ok_ntx);
            tq = crsf_app_s(b1t, tq, " bf="); tq = crsf_app_u(b1t, tq, g_bad_ftx); tq = crsf_app_s(b1t, tq, "/"); tq = crsf_app_u(b1t, tq, g_ok_ftx);
            b1t[tq] = 0;
            emit_text(b1t);
        }
        {
            char b1c[240]; uint32_t q2 = 0; int k;
            q2 = crsf_app_s(b1c, q2, "SIMF pf="); q2 = crsf_app_u(b1c, q2, g_f_poll);
            q2 = crsf_app_s(b1c, q2, " pm="); q2 = crsf_app_u(b1c, q2, g_f_miss);
            q2 = crsf_app_s(b1c, q2, " pe="); q2 = crsf_app_u(b1c, q2, g_f_expire);
            for (k = 0; k < 9; k++) {
                b1c[q2++] = ' '; b1c[q2++] = 'c'; b1c[q2++] = (char)('0' + k); b1c[q2++] = '=';
                q2 = crsf_app_u(b1c, q2, g_f_ci[k]);
            }
            b1c[q2] = 0;
            emit_text(b1c);
            q2 = 0;
            q2 = crsf_app_s(b1c, q2, "SIMG");
            for (k = 0; k < 8; k++) {
                b1c[q2++] = ' '; b1c[q2++] = 'g'; b1c[q2++] = (char)('0' + k); b1c[q2++] = '=';
                q2 = crsf_app_u(b1c, q2, g_f_gap[k]);
            }
            b1c[q2] = 0;
            emit_text(b1c);
            q2 = 0;
            q2 = crsf_app_s(b1c, q2, "SIMTX");
            for (k = 0; k < 16; k++) {
                if (g_dbg_txn[k]) {
                    b1c[q2++] = ' '; b1c[q2++] = 'h';
                    if (k >= 10) { b1c[q2++] = (char)('0' + k / 10); }
                    b1c[q2++] = (char)('0' + k % 10);
                    b1c[q2++] = '=';
                    q2 = crsf_app_u(b1c, q2, g_dbg_tx[k]);
                    b1c[q2++] = '/';
                    q2 = crsf_app_u(b1c, q2, g_dbg_txn[k]);
                }
            }
            b1c[q2] = 0;
            emit_text(b1c);
            q2 = 0;
            q2 = crsf_app_s(b1c, q2, "SIMEV m1="); q2 = crsf_app_u(b1c, q2, g_dbg_m1);
            q2 = crsf_app_s(b1c, q2, " crc="); q2 = crsf_app_u(b1c, q2, g_dbg_m1_crc);
            q2 = crsf_app_s(b1c, q2, " csum="); q2 = crsf_app_u(b1c, q2, g_dbg_m1_crcsum);
            q2 = crsf_app_s(b1c, q2, " adr="); q2 = crsf_app_u(b1c, q2, g_dbg_m1_adr);
            q2 = crsf_app_s(b1c, q2, " asum="); q2 = crsf_app_u(b1c, q2, g_dbg_m1_adrsum);
            b1c[q2] = 0;
            emit_text(b1c);
            q2 = 0;
            q2 = crsf_app_s(b1c, q2, "SIMCH");
            for (k = 0; k < 8; k++) {
                b1c[q2++] = ' ';
                q2 = crsf_app_u(b1c, q2, (uint32_t)g_cfg.ch[k]);
                b1c[q2++] = '=';
                q2 = crsf_app_u(b1c, q2, g_dbg_m1_ch[k]);
                b1c[q2++] = '/';
                q2 = crsf_app_u(b1c, q2, g_dbg_crc_ch[k]);
                b1c[q2++] = '/';
                q2 = crsf_app_u(b1c, q2, g_dbg_adr_ch[k]);
            }
            b1c[q2] = 0;
            emit_text(b1c);
            {
                int q;
                for (q = 0; q < 8; q++) {
                    uint8_t idx;
                    if (g_cre_n < 8u) { if ((uint32_t)q >= g_cre_n) { break; } idx = (uint8_t)q; }
                    else { idx = (uint8_t)((g_cre_w + (uint8_t)q) & 7u); }
                    q2 = 0;
                    q2 = crsf_app_s(b1c, q2, "CRE rel="); q2 = crsf_app_u(b1c, q2, g_cre_rel[idx]);
                    q2 = crsf_app_s(b1c, q2, " dt="); q2 = crsf_app_u(b1c, q2, g_cre_dt[idx]);
                    q2 = crsf_app_s(b1c, q2, " f="); q2 = crsf_app_u(b1c, q2, g_cre_f[idx]);
                    q2 = crsf_app_s(b1c, q2, " c0="); q2 = crsf_app_u(b1c, q2, g_cre_c0[idx]);
                    q2 = crsf_app_s(b1c, q2, " len="); q2 = crsf_app_u(b1c, q2, g_cre_len[idx]);
                    q2 = crsf_app_s(b1c, q2, " s1="); q2 = crsf_app_u(b1c, q2, g_cre_s1[idx]);
                    q2 = crsf_app_s(b1c, q2, " txg="); q2 = crsf_app_u(b1c, q2, g_cre_txg[idx]);
                    q2 = crsf_app_s(b1c, q2, " b=");
                    { int z; for (z = 0; z < 10; z++) { b1c[q2++] = "0123456789abcdef"[(g_cre_b[idx][z] >> 4) & 0xF]; b1c[q2++] = "0123456789abcdef"[g_cre_b[idx][z] & 0xF]; } }
                    b1c[q2] = 0;
                    emit_text(b1c);
                }
            }
        }
        {
            uint32_t si;
            for (si = 0; si < g_sim_oth_n && si < 12u; si++) {
                char ob[210]; uint32_t oq = 0; uint32_t k;
                oq = crsf_app_s(ob, oq, "SIMX len="); oq = crsf_app_u(ob, oq, (uint32_t)g_sim_oth_len[si]);
                oq = crsf_app_s(ob, oq, " d=");
                for (k = 0; k < (uint32_t)g_sim_oth_len[si] && k < 44u && oq < 190u; k++) {
                    ob[oq++] = "0123456789abcdef"[(g_sim_oth_buf[si][k] >> 4) & 0xF];
                    ob[oq++] = "0123456789abcdef"[g_sim_oth_buf[si][k] & 0xF];
                }
                ob[oq] = 0; emit_text(ob);
            }
        }
    }
    {
        char b2[124];
        uint32_t q = 0;
        q = crsf_app_s(b2, q, "SIMK iv=");
        for (int i = 0; i < 8; i++) { b2[q++] = "0123456789abcdef"[(g_sim_iv[i] >> 4) & 0xF]; b2[q++] = "0123456789abcdef"[g_sim_iv[i] & 0xF]; }
        q = crsf_app_s(b2, q, " k=");
        for (int i = 0; i < 16; i++) { b2[q++] = "0123456789abcdef"[(g_sim_key[i] >> 4) & 0xF]; b2[q++] = "0123456789abcdef"[g_sim_key[i] & 0xF]; }
        q = crsf_app_s(b2, q, " s13=");
        for (int i = 0; i < 13; i++) { b2[q++] = "0123456789abcdef"[(g_sim_s13[i] >> 4) & 0xF]; b2[q++] = "0123456789abcdef"[g_sim_s13[i] & 0xF]; }
        b2[q] = 0;
        emit_text(b2);
    }
}

static uint16_t g_dump_left, g_dump_idx;
static uint32_t g_dump_next;
static char g_dump_line[200];

static void sim_trace_start(void)
{
    uint16_t n = (g_tr_n < 150u) ? (uint16_t)g_tr_n : (uint16_t)150u;
    g_dump_left = n;
    g_dump_idx = (uint16_t)((g_tr_i + 512u - n) % 512u);
    g_dump_next = hw_time_us();
}

/* paced, non-blocking dump: one line per millisecond through the normal UART ring */
static void sim_trace_poll(uint32_t now)
{
    const sim_tr_t *e;
    uint32_t q = 0;
    if (g_dump_left == 0u) { return; }
    if ((int32_t)(now - g_dump_next) < 0) { return; }
    e = &g_tr[g_dump_idx];
    q = crsf_app_s(g_dump_line, q, "TR t="); q = crsf_app_u(g_dump_line, q, e->t);
    q = crsf_app_s(g_dump_line, q, " dt="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->dt);
    q = crsf_app_s(g_dump_line, q, " f="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->f);
    q = crsf_app_s(g_dump_line, q, " ci="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->ci);
    q = crsf_app_s(g_dump_line, q, " r="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->retry);
    q = crsf_app_s(g_dump_line, q, " hi="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->hi);
    q = crsf_app_s(g_dump_line, q, " ix="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->ixn);
    q = crsf_app_s(g_dump_line, q, " tb="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->b6);
    q = crsf_app_s(g_dump_line, q, ","); q = crsf_app_u(g_dump_line, q, (uint32_t)e->b7);
    q = crsf_app_s(g_dump_line, q, ","); q = crsf_app_u(g_dump_line, q, (uint32_t)e->b8);
    q = crsf_app_s(g_dump_line, q, ","); q = crsf_app_u(g_dump_line, q, (uint32_t)e->b9);
    q = crsf_app_s(g_dump_line, q, " k="); q = crsf_app_u(g_dump_line, q, (uint32_t)e->pad);
    g_dump_line[q++] = '\n';
    hw_uart_write((const uint8_t *)g_dump_line, q);
    g_dump_idx++;
    if (g_dump_idx >= 512u) { g_dump_idx = 0u; }
    g_dump_left--;
    g_dump_next = now + 4000u;
    if (g_dump_left == 0u) { hw_uart_write((const uint8_t *)"TREND\n", 6u); }
}

/* auto-reply: when a 10B poll arrives, immediately TX this payload on the
 * same channel (used to test the "RC-ish" reply inside the modem's RX window). */
static uint8_t  g_ar_buf[252];
static uint16_t g_ar_len;
static uint8_t  g_ar_en;
static uint16_t g_ar_delay_us;
static uint16_t g_ar2_delay_us;   /* second TX at this delay (0 = none) */
static uint8_t  g_ar_toggle = 1;  /* 1 = alternate outer 0x28/0x2e, 0 = fixed 0x2e */
static uint16_t g_ar_trig = 10;   /* frame length that triggers the auto-reply (0 = any) */
static uint8_t  g_ar_s1_mode;     /* 0=fixed 0, 1=auto(last21+12), 2=own cycle(+12), 3..=fixed v-3 */
static uint8_t  g_ar_s1_val;
static uint8_t  g_ar_s1_cycle;
static uint8_t  g_last21_s1;      /* S1 of the last 21B frame received (RC ver1 sequence) */
static uint8_t  g_ar_every = 1;   /* reply only to every Nth trigger (1=every) */
static uint8_t  g_ar_skipcnt;

/* staged handshake (simulated RC boot):
 *   stage 0: on 61B conninfo -> send payload A (j: 20B = 68 80 92 10 || AES-ECB(K,seed))
 *   stage 1: on 10B poll     -> reply payload B (h: ver1), S1 = poll-1, outer = poll^0x03
 *            (first g_hs_epoch_n replies use the epoch outer poll^0x03^0x60)
 *   falls back to stage 0 after 40 ms without a poll (so a failed 20B is retried). */
static uint8_t  g_hs_en;
static uint8_t  g_hs_stage;
static uint32_t g_hs_last_us;
static uint8_t  g_hs_buf[252];
static uint16_t g_hs_len;
static uint16_t g_hs_delay_us;
static uint8_t  g_hs_cnt;
static uint8_t  g_hs_epoch_n = 16;
static uint8_t  g_hs_alt = 1;   /* K1: real-RC slot alternation: poll S1%4==1 -> 1B ack, ==3 -> ver1 */

static void handle_packet(void)
{
    static uint8_t payload[252];
    rx_info_t ri;
    const fmt_desc_t *fd = &k_fmt[g_cfg.fmt % (FMT_MAX + 1u)];
    uint16_t cap = fd->has_len ? (uint16_t)sizeof payload : (uint16_t)g_cfg.statlen;

    if (cap > sizeof payload) {
        cap = sizeof payload;
    }
    if (!hw_radio_read(payload, cap, &ri, fd->payload_off, fd->len_off, fd->has_len)) {
        g_stat.pkts_crcerr++;
        return;
    }
    if (ri.crc_ok && ri.plen == 21u) {
        g_last21_s1 = ri.s1;
    }

    if (g_sim_on) { sim_rx(payload, &ri); }

    /* staged handshake (simulated RC boot) */
    if (g_hs_en) {
        uint32_t hnow = hw_time_us();
        if (g_hs_stage == 0u) {
            if (ri.crc_ok && ri.plen == 61u && g_ar_len >= 20u) {
                if (g_ar_delay_us) {
                    while ((int32_t)(hw_time_us() - hnow) < (int32_t)g_ar_delay_us) { }
                }
                g_ar_buf[0] = 0x68u;
                hw_radio_tx(g_ar_buf, g_ar_len, 0u);
                g_hs_stage = 1u;
                g_hs_last_us = hw_time_us();
                g_hs_cnt = 0u;
            }
        } else {
            if (ri.crc_ok && ri.plen == 10u && g_hs_len >= 21u) {
                uint8_t outb = (uint8_t)(payload[0] ^ 0x03u);
                if (g_hs_cnt < g_hs_epoch_n) {
                    outb = (uint8_t)(outb ^ 0x60u);
                }
                uint8_t s1u = (uint8_t)((ri.s1 - 1u) & 0x1Fu);
                uint8_t is_ack = (uint8_t)(g_hs_alt && ((ri.s1 & 3u) == 1u));
                uint16_t dly = g_hs_delay_us;
                if (is_ack) {
                    /* real RC: 1B ack ends at poll_end+335us too -> send ~90us later than a 21B */
                    dly = (uint16_t)(dly + 90u);
                }
                if (dly) {
                    while ((int32_t)(hw_time_us() - hnow) < (int32_t)dly) { }
                }
                if (is_ack) {
                    uint8_t ackb = outb;
                    hw_radio_tx(&ackb, 1u, s1u);
                } else {
                    g_hs_buf[0] = outb;
                    hw_radio_tx(g_hs_buf, g_hs_len, s1u);
                }
                g_hs_last_us = hw_time_us();
                g_hs_cnt++;
            } else if (g_ar_len >= 20u && (int32_t)(hnow - g_hs_last_us) > 40000) {
                /* Fall back to stage 0 only when a stage-0 20B auto-send is
                 * actually configured (H1). In H2 mode (g_ar_len == 0, the
                 * host blind-x'es the 20B), stage 1 must stay armed until
                 * H0: otherwise any 61B still in the air disarms it within
                 * 40 ms and every poll after the hit goes unanswered. */
                g_hs_stage = 0u;
            }
        }
    } else

    /* auto-reply to a 10-byte poll: transmit before any UART work so the
     * frame lands as early as possible inside the modem's RX window. */
    if (g_ar_en && g_ar_len && ri.crc_ok && (g_ar_trig == 0u || ri.plen == g_ar_trig)) {
        uint32_t t0 = hw_time_us();
        uint8_t s1u = 0;
        uint8_t do_tx = 1u;
        if (g_ar_every > 1u) {
            g_ar_skipcnt++;
            if (g_ar_skipcnt >= g_ar_every) {
                g_ar_skipcnt = 0;
            } else {
                do_tx = 0u;
            }
        }
        if (g_ar_s1_mode == 1u) {
            s1u = (uint8_t)((g_last21_s1 + 12u) & 0x1Fu);
        } else if (g_ar_s1_mode == 2u) {
            g_ar_s1_cycle = (uint8_t)((g_ar_s1_cycle + 12u) & 0x1Fu);
            s1u = g_ar_s1_cycle;
        } else if (g_ar_s1_mode == 4u) {
            s1u = (uint8_t)((ri.s1 - 1u) & 0x1Fu);   /* reply = poll S1 - 1 (RC rule) */
        } else if (g_ar_s1_mode >= 3u) {
            s1u = g_ar_s1_val & 0x1Fu;
        }
        if (do_tx && g_ar_delay_us) {
            while ((int32_t)(hw_time_us() - t0) < (int32_t)g_ar_delay_us) {
                /* busy wait: align the reply into the modem's RX window */
            }
        }
        if (do_tx && g_ar_toggle) {
            if (g_ar_len >= 4u) {
                g_ar_buf[0] ^= 0x06u;   /* alternate outer bits1:2 (0x28<->0x2e) */
            }
        } else if (do_tx && g_ar_len >= 4u) {
            g_ar_buf[0] = 0x2Eu;        /* fixed outer, like the 19:49 hit */
        }
        if (do_tx) {
            hw_radio_tx(g_ar_buf, g_ar_len, s1u);
        }
        if (do_tx && g_ar2_delay_us) {
            while ((int32_t)(hw_time_us() - t0) < (int32_t)g_ar2_delay_us) {
                /* busy wait for the second (post-collision) slot */
            }
            if (g_ar_toggle && g_ar_len >= 4u) {
                g_ar_buf[0] ^= 0x06u;
            }
            hw_radio_tx(g_ar_buf, g_ar_len, s1u);
        }
    }

    pkt_meta_t m;
    memset(&m, 0, sizeof m);
    m.ch_idx = g_ch_idx;
    m.rssi = ri.rssi;
    m.mode = g_cfg.mode;
    m.whitening = g_cfg.whitening;
    m.length_byte = ri.length_byte;
    m.crc_rx = (uint16_t)ri.s1;      /* repurposed: S1 header byte */
    m.t_us = hw_time_us();
    m.flags = 0;
    if (ri.crc_ok) {
        m.flags |= PKT_FLAG_CRC_OK;
        g_stat.pkts_ok++;
    } else {
        g_stat.pkts_crcerr++;
    }
    if (fd->has_len) {
        m.flags |= PKT_FLAG_LEN_FIELD;
    }
    if (g_cfg.crc_cfg == 0u) {
        m.flags |= PKT_FLAG_CRC_OFF;
    }
    uint8_t cf = core_classify(payload, ri.plen);
    m.flags |= cf;
    if (g_ch_idx < 8u) {
        g_stat.per_ch[g_ch_idx]++;
    }
    if (cf & PKT_FLAG_PAIR) {
        g_stat.promoted++;
        hw_led_set(2u);                  /* LED2 on: pairing frame captured */
        g_led_off_us = m.t_us + 500000u;
        if (g_auto_lock) {
            /* stay on this channel for 200 ms to catch the response (do_hop
             * honours g_lock_until_us); do NOT set g_lock_ch, which is the
             * permanent manual lock used by the 'l' command */
            g_lock_until_us = m.t_us + 200000u;
        }
    }
    uint32_t n = core_build_pkt(s_rec, &m, payload, ri.plen, 252);
    emit(s_rec, n);

    if (ri.crc_ok) {
        hw_led_set(1u);                  /* LED1 blip */
        g_led_off_us = m.t_us + 2000u;
    }
}

/* ------------------------------------------------------------------ */
/* command interface (one line, ASCII, newline terminated)            */
/* ------------------------------------------------------------------ */
static char s_cmdline[512];
static uint16_t s_cmdlen;

static int parse_dec(const char *s, int *out)
{
    int v = 0;
    if (!*s) {
        return 0;
    }
    while (*s) {
        if (*s < '0' || *s > '9') {
            return 0;
        }
        v = v * 10 + (*s - '0');
        s++;
    }
    *out = v;
    return 1;
}

static int parse_hex8(const char *s, uint32_t *out)
{
    uint32_t v = 0;
    int n = 0;
    while (*s && n < 8) {
        char c = *s++;
        uint32_t d;
        if (c >= '0' && c <= '9') {
            d = (uint32_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            d = (uint32_t)(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            d = (uint32_t)(c - 'A' + 10);
        } else {
            return 0;
        }
        v = (v << 4) | d;
        n++;
    }
    if (n != 8) {
        return 0;
    }
    *out = v;
    return 1;
}

static void cmd_reply(const char *fmt_prefix, int value)
{
    char buf[48];
    uint8_t n = 0;
    while (*fmt_prefix && n < sizeof(buf) - 12) {
        buf[n++] = *fmt_prefix++;
    }
    if (value >= 0) {
        char tmp[12];
        uint8_t t = 0;
        if (value == 0) {
            tmp[t++] = '0';
        }
        while (value > 0 && t < sizeof(tmp)) {
            tmp[t++] = (char)('0' + (value % 10));
            value /= 10;
        }
        while (t) {
            buf[n++] = tmp[--t];
        }
    }
    buf[n] = 0;
    emit_text(buf);
}

static void handle_command(char cmd, const char *arg)
{
    int v = 0;
    switch (cmd) {
    case '?':
        emit_info();
        emit_stat();
        break;
    case 'S':
        emit_stat();
        break;
    case 'Z':
        sim_report();
        break;
    case 'O':
        sim_trace_start();
        break;
    case 'G':
        sim_gpiote_dump();
        break;
        case 'P':
            sim_pair_report();
            break;
        case '5':   /* finish RC calibration now: next 0x60003 gets ack 3 */
            g_cali_force = 1u;
            emit_text("SIMCALI force-finish armed (ack3 on next 0x60003)");
            break;
    case '6': { /* 6<ms>: CRSF 失联 failsafe 超时 (默认 500; 0=关); 6 = 报告 */
        int tv = 0;
        if (arg && parse_dec(arg, &tv) && tv >= 0 && tv <= 60000) {
            g_fs_timeout_ms = (uint16_t)tv;
            g_crsf_last_ok_us = 0u; g_fs_active = 0u;   /* re-arm: 下一帧 CRSF 重新起算 */
        }
        { char b[64]; uint32_t q = 0;
          q = crsf_app_s(b, q, "SIMFS timeout="); q = crsf_app_u(b, q, g_fs_timeout_ms);
          q = crsf_app_s(b, q, " active="); q = crsf_app_u(b, q, g_fs_active);
          b[q] = 0; emit_text(b); }
        break;
    }
    case '7':   /* 7: toggle S11 experiment (mode4: CH12..15 -> S11 2-bit x4) */
        g_s11_exp = (uint8_t)(1u - g_s11_exp);
        g_sim_s13_valid = 0u; sim_update_s13();
        emit_text(g_s11_exp ? "SIMS11 on (CH12-15 -> S11, mode4)" : "SIMS11 off");
        break;
    case '8':   /* 8: toggle 3-pos AUX level mode (mode4 S10 low6) */
        g_aux3pos = (uint8_t)(1u - g_aux3pos);
        g_sim_s13_valid = 0u; sim_update_s13();
        emit_text(g_aux3pos ? "SIMA3P on (mode4 S10 low6 = 3-pos level)" : "SIMA3P off");
        break;
    case '9': { /* 9<8hex>: unused-bit probe (byte 0 -> S12 OR, byte 1 -> S8, byte 2 bit 7 (bit 23) -> S7.7 OR, byte 3 -> S9 OR); 9 alone reports */
        if (arg && *arg) {
            uint32_t v = 0; int ok = 1;
            for (const char *p = arg; *p; p++) {
                char c = *p; uint32_t d;
                if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
                else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
                else { ok = 0; break; }
                v = (v << 4) | d;
            }
            if (ok) { g_extra_bits = v; g_sim_s13_valid = 0u; sim_update_s13(); }
        }
        { char b[64]; uint32_t q = 0;
          q = crsf_app_s(b, q, "SIME9 "); q = crsf_app_hex8(b, q, g_extra_bits);
          b[q] = 0; emit_text(b); }
        break;
    }
    case '3':   /* stick mode 3: Avata2/wa520 (364..1024..1684, S9=0x0c, mode3 button layout) */
        g_sim_mode3 = 1u; sim_m4_latches_reset(); g_sim_s13_valid = 0u; g_sim_auto = 0u; sim_update_s13();
            emit_text("SIMMODE 3 (Avata2/wa520)");
            break;
    case '4':   /* stick mode 4: O3/O4 air unit (192..992..1792, S9=0x12, mode4 layout) */
        g_sim_mode3 = 0u; sim_m4_latches_reset(); g_sim_s13_valid = 0u; g_sim_auto = 0u; sim_update_s13();
            emit_text("SIMMODE 4 (O3/O4 air unit)");
            break;
        case '0':   /* 0: USB soft reboot (stay in app): SYSRESETREQ via AIRCR */
            emit_text("SIMREBOOT");
            { uint32_t t0 = hw_time_us(); while ((uint32_t)(hw_time_us() - t0) < 30000u) { } }
            *(volatile uint32_t *)0xE000ED0Cu = 0x05FA0004u;
            for (;;) { }
            break;
        case '1':   /* 1: USB enter UF2 bootloader: GPREGRET=0x57 (DFU_MAGIC_UF2_RESET) + SYSRESETREQ */
            emit_text("SIMBOOTLOADER");
            { uint32_t t0 = hw_time_us(); while ((uint32_t)(hw_time_us() - t0) < 30000u) { } }
            *(volatile uint32_t *)0x4000051Cu = 0x57u;   /* POWER->GPREGRET */
            *(volatile uint32_t *)0xE000ED0Cu = 0x05FA0004u;
            for (;;) { }
            break;
        case 'i':   /* i<idx>: CRSF channel (0-based) feeding S13 channel_4 = wheel; default 10 (CH11) */
            if (parse_dec(arg, &v) && v >= 0 && v <= 15) {
                g_wheel_idx = (uint8_t)v;
                sim_update_s13();
                cmd_reply("wheel_idx=", v);
            }
            break;
        case 'o':   /* o<ms>: 0x0605 cadence (default 60 ms = real RC; e.g. o30 = 33Hz for smoother UI) */
            if (parse_dec(arg, &v) && v >= 10 && v <= 1000) {
                g_cali_period_us = (uint32_t)v * 1000u;
                cmd_reply("cali_period_ms=", v);
            }
            break;
        case 's':   /* s<ns>: CRSF edge-decoder bit period in ns (default 2500 = 400k) - runtime sweep for P3 */
            if (parse_dec(arg, &v) && v >= 1500 && v <= 4000) {
                g_dec_bit_ns = (uint32_t)v;
                cmd_reply("bit_ns=", v);
            }
            break;
        case 'u':   /* u: reset fr/bad counters (clean bad-rate measurement window) */
            g_sim_frames = 0u; g_sim_badcrc = 0u; g_se_drop = 0u; g_bad_ntx = 0u; g_bad_ftx = 0u; g_ok_ntx = 0u; g_ok_ftx = 0u; g_bad_dump = 0u; g_poll_dump = 0u; g_cre_n = 0u; g_cre_w = 0u;
            cmd_reply("frb_reset=", 1);
            break;
        case 'M':   /* M: toggle CRSF->S13 freeze (diagnostic) */
        g_crsf_freeze = (uint8_t)(1u - g_crsf_freeze);
        emit_text(g_crsf_freeze ? "SIMFREEZE on" : "SIMFREEZE off");
        break;
    case 'F':   /* toggle follow-mode: hop to poll activity-set successor */
        g_sim_follow = (uint8_t)(1u - g_sim_follow);
        if (!g_sim_follow) { g_follow_valid = 0u; }
        emit_text(g_sim_follow ? "SIMFOL on" : "SIMFOL off");
        break;
    case 'W':   /* toggle double-ver1 per poll (extra data frame -> raise recv) */
        g_sim_dbl = (uint8_t)(1u - g_sim_dbl);
        emit_text(g_sim_dbl ? "SIMDBL on" : "SIMDBL off");
        break;
    case 'Q':   /* toggle all-ver1 reply mode (raise recv/signal ratio) */
        g_sim_allver1 = (uint8_t)(1u - g_sim_allver1);
        emit_text(g_sim_allver1 ? "SIMALLV1 on" : "SIMALLV1 off");
        break;
    case 'I':   /* toggle silent listen-only mode: follow polls but never TX (capture REAL RC) */
        g_sim_silent = (uint8_t)(1u - g_sim_silent);
        emit_text(g_sim_silent ? "SIMSIL on (listen only)" : "SIMSIL off");
        break;
    case 'J':   /* toggle s13 low-bit jitter each CRSF frame */
        g_sim_jitter = (uint8_t)(1u - g_sim_jitter);
        emit_text(g_sim_jitter ? "SIMJIT on" : "SIMJIT off");
        break;
    case 'L':   /* L<n>: set sim reply delay (us) for delay tuning */
        if (parse_dec(arg, &v) && v >= 0 && v <= 500) {
            g_sim_dly = (uint16_t)v;
            cmd_reply("sim_dly=", v);
        }
        break;
    case 'V': { /* V<ch>,<val>: inject a CRSF channel value (debug/test) */
        int ch = 0, val = 0;
        if (arg) {
            while (*arg >= '0' && *arg <= '9') { ch = ch * 10 + (*arg - '0'); arg++; }
            if (*arg == ',' || *arg == ':') { arg++; }
            while (*arg >= '0' && *arg <= '9') { val = val * 10 + (*arg - '0'); arg++; }
        }
        if (ch >= 0 && ch < 16) { g_sim_ch[ch] = (uint16_t)val; sim_update_s13(); }
        g_crsf_last_ok_us = 0u; g_fs_active = 0u;   /* 手动注入接管 → 撤掉 failsafe 计时 */
        break;
    }
    case 'N':   /* N: force-start bind (same as CH16>1600 5s); N0: abort */
        if (arg && arg[0] == '0') {
            g_bind_on = 0u; g_sim_stage = 0u; g_sim_stage0_since = hw_time_us();
            sim_cfg_normal(); emit_text("SIMBIND abort");
        } else {
            sim_bind_start(hw_time_us());
        }
        break;
    case 'U': { /* U<32hex sk><8hex base>: set slotkey + sim base, save to flash, apply */
        const char *p = arg;
        uint8_t nsk[16];
        uint32_t bv = 0;
        int i, ok = (p != 0) ? 1 : 0;
        for (i = 0; ok && i < 16; i++) {
            char c1 = p[0], c2 = p[1];
            int hi = (c1 >= '0' && c1 <= '9') ? c1 - '0' : ((c1 >= 'a' && c1 <= 'f') ? c1 - 'a' + 10 : ((c1 >= 'A' && c1 <= 'F') ? c1 - 'A' + 10 : -1));
            int lo = (c2 >= '0' && c2 <= '9') ? c2 - '0' : ((c2 >= 'a' && c2 <= 'f') ? c2 - 'a' + 10 : ((c2 >= 'A' && c2 <= 'F') ? c2 - 'A' + 10 : -1));
            if (hi < 0 || lo < 0) { ok = 0; break; }
            nsk[i] = (uint8_t)((hi << 4) | lo);
            p += 2;
        }
        for (i = 0; ok && i < 8; i++) {
            char c = p[i];
            int v4 = (c >= '0' && c <= '9') ? c - '0' : ((c >= 'a' && c <= 'f') ? c - 'a' + 10 : ((c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1));
            if (v4 < 0) { ok = 0; break; }
            bv = (bv << 4) | (uint32_t)v4;
        }
        if (ok) {
            for (i = 0; i < 16; i++) { g_sim_sk[i] = nsk[i]; }
            g_sim_base[0] = (uint8_t)(bv >> 24); g_sim_base[1] = (uint8_t)(bv >> 16);
            g_sim_base[2] = (uint8_t)(bv >> 8);  g_sim_base[3] = (uint8_t)bv;
            sim_pair_save();
            g_sim_stage = 0u; g_sim_stage0_since = hw_time_us();
            sim_cfg_normal();
            emit_text("SIMUP saved");
        } else {
            emit_text("SIMUP bad arg");
        }
        break;
    }
    case 'r':
        memset(&g_stat, 0, sizeof g_stat);
        cmd_reply("counters reset", -1);
        break;
    case 'w':
        if (parse_dec(arg, &v) && v >= 0 && v <= 63) {
            g_cfg.whitening = (uint8_t)v;
            apply_config();
            cmd_reply("whitening=", v);
        }
        break;
    case 'm':
        if (parse_dec(arg, &v) && v >= 0 && v <= 2) {
            g_cfg.mode = (uint8_t)v;
            apply_config();
            cmd_reply("mode=", v);
        }
        break;
    case 'c':
        if (parse_dec(arg, &v) && v >= 0 && v <= 2) {
            g_cfg.crc_cfg = (uint8_t)v;
            apply_config();
            cmd_reply("crc_cfg=", v);
        }
        break;
    case 'f':
        if (parse_dec(arg, &v) && v >= 0 && v <= (int)FMT_MAX) {
            g_cfg.fmt = (uint8_t)v;
            apply_config();
            cmd_reply("fmt=", v);
        }
        break;
    case 't':
        if (parse_dec(arg, &v) && v >= 1 && v <= 252) {
            g_cfg.statlen = (uint8_t)v;
            apply_config();
            cmd_reply("statlen=", v);
        }
        break;
    case 'd':
        if (parse_dec(arg, &v) && v >= 100 && v <= 20000) {
            g_cfg.dwell_us = (uint16_t)v;
            hw_timer_arm(g_cfg.dwell_us);
            cmd_reply("dwell_us=", v);
        }
        break;
    case 'k':
        if (parse_dec(arg, &v) && v >= 0 && v <= 5) {
            g_table_id = (uint8_t)v;
            g_cfg.n_ch = core_channel_table(g_table_id, g_cfg.ch, 8);
            if (g_ch_idx >= g_cfg.n_ch) {
                g_ch_idx = 0;
            }
            apply_config();
            emit_info();
            cmd_reply("table=", v);
        }
        break;
    case 'l':
        if (parse_dec(arg, &v)) {
            g_lock_ch = (v >= 0 && v < g_cfg.n_ch) ? (uint8_t)v : 0xFF;
            if (g_lock_ch != 0xFF) {
                g_ch_idx = g_lock_ch;
                apply_config();
            }
            cmd_reply("lock_ch=", g_lock_ch == 0xFF ? -1 : (int)g_lock_ch);
        }
        break;
    case 'a':
        if (parse_dec(arg, &v)) {
            g_auto_lock = (v != 0);
            cmd_reply("auto_lock=", g_auto_lock ? 1 : 0);
        }
        break;
    case 'b':   /* b<hex8>: set base (BE ep), real TX PHY (PCNF-B+CRC16+whiten) */
    case 'q':   /* q<hex8>: same but old ctrl PHY (fmt=4, CRC off, no whiten) */
    {
        uint32_t bv;
        if (parse_hex8(arg, &bv)) {
            g_manual = true;
            g_cfg.base0 = bv;
            g_cfg.base1 = bv;
            g_cfg.prefix0 = DJI_PREFIX0;
            g_cfg.prefix1 = DJI_PREFIX1;
            g_cfg.rxaddresses = 0xFFu;
            g_cfg.mode = 1u;
            g_lock_ch = 0xFF;
            if (cmd == 'b') {
                g_cfg.mode = 1u;         /* conninfo/response are 2 Mbps (empirical) */
                g_cfg.fmt = 1u;          /* PCNF-B: LEN+S1, whitening ON */
                g_cfg.crc_cfg = 2u;      /* CRC16 0x11021/0xFFFF/SKIPADDR */
                g_cfg.whitening = 0x40u; /* DATAWHITEIV */
            } else {
                g_cfg.fmt = 4u;
                g_cfg.crc_cfg = 0u;
                g_cfg.whitening = 0xFFu;
            }
            apply_config();
            cmd_reply("base=", (int)(bv & 0x7fffffff));
        }
        break;
    }
    case 'p':   /* p<hex8>: set prefix0 = prefix1 = value (for base/prefix experiments) */
    {
        uint32_t pv;
        if (parse_hex8(arg, &pv)) {
            g_cfg.prefix0 = pv;
            g_cfg.prefix1 = pv;
            apply_config();
            cmd_reply("prefix=", (int)(pv & 0x7fffffff));
        }
        break;
    }
    case 'y':   /* APP_PAIR_STATE: base=0xdadadada, prefix 0x80 (pipe0), mode=3 BLE 1M */
    {
        g_manual = true;
        g_cfg.base0 = 0xdadadadau;
        g_cfg.base1 = 0xdadadadau;
        g_cfg.prefix0 = 0x00000080u;   /* pipe0 prefix byte = 0x80 */
        g_cfg.prefix1 = 0u;
        g_cfg.rxaddresses = 0x01u;     /* pipe0 only */
        g_cfg.mode = 3u;               /* BLE 1Mbit (c818) */
        g_cfg.fmt = 1u;                /* PCNF-B */
        g_cfg.crc_cfg = 2u;            /* CRC16 */
        g_cfg.whitening = 0x40u;
        g_lock_ch = 0xFF;
        apply_config();
        cmd_reply("apppair=", 1);
        break;
    }
    case 'x':   /* x<hexpayload> or x<s1hex>:<hexpayload>  -- TX one frame */
    {
        uint8_t s1 = 0;
        uint8_t buf[252];
        uint16_t n = 0;
        const char *p = arg;
        int hi = -1;

        /* optional "s1:" prefix */
        for (const char *q = arg; *q; q++) {
            if (*q == ':') {
                uint32_t v = 0;
                for (const char *r = arg; r < q; r++) {
                    char c = *r;
                    uint32_t d;
                    if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
                    else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
                    else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
                    else d = 0;
                    v = (v << 4) | d;
                }
                s1 = (uint8_t)v;
                p = q + 1;
                break;
            }
        }
        for (; *p; p++) {
            char c = *p;
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else continue;
            if (hi < 0) {
                hi = d;
            } else {
                if (n < sizeof(buf)) {
                    buf[n++] = (uint8_t)((hi << 4) | d);
                }
                hi = -1;
            }
        }
        if (n == 0) {
            cmd_reply("tx empty len=", 0);
        } else {
            bool ok = hw_radio_tx(buf, n, s1);
            cmd_reply(ok ? "tx ok len=" : "tx FAIL len=", (int)n);
        }
        break;
    }
    case 'j':   /* j[<delay_us>:]<hexpayload>: set auto-reply payload + delay (no arg = disable) */
    {
        uint16_t n = 0;
        uint16_t dly = 0;
        const char *p = arg;
        int hi = -1;
        /* optional "<digits>:" prefix = delay in microseconds */
        const char *q = arg;
        while (*q >= '0' && *q <= '9') {
            q++;
        }
        if (q > arg && *q == ':') {
            uint32_t dv = 0;
            const char *r = arg;
            while (r < q) {
                dv = dv * 10u + (uint32_t)(*r - '0');
                r++;
            }
            dly = (uint16_t)(dv > 65535u ? 65535u : dv);
            p = q + 1;
        }
        for (; *p; p++) {
            char c = *p;
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else continue;
            if (hi < 0) {
                hi = d;
            } else {
                if (n < sizeof(g_ar_buf)) {
                    g_ar_buf[n++] = (uint8_t)((hi << 4) | d);
                }
                hi = -1;
            }
        }
        g_ar_len = n;
        g_ar_delay_us = dly;
        g_ar_en = (n > 0) ? 1u : 0u;
        cmd_reply("autoreply=", (int)n);
        break;
    }
    case 'e':   /* e<delay_us>: second auto-reply TX at this delay from the poll (0 = off) */
        if (parse_dec(arg, &v) && v >= 0 && v <= 3000) {
            g_ar2_delay_us = (uint16_t)v;
            cmd_reply("ar2=", v);
        }
        break;
    case 'g':   /* g<len>: auto-reply trigger frame length (0 = any, default 10) */
        if (parse_dec(arg, &v) && v >= 0 && v <= 252) {
            g_ar_trig = (uint16_t)v;
            cmd_reply("trigger_len=", v);
        }
        break;
    case 'T':   /* T<n>: outer byte mode: 1 = alternate 0x28/0x2e, 0 = fixed 0x2e */
        if (parse_dec(arg, &v) && (v == 0 || v == 1)) {
            g_ar_toggle = (uint8_t)v;
            cmd_reply("toggle=", v);
        }
        break;
    case 'z':   /* z<mode>: auto-reply S1: 0=fixed0, 1=auto(last21+12), 2=cycle(+12), 4=poll-1, 3..34=fixed(v-3) */
        if (parse_dec(arg, &v) && v >= 0 && v <= 34) {
            if (v == 0) {
                g_ar_s1_mode = 0u;
            } else if (v == 1) {
                g_ar_s1_mode = 1u;
            } else if (v == 2) {
                g_ar_s1_mode = 2u;
            } else if (v == 4) {
                g_ar_s1_mode = 4u;
            } else {
                g_ar_s1_mode = 3u;
                g_ar_s1_val = (uint8_t)(v - 3);
            }
            cmd_reply("ar_s1=", v);
        }
        break;
    case 'n':   /* n<k>: auto-reply only to every k-th trigger (1=every, 2=every other) */
        if (parse_dec(arg, &v) && v >= 1 && v <= 16) {
            g_ar_every = (uint8_t)v;
            g_ar_skipcnt = 0;
            cmd_reply("ar_every=", v);
        }
        break;
    case 'h':   /* h[<delay_us>:]<hex>: staged-handshake ver1 payload (stage 2, for 10B polls) */
    {
        uint16_t n = 0;
        uint16_t dly = 0;
        const char *p = arg;
        int hi = -1;
        const char *q = arg;
        while (*q >= '0' && *q <= '9') {
            q++;
        }
        if (q > arg && *q == ':') {
            uint32_t dv = 0;
            const char *r = arg;
            while (r < q) {
                dv = dv * 10u + (uint32_t)(*r - '0');
                r++;
            }
            dly = (uint16_t)(dv > 65535u ? 65535u : dv);
            p = q + 1;
        }
        for (; *p; p++) {
            char c = *p;
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else continue;
            if (hi < 0) {
                hi = d;
            } else {
                if (n < sizeof(g_hs_buf)) {
                    g_hs_buf[n++] = (uint8_t)((hi << 4) | d);
                }
                hi = -1;
            }
        }
        g_hs_len = n;
        g_hs_delay_us = dly;
        cmd_reply("hs_payload=", (int)n);
        break;
    }
    case 'K':   /* K<0|1>: stage1 slot alternation (1B ack on poll S1%4==1, ver1 on S1%4==3) */
        if (parse_dec(arg, &v) && (v == 0 || v == 1)) {
            g_hs_alt = (uint8_t)v;
            cmd_reply("hs_alt=", v);
        }
        break;
    case 'H':   /* H<0|1|2>: staged handshake: 1=enable (wait 61B->20B), 2=enable in stage1 (10B->ver1 armed), 0=off */
        if (parse_dec(arg, &v) && (v == 0 || v == 1 || v == 2)) {
            g_hs_en = (uint8_t)(v != 0);
            g_hs_stage = (v == 2) ? 1u : 0u;
            g_hs_last_us = hw_time_us();
            g_hs_cnt = 0u;
            cmd_reply("hs=", v);
        }
        break;
    case 'A':
        g_manual = false;
        cmd_reply("sweep=", 1);
        break;
    case 'R':
        apply_config();
        cmd_reply("radio re-armed", -1);
        break;
    case 'v':
        cmd_reply("fw=hs2", -1);
        break;
    case 'D':   /* pin-level CRSF diagnostic on D0/P0.02 */
        crsf_diag();
        break;
    case 'Y':   /* edge interval capture on D0 (4 ms window, us) */
        crsf_edgecap();
        break;
    case 'X':   /* hex dump of raw bytes captured on last UARTE error */
        crsf_dump_raw();
        break;
    case 'B':   /* B<baud>: set UARTE1 baudrate (e.g. B115200) and reset counters */
        if (parse_dec(arg, &v) && v > 0) {
            crsf_set_baud((uint32_t)v);
            cmd_reply("baud=", v);
        }
        break;
    case 'E':   /* edge timing on D0/P0.02 (60 ms window) */
        crsf_timing();
        break;
    case 'C':   /* CRSF monitor: C1 = on (UARTE1 D0), C0 = off, C = report */
        if (arg[0] == '1') {
            crsf_hw_init();
            crsf_set_baud(420000u);
            s_crsf_on = 1u;
            g_crsf_src = 1u;
            g_crsf_last_ok = s_crsf_ok;
            g_crsf_src_t0 = hw_time_us() + 500000u;
            sim_edge_stop();
            s_crsf_last_report_us = hw_time_us();
            cmd_reply("crsf_src=", 1);
        } else if (arg[0] == '0') {
            s_crsf_on = 0u;
            U1_ENABLE = 0u;
            g_crsf_src = 0u;
            g_crsf_last_ok = 0u;
            sim_edge_start();
            cmd_reply("crsf_src=", 0);
        } else {
            crsf_report();
        }
        break;
    default:
        break;
    }
}


static void sim_gpiote_dump(void)
{
    char b[124];
    uint32_t p = 0;
    /* re-write the GPIOTE config (diagnostic: was it lost?): Event, PSEL=2, POLARITY=Toggle */
    GPIOTE_CONFIG0_ = 0x00030201u;
    GPIOTE_EV_IN0 = 0;
    GPIOTE_INTENSET_ = 1u;
    p = crsf_app_s(b, p, "GPIOTE cf="); p = crsf_app_hex8(b, p, GPIOTE_CONFIG0_);
    p = crsf_app_s(b, p, " ie=");   p = crsf_app_hex8(b, p, GPIOTE_INTENSET_);
    p = crsf_app_s(b, p, " ev=");   p = crsf_app_hex8(b, p, GPIOTE_EV_IN0);
    p = crsf_app_s(b, p, " iser="); p = crsf_app_hex8(b, p, NVIC_ISER);
    p = crsf_app_s(b, p, " prio="); p = crsf_app_u(b, p, *(volatile uint32_t *)(0xE000E400u + 4u * 6u) & 0xFFu);
    p = crsf_app_s(b, p, " ei=");   p = crsf_app_u(b, p, g_se_irq);
    p = crsf_app_s(b, p, " ek=");   p = crsf_app_u(b, p, g_dec_k);
    p = crsf_app_s(b, p, " ea=");   p = crsf_app_u(b, p, g_dec_anch);
    b[p] = 0;
    emit_text(b);
}

/* ---- sim_start: boot-time config (same as the working PC sequence) ---- */
static void sim_start(void)
{
    crypto_init();
    handle_command('r', "");
    handle_command('j', "");
    handle_command('H', "0");
    handle_command('d', "1500");
    handle_command('l', "99");
    handle_command('K', "1");

    sim_pair_load();
    sim_c2_load();
    {
        char hb[9];
        for (int i = 0; i < 4; i++) { hb[2*i] = "0123456789abcdef"[(g_sim_base[i] >> 4) & 0xF]; hb[2*i+1] = "0123456789abcdef"[g_sim_base[i] & 0xF]; }
        hb[8] = 0;
        handle_command('b', hb);
    }

    for (int i = 0; i < 16; i++) { g_sim_ch[i] = 992u; }
    g_sim_ch[8] = 992u;   /* CH9 / idx8 (pause-RTH); the wheel uses idx10 (CH11) by default */
    g_sim_s13_valid = 0u;
    sim_update_s13();

    /* CRSF input: DJI S.Port 115200-inverted via GPIOTE edge decoder.
       (nRF52840 UARTE has no 420000 setting, so ELRS standard 420000 would need
        a software edge decoder; not enabled here.) */
    sim_edge_start();
    g_sync_pat = 0x0EF4C4D1u;   /* UART cells of EE 19 16 (edge decoder) */
    g_crsf_src = 0u;
    g_crsf_last_ok = 0u;
    g_crsf_src_t0 = 0u;
    g_sim_on = 1u;
    g_sim_stage = 0u;
    g_sim_stage0_since = hw_time_us() - 200000u;
    sim_report();
}

static void poll_commands(void)
{
    int b;
    while ((b = hw_uart_read_byte()) >= 0 || (b = usb_cdc_read_byte()) >= 0) {
        char c = (char)b;
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            if (s_cmdlen) {
                handle_command(s_cmdline[0], &s_cmdline[1]);
                s_cmdlen = 0;
            }
            continue;
        }
        if (s_cmdlen < sizeof(s_cmdline) - 1u) {
            s_cmdline[s_cmdlen++] = c;
            s_cmdline[s_cmdlen] = 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/* main                                                               */
/* ------------------------------------------------------------------ */
static void config_defaults(void)
{
    memset(&g_cfg, 0, sizeof g_cfg);
    memset(&g_stat, 0, sizeof g_stat);
    g_table_id = 0;
    g_cfg.n_ch = core_channel_table(0, g_cfg.ch, 8);   /* 2402..2408 + 2468..2474 */
    g_cfg.mode = 0;                    /* NRF_1Mbit */
    g_cfg.whitening = 2;               /* DJI profile default (rc-phy-rev 8.1) */
    g_cfg.crc_cfg = 2;                 /* CRC-16/CCITT-FALSE */
    g_cfg.fmt = 1;                     /* see k_fmt[] */
    g_cfg.statlen = 61;
    g_cfg.maxlen = 252;
    g_cfg.dwell_us = DEFAULT_DWELL_US;
    g_cfg.base0 = DJI_BASE0;
    g_cfg.base1 = DJI_BASE1;
    g_cfg.prefix0 = DJI_PREFIX0;
    g_cfg.prefix1 = DJI_PREFIX1;
    g_cfg.rxaddresses = 0xFF;          /* all 8 logical pipes */
    g_ch_idx = 0;
    g_auto_lock = true;
    g_lock_ch = 0xFF;
    g_lock_until_us = 0;
    g_last_stat_us = 0;
    g_led_off_us = 0;
}

/* debug: send "tag=XXXXXXXX\n" (hex value) over the blocking UART path */
static void dbg_kv(const char *tag, uint32_t v)
{
    char buf[32];
    uint32_t p = 0;
    while (*tag && p < 20u) {
        buf[p++] = *tag++;
    }
    buf[p++] = '=';
    for (int k = 7; k >= 0; k--) {
        buf[p++] = "0123456789abcdef"[(v >> (k * 4)) & 0xFu];
    }
    buf[p++] = '\n';
    hw_uart_write((const uint8_t *)buf, p);
}

/* Setup + one iteration of the main loop are separate functions so that the
 * host simulator (sim/) can drive exactly the same code without a radio. */
void sniffer_setup(void)
{
    /* boot probes: RAM strings sent blocking (EasyDMA cannot read flash) */
    static char k_probe1[] = "S1:init-ok\r\n";
    static char k_probe2[] = "S2:setup-ok\r\n";

    config_defaults();
    hw_init(&g_cfg);
    hw_uart_write((const uint8_t *)k_probe1, sizeof(k_probe1) - 1u);
    hw_radio_set_freq(g_cfg.ch[0]);
    hw_radio_rx_start();
    hw_timer_arm(g_cfg.dwell_us);

    /* boot marker: 2 quick green blinks, so the "is it alive" question has
     * an answer even without a UART probe */
    for (uint32_t i = 0; i < 2u; i++) {
        hw_led_set(1u);
        for (volatile uint32_t d = 0; d < 300000u; d++) { }
        hw_led_set(0u);
        for (volatile uint32_t d = 0; d < 300000u; d++) { }
    }

    emit_info();
    emit_text("nRF52840 DJI-2.4G ESB sniffer v1.0 ready");
    hw_uart_write((const uint8_t *)k_probe2, sizeof(k_probe2) - 1u);
    /* main loop drains with hw_uart_poll(); do not flush here (~1.27s stall). */
}

static uint32_t g_ph_max[6];
static uint32_t g_ph_prev;

void sniffer_iterate(void)
{
    {
        static uint32_t s_sweep_idx;
        static uint32_t s_next_sweep_us;
        static uint32_t s_adr_base, s_crce_base;
        uint32_t ev = hw_events_take();

        if (ev & HW_EV_CRC_ERR) {
            uint8_t rb[20]; uint16_t rn = hw_rx_snapshot(rb, 20u);
            uint8_t w = g_cre_w;
            uint32_t tn = hw_time_us();
            g_cre_n++;
            g_cre_rel[w] = tn - g_follow_last;
            g_cre_dt[w] = (uint16_t)((tn - g_cre_lastt) > 60000u ? 60000u : (tn - g_cre_lastt));
            g_cre_lastt = tn;
            g_cre_f[w] = (uint8_t)hw_radio_reg(3);
            g_cre_c0[w] = g_follow_valid ? g_fcand[0] : 0xFFu;
            g_cre_len[w] = rb[0]; g_cre_s1[w] = rb[1];
            { uint32_t tg = tn - g_last_txend_us; g_cre_txg[w] = (uint16_t)(tg > 60000u ? 60000u : tg); }
            { int q; for (q = 0; q < 10; q++) { g_cre_b[w][q] = (q + 2 < (int)rn) ? rb[q + 2] : 0u; } }
            g_cre_w = (uint8_t)((w + 1u) & 7u);
        }

        /* ---- sweep 11: find the right base + mode by ADDRESS MATCH ----
         * Address matching is independent of whitening (whitening excludes the
         * preamble and address), so sweep base/mode only and watch 'adr'.
         * bases: ep1 BE (ep1 "64 69 bf 48" -> 0x6469bf48), ep0 BE ("77 03 d8 57"
         * -> 0x7703d857), the LE forms, and 0.
         * modes: 1 (2M, APP_GFSK_STATE) and 3 (BLE 1M, APP_PAIR_STATE).
         * fmt=1 (PCNF-B), CRC16, whitening 0x40, hop 8 channels, 2 s each. */
        if (!g_manual && (int32_t)(hw_time_us() - s_next_sweep_us) >= 0) {
            static const uint32_t k_bases[5] = {
                0x6469bf48u, 0x7703d857u, 0x48bf6964u, 0x57d80377u, 0u
            };
            static const uint8_t k_modes[2] = { 1u, 3u };
            if (s_sweep_idx) {
                uint32_t a = hw_addr_events();
                uint32_t c = hw_crc_errors();
                dbg_kv("done", s_sweep_idx);
                dbg_kv("ok", g_stat.pkts_ok);
                dbg_kv("err", g_stat.pkts_crcerr);
                dbg_kv("adr", a - s_adr_base);
                dbg_kv("crce", c - s_crce_base);
                s_adr_base = a;
                s_crce_base = c;
            }
            s_sweep_idx = (s_sweep_idx % 10u) + 1u;
            {
                uint32_t k = s_sweep_idx - 1u;
                uint32_t bi = k % 5u;
                uint32_t mi = k / 5u;
                g_cfg.mode = k_modes[mi];
                g_cfg.crc_cfg = 2u;
                g_cfg.base0 = k_bases[bi];
                g_cfg.base1 = k_bases[bi];
                g_cfg.prefix0 = DJI_PREFIX0;
                g_cfg.prefix1 = DJI_PREFIX1;
                g_cfg.rxaddresses = 0xFFu;
                g_cfg.fmt = 1u;
                g_cfg.whitening = 0x40u;
                g_lock_ch = 0xFF;
                g_ch_idx = 0;
                apply_config();
                g_stat.pkts_ok = 0;
                g_stat.pkts_crcerr = 0;
                dbg_kv("cfg", (bi << 8) | mi);
            }
            s_next_sweep_us = hw_time_us() + 2000000u;
        }

        if (ev & HW_EV_END) {
            handle_packet();
            if (ev & HW_EV_DWELL) {
                do_hop();
            } else {
                hw_radio_rx_start();       /* same channel: catch the ACK */
            }
        } else if (ev & HW_EV_DWELL) {
            do_hop();
        } else if (ev & HW_EV_DISABLED) {
            if (hw_radio_disabled()) {
                hw_radio_rx_start();
            }
        } else if (hw_radio_disabled()) {
            /* defensive: if the radio ever parks in DISABLED (missed event),
             * restart it instead of sitting there deaf */
            hw_radio_rx_start();
        }

        /* serve the radio event FIRST: CRSF edge-decode work (sim_poll) is done
         * after it so it can never delay the poll reply (stick_proc 45->10Hz). */
        poll_commands();
        crsf_monitor_poll();
        sim_poll();

        /* drain the UART *after* the radio event has been served: the record
         * emitted by handle_packet must not delay the next poll's auto-reply */
        hw_uart_poll();
        sim_trace_poll(hw_time_us());

        /* periodic counters (1 Hz) */
        uint32_t now = hw_time_us();
        if ((int32_t)(now - g_last_stat_us) >= 1000000) {
            g_last_stat_us = now;
            emit_stat();
            if (g_led_off_us && (int32_t)(now - g_led_off_us) > 0) {
                hw_led_set(0);
                g_led_off_us = 0;
            }
        }
    }
}

#ifdef SIM_BUILD
/* Host test hooks; target build does not see them. */
void sniffer_test_sim_start(void) { sim_start(); }
void sniffer_test_command(char c, const char *arg) { handle_command(c, arg); }
void sniffer_test_sim_poll(void) { sim_poll(); }
uint32_t sniffer_test_crsf_feed(const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) { crsf_feed_byte(data[i]); }
    return s_crsf_ok;
}
uint32_t sniffer_test_crsf_ok(void) { return s_crsf_ok; }
int sniffer_test_crsf_src(void) { return (int)g_crsf_src; }
int sniffer_test_dec_on(void) { return (int)g_dec_on; }
uint16_t sniffer_test_sim_ch(int i) { return (i >= 0 && i < 16) ? g_sim_ch[i] : 0u; }
uint16_t sniffer_test_crsf_ch(int i) { return (i >= 0 && i < 16) ? s_crsf_ch[i] : 0u; }
void sniffer_test_set_ch(int i, uint16_t v) { if (i >= 0 && i < 16) { g_sim_ch[i] = v; } }
void sniffer_test_buttons_at(uint32_t now_ms) { sim_m4_buttons_update(now_ms); }
void sniffer_test_update_s13(void) { sim_update_s13(); }
uint8_t sniffer_test_s13(int i) { return (i >= 0 && i < 13) ? g_sim_s13[i] : 0u; }
int sniffer_test_fs_active(void) { return (int)g_fs_active; }
uint16_t sniffer_test_fs_timeout_ms(void) { return g_fs_timeout_ms; }
uint32_t sniffer_test_crsf_last_us(void) { return g_crsf_last_ok_us; }
int sniffer_test_s11_exp(void) { return (int)g_s11_exp; }
int sniffer_test_aux3pos(void) { return (int)g_aux3pos; }
#endif

#ifndef SIM_BUILD
int main(void)
{
    sniffer_setup();
    sim_start();
    for (;;) {
        sniffer_iterate();
    }
}
#endif
