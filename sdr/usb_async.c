/*
 * usb_async.c — depth-N usbfs backend adapter for s2_sdr_daemon.
 * Freestanding, integer-only, no libc; see usb_async.h.
 */
#include "usb_async.h"

/* Linux usbfs ioctls and URB wrapper (same ABI as s2_usb3_ctl.c). */
#define UA_USBDEVFS_SUBMITURB      0x8038550aUL
#define UA_USBDEVFS_DISCARDURB     0x0000550bUL
#define UA_USBDEVFS_REAPURBNDELAY  0x4008550dUL
#define UA_USBDEVFS_URB_TYPE_BULK  3u
#define UA_EP_IN                   0x8bu
#define UA_EAGAIN                  11
#define UA_EINTR                   4
#define UA_IDLE_TIMEOUT_DEFAULT_US 5000000ULL
#define UA_CANCEL_TIMEOUT_MAX_US   5000000ULL

struct ua_usbdevfs_urb {
    ub_u8  type;
    ub_u8  endpoint;
    int    status;
    ub_u32 flags;
    void  *buffer;
    int    buffer_length;
    int    actual_length;
    int    start_frame;
    int    number_of_packets;
    int    error_count;
    ub_u32 signr;
    void  *usercontext;
};

#define UA_MAX_BUFS (USB_ASYNC_HDR_MAX_DEPTH + 1u)

static ub_u8 ua_pool[UA_MAX_BUFS][USB_ASYNC_HDR_MAX_CHUNK] __attribute__((aligned(4096)));
static ub_u8 ua_sync_buf[USB_ASYNC_HDR_MAX_CHUNK] __attribute__((aligned(4096)));
static struct usb_bulk_buf ua_bufs[UA_MAX_BUFS];
static struct ua_usbdevfs_urb ua_urbs[UA_MAX_BUFS];
/* Set if cancel could not reap every URB; reuse would alias kernel-owned slots. */
static int ua_poisoned;

struct ua_ctx {
    int fd;
    const struct usb_async_io *io;
    ub_u32 nbuf;
    ub_u64 timeout_us;
    ub_u64 deadline_us;
    ub_u32 inflight[(UA_MAX_BUFS + 31u) / 32u];
    int (*sink)(void *ctx, const ub_u8 *data, ub_u32 len);
    void *sink_ctx;
};

static void ua_zero(void *dst, ub_u32 n)
{
    ub_u8 *p = (ub_u8 *)dst;
    while (n--) *p++ = 0;
}

static void ua_mask_set(struct ua_ctx *c, ub_u32 i)
{
    if (i < UA_MAX_BUFS) c->inflight[i >> 5] |= 1u << (i & 31u);
}

static void ua_mask_clr(struct ua_ctx *c, ub_u32 i)
{
    if (i < UA_MAX_BUFS) c->inflight[i >> 5] &= ~(1u << (i & 31u));
}

static int ua_mask_test(struct ua_ctx *c, ub_u32 i)
{
    return i < UA_MAX_BUFS && (c->inflight[i >> 5] & (1u << (i & 31u))) != 0u;
}

static int ua_mask_any(struct ua_ctx *c)
{
    ub_u32 i;
    for (i = 0u; i < (ub_u32)(sizeof(c->inflight) / sizeof(c->inflight[0])); i++)
        if (c->inflight[i]) return 1;
    return 0;
}

static int ua_submit(void *ctx, struct usb_bulk_buf *b)
{
    struct ua_ctx *c = (struct ua_ctx *)ctx;
    struct ua_usbdevfs_urb *u;
    long rc;

    if (!c || !b || b->cookie >= c->nbuf) return -1;
    u = &ua_urbs[b->cookie];
    ua_zero(u, (ub_u32)sizeof(*u));
    u->type          = UA_USBDEVFS_URB_TYPE_BULK;
    u->endpoint      = UA_EP_IN;
    u->buffer        = b->data;
    u->buffer_length = (int)b->len;
    u->usercontext   = (void *)(ub_u64)b->cookie;
    rc = c->io->ioctl(c->fd, UA_USBDEVFS_SUBMITURB, u);
    if (rc < 0) return -1;
    ua_mask_set(c, b->cookie);
    return 0;
}

static int ua_reap(void *ctx, struct usb_bulk_buf *out)
{
    struct ua_ctx *c = (struct ua_ctx *)ctx;

    for (;;) {
        struct ua_usbdevfs_urb *r = 0;
        long rc = c->io->ioctl(c->fd, UA_USBDEVFS_REAPURBNDELAY, &r);
        if (rc == 0 && r) {
            ub_u32 cookie = (ub_u32)(ub_u64)r->usercontext;
            if (cookie >= c->nbuf) return -1;
            ua_mask_clr(c, cookie);
            out->cookie = cookie;
            out->status = r->status;
            out->actual = r->actual_length < 0 ? 0u : (ub_u32)r->actual_length;
            c->deadline_us = c->io->now_us() + c->timeout_us;
            return 0;
        }
        /* EAGAIN/EINTR (and NULL with rc==0) mean no completion yet. */
        if (rc < 0 && rc != -UA_EAGAIN && rc != -UA_EINTR) return -1;
        if (c->io->now_us() >= c->deadline_us) return -1;
        c->io->sleep_us(50u);
    }
}

/*
 * Cancel and reap every in-flight URB.  In Linux usbfs DISCARDURB enters
 * proc_unlinkurb() -> usb_kill_urb() and can itself block until the HCD gives
 * the URB back, so the deadline here only bounds the completion reap loop.
 * If any submitted URB is not reaped, mark the adapter poisoned: the kernel
 * still references its static URB/pool slot and the next stream must not
 * reuse either until the fd has been closed (usb_async_reset).
 */
static void ua_cancel(void *ctx)
{
    struct ua_ctx *c = (struct ua_ctx *)ctx;
    ub_u32 i;
    ub_u64 limit = c->timeout_us > UA_CANCEL_TIMEOUT_MAX_US
                 ? UA_CANCEL_TIMEOUT_MAX_US : c->timeout_us;

    for (i = 0u; i < c->nbuf; i++) {
        long rc;
        if (!ua_mask_test(c, i)) continue;
        /* -EINVAL means it already completed/left the pending list; the drain
         * loop below still has to reap it.  Other errors cannot make reuse
         * safe either, so the reap-loop outcome decides poisoning. */
        rc = c->io->ioctl(c->fd, UA_USBDEVFS_DISCARDURB, &ua_urbs[i]);
        (void)rc;
    }
    c->deadline_us = c->io->now_us() + (limit ? limit : UA_IDLE_TIMEOUT_DEFAULT_US);
    while (ua_mask_any(c)) {
        struct ua_usbdevfs_urb *r = 0;
        long rc = c->io->ioctl(c->fd, UA_USBDEVFS_REAPURBNDELAY, &r);
        if (rc == 0 && r) {
            ub_u32 cookie = (ub_u32)(ub_u64)r->usercontext;
            if (cookie >= c->nbuf) break;
            ua_mask_clr(c, cookie);
            continue;
        }
        if (rc < 0 && rc != -UA_EAGAIN && rc != -UA_EINTR) break;
        if (c->io->now_us() >= c->deadline_us) break;
        c->io->sleep_us(50u);
    }
    if (ua_mask_any(c)) ua_poisoned = 1;
}

static int ua_write(void *ctx, const ub_u8 *data, ub_u32 len)
{
    struct ua_ctx *c = (struct ua_ctx *)ctx;
    if (!c || !c->sink) return -1;
    return c->sink(c->sink_ctx, data, len) == 0 ? 0 : -1;
}

static int ua_sync_read(void *ctx, ub_u8 *dst, ub_u32 len, ub_u32 *got)
{
    struct ua_ctx *c = (struct ua_ctx *)ctx;
    ub_u32 tmo = (ub_u32)(c->timeout_us / 1000ULL);
    long rc;

    if (!tmo) tmo = 5000u;
    rc = c->io->bulk(c->fd, UA_EP_IN, dst, len, tmo);
    if (rc < 0) return -1;
    *got = (ub_u32)rc;
    return 0;
}

void usb_async_config_init(struct usb_async_config *cfg)
{
    if (!cfg) return;
    cfg->enabled = 0u;
    cfg->chunk   = USB_ASYNC_HDR_DEFAULT_CHUNK;
    cfg->depth   = USB_ASYNC_HDR_DEFAULT_DEPTH;
}

int usb_async_parse_u32(const char *s, ub_u32 *out)
{
    ub_u32 v = 0u;
    ub_u32 digits = 0u;

    if (!s || !out || !*s) return -1;
    while (*s) {
        char ch = *s++;
        ub_u32 d;
        if (ch < '0' || ch > '9') return -1;
        d = (ub_u32)(ch - '0');
        if (v > (0xffffffffu - d) / 10u) return -1;
        v = v * 10u + d;
        digits++;
    }
    if (!digits) return -1;
    *out = v;
    return 0;
}

int usb_async_config_validate(const struct usb_async_config *cfg)
{
    if (!cfg) return -1;
    if (cfg->chunk < USB_ASYNC_HDR_MIN_CHUNK ||
        cfg->chunk > USB_ASYNC_HDR_MAX_CHUNK) return -1;
    if (cfg->depth < USB_ASYNC_HDR_MIN_DEPTH ||
        cfg->depth > USB_ASYNC_HDR_MAX_DEPTH) return -1;
    return 0;
}

int usb_async_cmd_supported(ub_u32 cmd, ub_u32 len)
{
    if (len < 16384u) return 0;
    switch (cmd) {
    case 5u:  /* CMD_IQ_CAPTURE */
    case 12u: /* CMD_IQ_STREAM_I8 */
    case 13u: /* CMD_IQ_STREAM_RAW */
    case 15u: /* CMD_IQ_DEMOD_S8 */
        return 1;
    default:
        return 0;
    }
}

int usb_async_poisoned(void)
{
    return ua_poisoned;
}

void usb_async_reset(void)
{
    ua_poisoned = 0;
}

int usb_async_stream(int fd, const struct usb_async_config *cfg, ub_u32 total,
                     ub_u32 timeout_ms, const struct usb_async_io *io,
                     int (*sink)(void *ctx, const ub_u8 *data, ub_u32 len),
                     void *sink_ctx, struct usb_async_stats *stats)
{
    struct usb_bulk p;
    struct usb_bulk_ops ops;
    struct ua_ctx ctx;
    ub_u32 nbuf, i;
    int rc;

    if (!cfg || !io || !io->ioctl || !io->now_us || !io->sleep_us || !io->bulk)
        return -1;
    if (!cfg->enabled || !sink || total == 0u) return -1;
    if (usb_async_config_validate(cfg) != 0) return -1;
    if (ua_poisoned) {
        if (stats) {
            stats->calls++;
            stats->errors++;
            stats->last_error = -16; /* EBUSY: close fd and usb_async_reset() */
        }
        return -16;
    }
    nbuf = cfg->depth + 1u;
    if (nbuf > UA_MAX_BUFS) return -1;

    for (i = 0u; i < nbuf; i++) {
        ua_bufs[i].data = ua_pool[i];
        ua_bufs[i].cap  = cfg->chunk;
    }
    if (usb_bulk_init(&p, ua_bufs, nbuf, cfg->depth, cfg->chunk, total) != 0)
        return -1;

    ua_zero(&ctx, (ub_u32)sizeof(ctx));
    ua_zero(&ops, (ub_u32)sizeof(ops));
    ctx.fd         = fd;
    ctx.io         = io;
    ctx.nbuf       = nbuf;
    ctx.timeout_us = (ub_u64)timeout_ms * 1000ULL;
    if (!ctx.timeout_us) ctx.timeout_us = UA_IDLE_TIMEOUT_DEFAULT_US;
    ctx.deadline_us = io->now_us() + ctx.timeout_us;
    ctx.sink       = sink;
    ctx.sink_ctx   = sink_ctx;

    ops.submit    = ua_submit;
    ops.reap      = ua_reap;
    ops.cancel    = ua_cancel;
    ops.write     = ua_write;
    ops.sync_read = ua_sync_read;
    ops.sync_buf  = ua_sync_buf;
    ops.sync_cap  = (ub_u32)sizeof(ua_sync_buf);

    rc = usb_bulk_stream(&p, &ops, &ctx);

    if (stats) {
        stats->calls++;
        stats->bytes += p.consumed;
        if (p.high_water > stats->high_water) stats->high_water = p.high_water;
        if (p.fallback_used) stats->fallbacks++;
        stats->fallback_bytes += p.fallback_bytes;
        if (rc < 0) {
            stats->errors++;
            stats->last_error = rc;
        } else {
            stats->last_error = 0;
        }
    }
    return rc;
}
