/* usb_cdc.c -- bare-metal USB CDC-ACM virtual COM port on nRF52840 (USBD).
 *
 * No SDK / no SoftDevice: direct register access to the on-chip USB device
 * controller (USBD, PS 6.35).  Exposes a standard CDC-ACM interface:
 *   interface 0: CDC Communication (class 02/02/01) + interrupt IN EP 0x81
 *   interface 1: CDC Data          (class 0A/00/00) + bulk IN 0x82, OUT 0x02
 * so Windows/Linux bind it as a virtual serial port ("USB 串行设备 (COMx)").
 *
 * Data path:
 *   usb_cdc_write()   <- called from hw_uart_write() in the main loop
 *   usb_cdc_poll()    <- called from hw_uart_poll() in the main loop
 *   USBD_IRQHandler() <- EP0 enumeration + bulk endpoint events
 *
 * The UART keeps working exactly as before; USB is an additional, parallel
 * output channel (and its bulk OUT is an additional command input).
 */
#include <stdint.h>
#include <stdbool.h>
#include "nrf52840.h"
#include "usb_cdc.h"

/* ===================================================================== */
/* USBD register map (base 0x40027000, nRF52840 PS 6.35.11)              */
/* ===================================================================== */
#define USBD_BASE 0x40027000u
#define UD_REG(off) REG32(USBD_BASE + (off))

#define UD_TASKS_STARTEPIN(n)  UD_REG(0x004u + 4u * (n))
#define UD_TASKS_STARTEPOUT(n) UD_REG(0x028u + 4u * (n))
#define UD_TASKS_EP0RCVOUT     UD_REG(0x04Cu)
#define UD_TASKS_EP0STATUS     UD_REG(0x050u)
#define UD_TASKS_EP0STALL      UD_REG(0x054u)

#define UD_EVENTS_USBRESET     UD_REG(0x100u)
#define UD_EVENTS_STARTED      UD_REG(0x104u)
#define UD_EVENTS_ENDEPIN(n)   UD_REG(0x108u + 4u * (n))
#define UD_EVENTS_EP0DATADONE  UD_REG(0x128u)
#define UD_EVENTS_ENDEPOUT(n)  UD_REG(0x130u + 4u * (n))
#define UD_EVENTS_USBEVENT     UD_REG(0x158u)
#define UD_EVENTS_EP0SETUP     UD_REG(0x15Cu)
#define UD_EVENTS_EPDATA       UD_REG(0x160u)

#define UD_INTEN               UD_REG(0x300u)
#define UD_INTENSET            UD_REG(0x304u)
#define UD_INTENCLR            UD_REG(0x308u)
#define UD_EVENTCAUSE          UD_REG(0x400u)
#define UD_EPSTATUS            UD_REG(0x468u)
#define UD_EPDATASTATUS        UD_REG(0x46Cu)
#define UD_USBADDR             UD_REG(0x470u)
#define UD_BMREQUESTTYPE       UD_REG(0x480u)
#define UD_BREQUEST            UD_REG(0x484u)
#define UD_WVALUEL             UD_REG(0x488u)
#define UD_WVALUEH             UD_REG(0x48Cu)
#define UD_WINDEXL             UD_REG(0x490u)
#define UD_WINDEXH             UD_REG(0x494u)
#define UD_WLENGTHL            UD_REG(0x498u)
#define UD_WLENGTHH            UD_REG(0x49Cu)
#define UD_SIZE_EPOUT(n)       UD_REG(0x4A0u + 4u * (n))
#define UD_ENABLE              UD_REG(0x500u)
#define UD_USBPULLUP           UD_REG(0x504u)
#define UD_DTOGGLE             UD_REG(0x50Cu)
#define UD_EPINEN              UD_REG(0x510u)
#define UD_EPOUTEN             UD_REG(0x514u)
#define UD_EPSTALL             UD_REG(0x518u)
#define UD_LOWPOWER            UD_REG(0x52Cu)
#define UD_EPIN_PTR(n)         UD_REG(0x600u + 0x14u * (n))
#define UD_EPIN_MAXCNT(n)      UD_REG(0x604u + 0x14u * (n))
#define UD_EPIN_AMOUNT(n)      UD_REG(0x608u + 0x14u * (n))
#define UD_EPOUT_PTR(n)        UD_REG(0x700u + 0x14u * (n))
#define UD_EPOUT_MAXCNT(n)     UD_REG(0x704u + 0x14u * (n))
#define UD_EPOUT_AMOUNT(n)     UD_REG(0x708u + 0x14u * (n))

/* POWER (0x40000000) VBUS events, see PS 5.3.7 */
#define PW_EVENTS_USBDETECTED  REG32(0x4000011Cu)
#define PW_EVENTS_USBREMOVED   REG32(0x40000120u)
#define PW_EVENTS_USBPWRRDY    REG32(0x40000124u)
#define PW_USBREGSTATUS        REG32(0x40000438u)

/* interrupt bits */
#define UD_INT_USBRESET        (1u << 0)
#define UD_INT_EP0DATADONE     (1u << 10)
#define UD_INT_ENDEPIN0        (1u << 2)
#define UD_INT_ENDEPIN2        (1u << 4)
#define UD_INT_ENDEPOUT0       (1u << 12)
#define UD_INT_ENDEPOUT2       (1u << 14)
#define UD_INT_USBEVENT        (1u << 22)
#define UD_INT_EP0SETUP        (1u << 23)
#define UD_INT_EPDATA          (1u << 24)

#define UD_INT_ALL_USED  (UD_INT_USBRESET | UD_INT_EP0DATADONE | UD_INT_ENDEPOUT0 | \
                          UD_INT_USBEVENT | UD_INT_EP0SETUP | UD_INT_EPDATA | \
                          UD_INT_ENDEPIN0 | UD_INT_ENDEPIN2 | UD_INT_ENDEPOUT2)

#define UD_IRQNUM 39u

/* 2026-12-28: per-event USBD ISR logging is OFF by default.
 * The old `U:epd` line was printed on EVERY bulk-IN completion; that queued bytes
 * into the USB TX ring again -> self-sustaining flood (~160 KB/s measured),
 * plus ISR/main-loop TX-ring races (audit F2); the host WriteFile to bulk OUT
 * eventually timed out (Windows error 121) and only a replug recovered.
 * Set USB_ISR_LOG=1 only while debugging. */
#ifndef USB_ISR_LOG
#define USB_ISR_LOG 0
#endif

/* nRF52840 USBD errata 199 ("USBD cannot receive tasks during DMA"): while an EasyDMA
 * transfer is in progress the controller may drop an incoming SETUP/IN/OUT token.
 * Latch the undocumented DMA-in-progress test register around the transfer, exactly as
 * nrfx_usbd / TinyUSB do; clear it when the END event arrives. */
#define UD_ERRATA199 REG32(0x40027C1Cu)
static inline void ud_dma_go(volatile uint32_t *task)
{
    UD_ERRATA199 = 0x82u;
    *task = 1;
}

/* USBD endpoint numbers we use */
#define EP_NOTIF_IN   1u   /* 0x81 interrupt IN (CDC notification, not used) */
#define EP_DATA_IN    2u   /* 0x82 bulk IN  */
#define EP_DATA_OUT   2u   /* 0x02 bulk OUT */

/* ===================================================================== */
/* descriptors                                                           */
/* ===================================================================== */
static const uint8_t k_dev_desc[18] = {
    18, 0x01,             /* bLength, DEVICE */
    0x00, 0x02,           /* bcdUSB 2.00 */
    0xEF, 0x02, 0x01,     /* class: IAD (misc), common, IAD */
    64,                   /* bMaxPacketSize0 */
    0x86, 0x28,           /* idVendor  0x2886 */
    0x46, 0x80,           /* idProduct 0x8046 (CDC-ACM; 0x8045 is the UF2 bootloader) */
    0x00, 0x01,           /* bcdDevice 1.00 */
    1, 2, 0,              /* iManufacturer, iProduct, iSerialNumber */
    1                     /* bNumConfigurations */
};

/* 75 bytes: config + IAD + CDC comm iface + CDC data iface */
static const uint8_t k_cfg_desc[] = {
    /* Configuration descriptor (9) */
    9, 0x02, 75, 0,       /* wTotalLength = 75 */
    2,                    /* bNumInterfaces */
    1,                    /* bConfigurationValue */
    0,                    /* iConfiguration */
    0x80,                 /* bmAttributes: bus powered */
    0x32,                 /* bMaxPower: 100 mA */

    /* Interface Association Descriptor (8) */
    8, 0x0B, 0, 2, 0x02, 0x02, 0x01, 0,

    /* Interface 0: CDC Communication (9) */
    9, 0x04, 0, 0, 1, 0x02, 0x02, 0x01, 0,
    /* CDC Header (5) */
    5, 0x24, 0x00, 0x10, 0x01,
    /* CDC Call Management (5) */
    5, 0x24, 0x01, 0x00, 0x01,
    /* CDC ACM (4) */
    4, 0x24, 0x02, 0x02,
    /* CDC Union (5) */
    5, 0x24, 0x06, 0x00, 0x01,
    /* EP 0x81: interrupt IN, 16 bytes, 16 ms */
    7, 0x05, 0x81, 0x03, 0x10, 0x00, 0x10,

    /* Interface 1: CDC Data (9) */
    9, 0x04, 1, 0, 2, 0x0A, 0x00, 0x00, 0,
    /* EP 0x82: bulk IN 64 */
    7, 0x05, 0x82, 0x02, 64, 0, 0,
    /* EP 0x02: bulk OUT 64 */
    7, 0x05, 0x02, 0x02, 64, 0, 0,
};

static const char k_str_mfr[]  = "Daxiong";
static const char k_str_prod[] = "XIAO nRF52840 CDC";

/* ===================================================================== */
/* state                                                                 */
/* ===================================================================== */
#define USBTX_RING_SIZE 8192u
static uint8_t           s_tx_ring[USBTX_RING_SIZE];
static volatile uint16_t s_tx_head, s_tx_tail;

static uint8_t           s_in_buf[64] __attribute__((aligned(4)));
static volatile uint8_t  s_in_busy;

static uint8_t           s_out_buf[64] __attribute__((aligned(4)));
static uint8_t           s_cmd_fifo[64];
static volatile uint8_t  s_cmd_head, s_cmd_tail;

/* EP0 */
static uint8_t  s_ep0[256] __attribute__((aligned(4)));
static uint16_t s_ep0_len;
static uint16_t s_ep0_off;
static volatile uint8_t s_ep0_dir;   /* 0 = OUT data stage, 1 = IN data stage, 2 = none */
static uint8_t  s_ep0_req;           /* bRequest of the current control transfer */

static uint8_t  s_line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0, 0, 8 }; /* 115200 8N1 */

static volatile uint8_t s_up;         /* USBD.ENABLE set, waiting for power/ready */
static volatile uint8_t s_connected;  /* pull-up on */
static volatile uint8_t s_configured;
static volatile uint32_t s_epdata_n;     /* EPDATA events since boot (diagnostics) */
static volatile uint32_t s_ev_suspend_n, s_ev_resume_n;


/* ===================================================================== */
/* diagnostics on the TTL UART (grep "U:")                                */
/* ===================================================================== */
extern void hw_uart_write(const uint8_t *data, uint32_t len);
static char  s_lb[160];
static uint32_t s_ln;
static const char k_lhex[] = "0123456789abcdef";

static void lg_s(const char *t)
{
    while (*t && s_ln < sizeof(s_lb) - 4u) s_lb[s_ln++] = *t++;
}
static void lg_hex(uint32_t v)
{
    char t[9];
    int n = 0;
    if (v == 0) { lg_s("0"); return; }
    while (v) { t[n++] = k_lhex[v & 15u]; v >>= 4; }
    while (n && s_ln < sizeof(s_lb) - 2u) s_lb[s_ln++] = t[--n];
}
static void lg_end(void)
{
    s_lb[s_ln++] = '\n';
    hw_uart_write((const uint8_t *)s_lb, s_ln);
    s_ln = 0;
}
#define LG_BEGIN() do { s_ln = 0; } while (0)

/* ===================================================================== */
/* helpers                                                               */
/* ===================================================================== */
static void ud_stall(void)
{
    s_ep0_dir = 2;
    UD_TASKS_EP0STALL = 1;
}

static void ep0_send_next(void)
{
    uint16_t n = (uint16_t)(s_ep0_len - s_ep0_off);
    if (n > 64u) n = 64u;
    if (n == 0u) {
        s_ep0_dir = 2;
        UD_TASKS_EP0STATUS = 1;
        return;
    }
    UD_EPIN_PTR(0) = (uint32_t)(uintptr_t)&s_ep0[s_ep0_off];
    UD_EPIN_MAXCNT(0) = n;
    ud_dma_go(&UD_TASKS_STARTEPIN(0));
}

/* control-read reply: copy `len` bytes (<= wLength) into the EP0 buffer */
static void ep0_in(const uint8_t *src, uint16_t len, uint16_t wl)
{
    if (len > wl) len = wl;
    if (len > sizeof(s_ep0)) len = (uint16_t)sizeof(s_ep0);
    for (uint16_t i = 0; i < len; i++) s_ep0[i] = src[i];
    s_ep0_len = len;
    s_ep0_off = 0;
    s_ep0_dir = 1;
    ep0_send_next();
}

static void ep0_in_string(const char *s, uint16_t wl)
{
    uint16_t n = 0;
    while (s[n] && n < 100u) n++;
    uint16_t len = (uint16_t)(2u + 2u * n);
    s_ep0[0] = (uint8_t)len;
    s_ep0[1] = 0x03;
    for (uint16_t i = 0; i < n; i++) {
        s_ep0[2u + 2u * i] = (uint8_t)s[i];
        s_ep0[3u + 2u * i] = 0;
    }
    if (len > wl) len = wl;
    s_ep0_len = len;
    s_ep0_off = 0;
    s_ep0_dir = 1;
    ep0_send_next();
}

static void ep0_out_arm(uint8_t req, uint16_t wl)
{
    s_ep0_req = req;
    s_ep0_len = wl;
    s_ep0_off = 0;
    s_ep0_dir = 0;
    UD_TASKS_EP0RCVOUT = 1;
}

/* ===================================================================== */
/* SETUP handler                                                         */
/* ===================================================================== */
static void handle_setup(void)
{
    uint8_t  bm = (uint8_t)UD_BMREQUESTTYPE;
    uint8_t  br = (uint8_t)UD_BREQUEST;
    uint16_t wv = (uint16_t)((uint8_t)UD_WVALUEL | ((uint16_t)(uint8_t)UD_WVALUEH << 8));
    uint16_t wl = (uint16_t)((uint8_t)UD_WLENGTHL | ((uint16_t)(uint8_t)UD_WLENGTHH << 8));

    s_ep0_dir = 2;

    if ((bm & 0x60u) == 0x00u) {                    /* standard requests */
        if (br == 0x05u) {                          /* SET_ADDRESS: hardware handles it */
            return;
        }
        switch (br) {
        case 0x06u: {                               /* GET_DESCRIPTOR */
            uint8_t dt = (uint8_t)(wv >> 8);
            uint8_t di = (uint8_t)wv;
            if (dt == 0x01u && di == 0u) {
                ep0_in(k_dev_desc, (uint16_t)sizeof(k_dev_desc), wl);
            } else if (dt == 0x02u && di == 0u) {
                ep0_in(k_cfg_desc, (uint16_t)sizeof(k_cfg_desc), wl);
            } else if (dt == 0x03u) {
                if (di == 0u) {
                    static const uint8_t lang[4] = { 4, 3, 0x09, 0x04 };
                    ep0_in(lang, 4, wl);
                } else if (di == 1u) {
                    ep0_in_string(k_str_mfr, wl);
                } else if (di == 2u) {
                    ep0_in_string(k_str_prod, wl);
                } else {
                    ud_stall();
                }
            } else {
                ud_stall();                          /* qualifier/BOS etc.: not supported */
            }
            break;
        }
        case 0x08u: {                               /* GET_CONFIGURATION */
            uint8_t v = s_configured ? 1u : 0u;
            ep0_in(&v, 1, wl);
            break;
        }
        case 0x09u: {                               /* SET_CONFIGURATION */
            if (wv == 1u) {
                s_configured = 1;
                UD_EPINEN = (1u << 0) | (1u << EP_NOTIF_IN) | (1u << EP_DATA_IN);
                UD_EPOUTEN = (1u << 0) | (1u << EP_DATA_OUT);
                /* bulk OUT: just enable it; nRF auto-accepts the next OUT packet and
                 * EPDATA tells us to start the endpoint->RAM DMA (do NOT pre-trigger). */
                UD_EPOUT_PTR(EP_DATA_OUT) = (uint32_t)(uintptr_t)s_out_buf;
                UD_EPOUT_MAXCNT(EP_DATA_OUT) = sizeof(s_out_buf);
                /* arm once so the endpoint answers the first OUT packet (STARTEPOUT
                 * is what enables the endpoint to respond to host traffic); later
                 * packets are accepted automatically and EPDATA starts their DMA. */
                ud_dma_go(&UD_TASKS_STARTEPOUT(EP_DATA_OUT));
                s_ep0_dir = 2;
                UD_TASKS_EP0STATUS = 1;
            } else if (wv == 0u) {
                s_configured = 0;
                UD_EPINEN = 1u;
                UD_EPOUTEN = 1u;
                s_ep0_dir = 2;
                UD_TASKS_EP0STATUS = 1;
            } else {
                ud_stall();
            }
            break;
        }
        case 0x0Au: {                               /* GET_INTERFACE */
            uint8_t v = 0;
            ep0_in(&v, 1, wl);
            break;
        }
        case 0x0Bu:                                 /* SET_INTERFACE */
            s_ep0_dir = 2;
            UD_TASKS_EP0STATUS = 1;
            break;
        case 0x00u: {                               /* GET_STATUS */
            uint8_t st[2] = { 0, 0 };
            ep0_in(st, 2, wl);
            break;
        }
        case 0x01u:                                 /* CLEAR_FEATURE */
        case 0x03u:                                 /* SET_FEATURE */
            s_ep0_dir = 2;
            UD_TASKS_EP0STATUS = 1;
            break;
        default:
            ud_stall();
            break;
        }
    } else if ((bm & 0x60u) == 0x20u) {             /* CDC class requests */
        switch (br) {
        case 0x20u:                                 /* SET_LINE_CODING (OUT, 7 bytes) */
            ep0_out_arm(0x20u, wl);
            break;
        case 0x21u:                                 /* GET_LINE_CODING (IN, 7 bytes) */
            ep0_in(s_line_coding, 7, wl);
            break;
        case 0x22u:                                 /* SET_CONTROL_LINE_STATE */
        case 0x23u:                                 /* SEND_BREAK */
            s_ep0_dir = 2;
            UD_TASKS_EP0STATUS = 1;
            break;
        default:
            ud_stall();
            break;
        }
    } else {
        ud_stall();
    }
}

/* ===================================================================== */
/* EP0 data-stage events                                                 */
/* ===================================================================== */
static void ep0_datadone(void)
{
    if (s_ep0_dir == 1u) {                          /* IN data sent+acked */
        uint16_t n = (uint16_t)(s_ep0_len - s_ep0_off);
        if (n > 64u) n = 64u;
        s_ep0_off = (uint16_t)(s_ep0_off + n);
        if (s_ep0_off < s_ep0_len) {
            ep0_send_next();
        } else {
            s_ep0_dir = 2;
            UD_TASKS_EP0STATUS = 1;
        }
    } else if (s_ep0_dir == 0u) {                   /* OUT data arrived: trigger DMA to RAM */
        uint32_t sz = UD_SIZE_EPOUT(0) & 0xFFu;
        if (sz > sizeof(s_ep0)) sz = sizeof(s_ep0);
        UD_EPOUT_PTR(0) = (uint32_t)(uintptr_t)s_ep0;
        UD_EPOUT_MAXCNT(0) = sz;
        ud_dma_go(&UD_TASKS_STARTEPOUT(0));
    }
}

static void ep0_out_done(void)
{
    if (s_ep0_dir == 0u) {
        if (s_ep0_req == 0x20u) {                   /* SET_LINE_CODING: remember it */
            for (uint8_t i = 0; i < 7u; i++) s_line_coding[i] = s_ep0[i];
        }
        s_ep0_dir = 2;
        UD_TASKS_EP0STATUS = 1;
    }
}

/* ===================================================================== */
/* data-endpoint events                                                  */
/* ===================================================================== */
static void handle_epdata(uint32_t ds)
{
    /* bulk IN (EP 2 IN) ack'd -> buffer free again */
    if (ds & (1u << EP_DATA_IN)) {
        s_in_busy = 0;
    }
    /* bulk OUT (EP 2 OUT) has a packet: the data is still in the endpoint buffer.
     * Start the EasyDMA copy endpoint -> RAM here; the data is valid on ENDEPOUT2. */
    if (ds & (1u << (16u + EP_DATA_OUT))) {
        uint32_t n = UD_SIZE_EPOUT(EP_DATA_OUT) & 0x3FFu;
        if (n > sizeof(s_out_buf)) n = sizeof(s_out_buf);
        UD_EPOUT_PTR(EP_DATA_OUT) = (uint32_t)(uintptr_t)s_out_buf;
        UD_EPOUT_MAXCNT(EP_DATA_OUT) = (uint16_t)n;
        ud_dma_go(&UD_TASKS_STARTEPOUT(EP_DATA_OUT));
    }
}

/* ENDEPOUT2: the EasyDMA copy of the bulk OUT packet into s_out_buf has finished. */
static void handle_epout_data_done(void)
{
    uint32_t n = UD_EPOUT_AMOUNT(EP_DATA_OUT);
    if (n > sizeof(s_out_buf)) n = sizeof(s_out_buf);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t next = (uint8_t)((s_cmd_head + 1u) % sizeof(s_cmd_fifo));
        if (next == s_cmd_tail) break;              /* fifo full: drop */
        s_cmd_fifo[s_cmd_head] = s_out_buf[i];
        s_cmd_head = next;
    }
    /* ready for the next OUT packet (the controller auto-accepts it) */
    UD_EPOUT_PTR(EP_DATA_OUT) = (uint32_t)(uintptr_t)s_out_buf;
    UD_EPOUT_MAXCNT(EP_DATA_OUT) = sizeof(s_out_buf);
}

/* ===================================================================== */
/* bus reset                                                             */
/* ===================================================================== */
static void bus_reset(void)
{
    UD_EPINEN = 1u;                                /* EP0 only until SET_CONFIGURATION */
    UD_EPOUTEN = 1u;
    for (uint32_t i = 0; i < 8u; i++) {
        UD_TASKS_STARTEPIN(i) = 0;
        UD_TASKS_STARTEPOUT(i) = 0;
    }
    UD_INTENCLR = 0xFFFFFFFFu;
    UD_INTENSET = UD_INT_ALL_USED;
    UD_EPDATASTATUS = 0xFFFFFFFFu;
    s_configured = 0;
    s_ep0_dir = 2;
    s_in_busy = 0;
    s_ep0_len = 0;
    s_ep0_off = 0;
}

/* ===================================================================== */
/* interrupt handler (IRQ 39 = USBD, vector name in startup.c)           */
/* ===================================================================== */
void USBD_IRQHandler(void)
{
    if (UD_EVENTS_USBRESET) {
        UD_EVENTS_USBRESET = 0;
        bus_reset();
#if USB_ISR_LOG
        LG_BEGIN(); lg_s("U:reset"); lg_end();
#endif
    }
    if (UD_EVENTS_USBEVENT) {
        UD_EVENTS_USBEVENT = 0;
        uint32_t c = UD_EVENTCAUSE;
        UD_EVENTCAUSE = c;
        if (c & (1u << 8)) { UD_LOWPOWER = 1; s_ev_suspend_n++; }   /* SUSPEND */
        if (c & (1u << 9)) { UD_LOWPOWER = 0; s_ev_resume_n++; }    /* RESUME  */
#if USB_ISR_LOG
        LG_BEGIN(); lg_s("U:ev "); lg_hex(c); lg_end();
#endif
    }
    if (UD_EVENTS_EP0SETUP) {
        UD_EVENTS_EP0SETUP = 0;
#if USB_ISR_LOG
        LG_BEGIN(); lg_s("U:su bm="); lg_hex((uint8_t)UD_BMREQUESTTYPE);
        lg_s(" br="); lg_hex((uint8_t)UD_BREQUEST);
        lg_s(" v="); lg_hex((uint8_t)UD_WVALUEL | ((uint32_t)(uint8_t)UD_WVALUEH << 8));
        lg_s(" l="); lg_hex((uint8_t)UD_WLENGTHL | ((uint32_t)(uint8_t)UD_WLENGTHH << 8));
        lg_end();
#endif
        handle_setup();
    }
    if (UD_EVENTS_ENDEPIN(0)) {
        UD_EVENTS_ENDEPIN(0) = 0;
        UD_ERRATA199 = 0;
    }
    if (UD_EVENTS_ENDEPIN(EP_DATA_IN)) {
        UD_EVENTS_ENDEPIN(EP_DATA_IN) = 0;
        UD_ERRATA199 = 0;
    }
    if (UD_EVENTS_ENDEPOUT(EP_DATA_OUT)) {
        UD_EVENTS_ENDEPOUT(EP_DATA_OUT) = 0;
        UD_ERRATA199 = 0;
        handle_epout_data_done();
    }
    if (UD_EVENTS_EP0DATADONE) {
        UD_EVENTS_EP0DATADONE = 0;
#if USB_ISR_LOG
        LG_BEGIN(); lg_s("U:dd dir="); lg_hex(s_ep0_dir); lg_s(" off="); lg_hex(s_ep0_off); lg_end();
#endif
        ep0_datadone();
    }
    if (UD_EVENTS_EPDATA) {
        UD_EVENTS_EPDATA = 0;
        uint32_t ds = UD_EPDATASTATUS;
        UD_EPDATASTATUS = ds;
        s_epdata_n++;
#if USB_ISR_LOG
        LG_BEGIN(); lg_s("U:epd "); lg_hex(ds); lg_end();
#endif
        handle_epdata(ds);
    }
    if (UD_EVENTS_ENDEPOUT(0)) {
        UD_EVENTS_ENDEPOUT(0) = 0;
        UD_ERRATA199 = 0;
#if USB_ISR_LOG
        LG_BEGIN(); lg_s("U:eo0"); lg_end();
#endif
        ep0_out_done();
    }
}

/* ===================================================================== */
/* public API                                                           */
/* ===================================================================== */
void usb_cdc_init(void)
{
    s_tx_head = s_tx_tail = 0;
    s_in_busy = 0;
    s_cmd_head = s_cmd_tail = 0;
    s_ep0_dir = 2;
    s_ep0_len = s_ep0_off = 0;
    s_up = 0;
    s_connected = 0;
    s_configured = 0;
    /* make sure the controller starts clean (in case the bootloader left it on) */
    UD_INTENCLR = 0xFFFFFFFFu;
    UD_USBPULLUP = 0;
    UD_ENABLE = 0;
}

void usb_cdc_write(const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint16_t next = (uint16_t)((s_tx_head + 1u) % USBTX_RING_SIZE);
        if (next == s_tx_tail) return;              /* ring full: drop */
        s_tx_ring[s_tx_head] = data[i];
        s_tx_head = next;
    }
}

int usb_cdc_read_byte(void)
{
    if (s_cmd_tail == s_cmd_head) return -1;
    uint8_t b = s_cmd_fifo[s_cmd_tail];
    s_cmd_tail = (uint8_t)((s_cmd_tail + 1u) % sizeof(s_cmd_fifo));
    return (int)b;
}

int usb_cdc_configured(void)
{
    return s_configured ? 1 : 0;
}

void usb_cdc_poll(void)
{
    /* ---- VBUS power-up / power-down state machine (PS 6.35.4) ---- */
    if (!s_up) {
        /* Use both the event and the live VBUSDETECT status: if the UF2 bootloader
         * cleared POWER events before jumping to the app (VBUS already high, no
         * rising edge any more), the event alone would never fire. */
        if (PW_EVENTS_USBDETECTED || (PW_USBREGSTATUS & 1u)) {
            PW_EVENTS_USBDETECTED = 0;
            UD_ENABLE = 1;                          /* PHY on */
            s_up = 1;
            LG_BEGIN(); lg_s("U:vbus ev="); lg_hex(PW_EVENTS_USBDETECTED);
            lg_s(" reg="); lg_hex(PW_USBREGSTATUS); lg_end();
        }
    }
    if (s_up && !s_connected) {
        uint32_t cause = UD_EVENTCAUSE;
        bool pwrdy = (PW_EVENTS_USBPWRRDY != 0);
        bool ready = (UD_EVENTS_USBEVENT != 0) && (cause & (1u << 11));
        if (pwrdy && ready) {
            PW_EVENTS_USBPWRRDY = 0;
            UD_EVENTS_USBEVENT = 0;
            UD_EVENTCAUSE = cause;
            UD_INTENSET = UD_INT_ALL_USED;
            nvic_enable_irq(UD_IRQNUM);
            UD_USBPULLUP = 1;                       /* connect: enumeration starts */
            s_connected = 1;
            LG_BEGIN(); lg_s("U:open cause="); lg_hex(cause); lg_end();
        } else {
            static uint32_t last_wait_log;
            static uint32_t wait_calls;
            if (++wait_calls == 1u || (wait_calls & 0xFFFFFu) == 0u) {
                (void)last_wait_log;
                LG_BEGIN(); lg_s("U:wait cause="); lg_hex(cause);
                lg_s(" pwr="); lg_hex(PW_EVENTS_USBPWRRDY);
                lg_s(" ev="); lg_hex(UD_EVENTS_USBEVENT); lg_end();
            }
        }
    }
    if (s_connected && PW_EVENTS_USBREMOVED) {
        PW_EVENTS_USBREMOVED = 0;
        UD_USBPULLUP = 0;
        UD_ENABLE = 0;
        s_connected = 0;
        s_up = 0;
        s_configured = 0;
    }

    {
        extern uint32_t hw_time_us(void);
        static uint32_t last;
        uint32_t now = hw_time_us();
        if ((uint32_t)(now - last) > 1000000u) {
            last = now;
            LG_BEGIN(); lg_s("U:st up="); lg_hex(s_up); lg_s(" conn="); lg_hex(s_connected);
            lg_s(" cfg="); lg_hex(s_configured); lg_s(" cause="); lg_hex(UD_EVENTCAUSE);
            lg_s(" ev="); lg_hex(UD_EVENTS_USBEVENT); lg_s(" en="); lg_hex(UD_ENABLE);
            lg_s(" epst="); lg_hex(UD_EPSTATUS);
            lg_s(" epdn="); lg_hex(s_epdata_n);
            lg_s(" sus="); lg_hex(s_ev_suspend_n); lg_s(" res="); lg_hex(s_ev_resume_n);
            lg_end();
        }
    }

    /* ---- bulk IN: push queued telemetry bytes to the host ---- */
    if (s_connected && s_configured && !s_in_busy && s_tx_tail != s_tx_head) {
        uint16_t n = 0;
        while (s_tx_tail != s_tx_head && n < sizeof(s_in_buf)) {
            s_in_buf[n++] = s_tx_ring[s_tx_tail];
            s_tx_tail = (uint16_t)((s_tx_tail + 1u) % USBTX_RING_SIZE);
        }
        UD_EPIN_PTR(EP_DATA_IN) = (uint32_t)(uintptr_t)s_in_buf;
        UD_EPIN_MAXCNT(EP_DATA_IN) = n;
        s_in_busy = 1;
        ud_dma_go(&UD_TASKS_STARTEPIN(EP_DATA_IN));
    }
}
