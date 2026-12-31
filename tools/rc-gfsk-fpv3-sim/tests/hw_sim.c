/* hw_sim.c -- host mock of hw.h so the firmware's state machine + record
 * encoder can be exercised on a PC without an nRF52840. It is shared by the
 * tests under tools/rc-gfsk-fpv3-sim/tests/; the sim_* frame/capture hooks
 * are supplied by each test file.
 *
 * Behaviour:
 *   * hw_uart_write()  -> bytes go to a capture buffer (written to stdout or a
 *                         file by sim_main.c)
 *   * the RADIO mock delivers one queued "on-air packet" per hw_radio_rx_start()
 *   * hw_time_us() advances by a fixed step per event so timestamps are sane
 *
 * The point is to prove that the same C code that runs on the target produces
 * a byte stream the Python decoder accepts.
 */
#include "hw.h"
#include "sniffer_core.h"

#include <stdio.h>
#include <string.h>

#include "sim.h"        /* frame queue + capture buffer shared with sim_main.c */

static radio_cfg_t s_cfg;
static uint8_t     s_rx_buf[RADIO_BUF_SIZE];
static rx_info_t   s_last;
static bool        s_have_last;
static uint32_t    s_events;
static uint32_t    s_now_us;
static uint8_t     s_rxbytes[64];
static int         s_rxn;

/* ------------------------------------------------------------------ */
void hw_init(const radio_cfg_t *cfg)
{
    s_cfg = *cfg;
    s_now_us = 1000;
    /* NB: the frame queue is owned by the test file and must survive hw_init() */
}

void hw_radio_apply(const radio_cfg_t *cfg)
{
    s_cfg = *cfg;
}

void hw_radio_set_freq(uint8_t freq)
{
    sim_note_freq(freq);
}

void hw_radio_set_whitening(uint8_t iv)
{
    s_cfg.whitening = iv;
}

void hw_radio_rx_start(void)
{
    sim_frame_t f;
    s_events &= ~HW_EV_END;
    if (!sim_next_frame(&f)) {
        /* no traffic: emulate a dwell timeout so the state machine hops */
        s_now_us += s_cfg.dwell_us;
        s_events |= HW_EV_DWELL;
        return;
    }
    /* lay the frame out the way the real RADIO would for format f1:
     *   buf[0] = LENGTH, buf[1] = S1, buf[2..] = payload, then CRC */
    uint16_t plen = f.plen;
    memset(s_rx_buf, 0, sizeof s_rx_buf);
    s_rx_buf[0] = (uint8_t)plen;      /* LENGTH  */
    s_rx_buf[1] = 0;                  /* S1 (5 bits) */
    memcpy(&s_rx_buf[2], f.payload, plen);
    s_rx_buf[2 + plen] = (uint8_t)(f.crc & 0xFF);
    s_rx_buf[3 + plen] = (uint8_t)(f.crc >> 8);

    s_last.plen = plen;
    s_last.length_byte = (uint8_t)plen;
    s_last.crc_rx = f.crc;
    s_last.rssi = f.rssi;
    s_last.crc_ok = f.crc_ok;
    s_have_last = true;
    s_now_us += 700;               /* one packet = ~700 us at 1 Mbps */
    s_events |= HW_EV_END;
}

void hw_radio_stop(void)
{
    s_events &= ~HW_EV_DISABLED;
}

bool hw_radio_disabled(void)
{
    return (s_events & HW_EV_END) == 0;      /* "idle" after a packet is read */
}

bool hw_radio_busy(void)
{
    return false;
}

uint32_t hw_events_take(void)
{
    uint32_t ev = s_events;
    s_events = 0;
    return ev;
}

bool hw_radio_read(uint8_t *payload, uint16_t cap, rx_info_t *out,
                   uint8_t payload_off, uint8_t len_off, bool has_len)
{
    (void)len_off;
    (void)has_len;
    if (!s_have_last) {
        return false;
    }
    uint16_t plen = s_last.plen;
    if (plen > cap) {
        plen = cap;
    }
    memcpy(payload, &s_rx_buf[payload_off], plen);
    *out = s_last;
    out->plen = plen;
    s_have_last = false;
    return true;
}

uint32_t hw_time_us(void)
{
    s_now_us += 3;
    return s_now_us;
}

void hw_timer_arm(uint32_t us_from_now)
{
    (void)us_from_now;
}

void hw_delay_us(uint32_t us)
{
    s_now_us += us;
}

void hw_led_set(uint8_t mask)
{
    sim_note_led(mask);
}

void hw_uart_write(const uint8_t *data, uint32_t len)
{
    sim_capture_write(data, len);
}

void hw_uart_poll(void)
{
}

int hw_uart_read_byte(void)
{
    if (s_rxn > 0) {
        int b = s_rxbytes[0];
        memmove(s_rxbytes, s_rxbytes + 1, (size_t)(--s_rxn));
        return b;
    }
    return -1;
}

/* Current firmware APIs added after this host harness was first written.
 * Keep the mock link-compatible without pretending to be radio hardware. */
uint32_t hw_addr_events(void) { return 0u; }
uint32_t hw_crc_errors(void) { return 0u; }

bool hw_radio_tx(const uint8_t *payload, uint16_t plen, uint8_t s1)
{
    (void)payload; (void)plen; (void)s1;
    s_now_us += 700u;
    return true;
}

uint32_t hw_radio_state(void) { return 0u; }
uint32_t hw_radio_reg(int which) { (void)which; return 0u; }
void hw_rssi_start(void) { }
bool hw_rssi_take(uint8_t *raw) { (void)raw; return false; }

void hw_uart_send_blocking(const uint8_t *data, uint32_t len)
{
    sim_capture_write(data, len);
}

void hw_uart_flush_blocking(void) { }

uint16_t hw_rx_snapshot(uint8_t *out, uint16_t cap)
{
    (void)out; (void)cap;
    return 0u;
}
