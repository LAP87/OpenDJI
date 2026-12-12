/*
 * usb_bulk.c — see usb_bulk.h.  Freestanding, integer only.
 *
 * The invariant that makes the stream safe is one line in usb_bulk_ready():
 * only the buffer whose sequence number is `head_seq` is ever handed out, and
 * `head_seq` advances only in usb_bulk_release().  Everything else here exists
 * to keep that invariant true while the kernel completes URBs in any order.
 */
#include "usb_bulk.h"

int usb_bulk_init(struct usb_bulk *p, struct usb_bulk_buf *bufs, ub_u32 nbuf,
                  ub_u32 depth, ub_u32 chunk, ub_u32 total)
{
    ub_u32 i;

    if (!p || !bufs || nbuf == 0u || depth == 0u || chunk == 0u || total == 0u)
        return -1;

    p->buf         = bufs;
    p->nbuf        = nbuf;
    p->depth       = depth > nbuf ? nbuf : depth;
    p->chunk       = chunk;
    p->total       = total;
    p->issued      = 0u;
    p->consumed    = 0u;
    p->next_seq    = 0u;
    p->head_seq    = 0u;
    p->free_cursor = 0u;
    p->in_flight   = 0u;
    p->done_count  = 0u;
    p->high_water  = 0u;
    p->empty_reaps = 0u;
    p->refused     = 0u;
    p->fallback_used  = 0u;
    p->fallback_bytes = 0u;
    p->error       = 0;

    if (p->depth == 0u) return -1;

    for (i = 0u; i < nbuf; i++) {
        bufs[i].cookie = i;
        bufs[i].len    = 0u;
        bufs[i].actual = 0u;
        bufs[i].status = 0;
        bufs[i].seq    = 0u;
        bufs[i].state  = USB_BULK_FREE;
    }
    return 0;
}

struct usb_bulk_buf *usb_bulk_next(struct usb_bulk *p)
{
    ub_u32 i, want;

    if (!p || p->error || p->refused) return 0;
    if (p->in_flight >= p->depth) return 0;
    if (p->issued >= p->total) return 0;

    want = p->total - p->issued;
    if (want > p->chunk) want = p->chunk;

    for (i = 0u; i < p->nbuf; i++) {
        ub_u32 idx = (p->free_cursor + i) % p->nbuf;
        struct usb_bulk_buf *b = &p->buf[idx];
        ub_u32 n;

        if (b->state != USB_BULK_FREE) continue;
        n = want;
        if (b->cap < n) n = b->cap;
        if (n == 0u) continue;
        b->len = n;
        p->free_cursor = (idx + 1u) % p->nbuf;
        return b;
    }
    return 0;
}

void usb_bulk_submitted(struct usb_bulk *p, struct usb_bulk_buf *b)
{
    if (!p || !b) return;
    if (b->state != USB_BULK_FREE || b->len == 0u) {
        /* A double submit would alias a buffer the kernel already owns. */
        if (p->error == 0) p->error = -11;
        return;
    }
    b->seq    = p->next_seq++;
    b->actual = 0u;
    b->status = 0;
    b->state  = USB_BULK_IN_FLIGHT;
    p->issued += b->len;
    p->in_flight++;
    if (p->in_flight > p->high_water) p->high_water = p->in_flight;
}

void usb_bulk_submit_refused(struct usb_bulk *p, struct usb_bulk_buf *b)
{
    if (!p || !b) return;
    b->len   = 0u;
    b->state = USB_BULK_FREE;
    p->refused = 1u;
}

struct usb_bulk_buf *usb_bulk_reaped(struct usb_bulk *p, ub_u32 cookie,
                                     ub_s32 status, ub_u32 actual)
{
    ub_u32 i;

    if (!p) return 0;

    for (i = 0u; i < p->nbuf; i++) {
        struct usb_bulk_buf *b = &p->buf[i];

        if (b->cookie != cookie || b->state != USB_BULK_IN_FLIGHT) continue;

        if (p->in_flight > 0u) p->in_flight--;

        if (status < 0) {
            /* The transfer failed.  Its bytes are not part of the stream, and
             * the stream after it is not trustworthy either: record the error
             * and let the driver abort before consuming anything else. */
            b->status = status;
            b->actual = 0u;
            b->state  = USB_BULK_DONE;
            p->done_count++;
            if (p->issued >= b->len) p->issued -= b->len;
            if (p->error == 0) p->error = status;
            return b;
        }

        if (actual > b->len) actual = b->len;
        b->status = 0;
        b->actual = actual;
        b->state  = USB_BULK_DONE;
        p->done_count++;

        /* A short URB covered less of the stream than requested, so the
         * deficit is still owed by the device and may be requested again. */
        if (actual < b->len) p->issued -= (b->len - actual);

        if (actual == 0u) {
            p->empty_reaps++;
            if (p->empty_reaps > 1000u && p->error == 0) p->error = -9;
        } else {
            p->empty_reaps = 0u;
        }
        return b;
    }

    /* Unknown or already-reaped cookie: a protocol bug, not a transfer
     * error.  Do not free anything. */
    if (p->error == 0) p->error = -2;
    return 0;
}

struct usb_bulk_buf *usb_bulk_ready(struct usb_bulk *p)
{
    ub_u32 i;

    if (!p || p->error) return 0;

    for (i = 0u; i < p->nbuf; i++) {
        struct usb_bulk_buf *b = &p->buf[i];
        if (b->state == USB_BULK_DONE && b->seq == p->head_seq) {
            b->state = USB_BULK_CONSUMED;
            return b;
        }
    }
    return 0;
}

void usb_bulk_release(struct usb_bulk *p, struct usb_bulk_buf *b)
{
    if (!p || !b) return;
    if (b->state != USB_BULK_CONSUMED || b->seq != p->head_seq) {
        if (p->error == 0) p->error = -3;
        return;
    }
    p->consumed += b->actual;
    p->head_seq++;
    if (p->done_count > 0u) p->done_count--;
    b->state  = USB_BULK_FREE;
    b->len    = 0u;
    b->actual = 0u;
    b->status = 0;
}

int usb_bulk_complete(const struct usb_bulk *p)
{
    return p && p->error == 0 && p->consumed >= p->total &&
           p->in_flight == 0u && p->done_count == 0u;
}

void usb_bulk_cancel_all(struct usb_bulk *p, const struct usb_bulk_ops *ops,
                         void *ctx)
{
    ub_u32 i;

    if (!p) return;
    if (ops && ops->cancel) ops->cancel(ctx);
    for (i = 0u; i < p->nbuf; i++) {
        p->buf[i].state  = USB_BULK_FREE;
        p->buf[i].len    = 0u;
        p->buf[i].actual = 0u;
        p->buf[i].status = 0;
    }
    p->in_flight  = 0u;
    p->done_count = 0u;
}

/* Read the rest of the stream synchronously.  This is the documented fallback
 * for kernels or devices that refuse async URBs; it is also the path that
 * tops up a stream after the device has been refused a submit mid-way. */
static int usb_bulk_fallback(struct usb_bulk *p, const struct usb_bulk_ops *ops,
                             void *ctx)
{
    ub_u32 spins = 0u;

    if (!p || !ops) return -1;
    if (p->consumed >= p->total) return 0;
    if (!ops->sync_read || !ops->sync_buf || ops->sync_cap == 0u) return -4;

    p->fallback_used = 1u;

    while (p->consumed < p->total) {
        ub_u32 rem  = p->total - p->consumed;
        ub_u32 want = rem > ops->sync_cap ? ops->sync_cap : rem;
        ub_u32 got  = 0u;
        int rc = ops->sync_read(ctx, ops->sync_buf, want, &got);

        if (rc < 0) return rc;
        if (got == 0u) {
            /* The synchronous helper retries zero-length reads; do the same,
             * but do not spin forever on a dead device. */
            if (++spins > 100000u) return -5;
            continue;
        }
        spins = 0u;
        if (got > want) got = want;
        if (ops->write && ops->write(ctx, ops->sync_buf, got) != 0) return -6;
        p->consumed       += got;
        p->fallback_bytes += got;
    }
    return 0;
}

int usb_bulk_stream(struct usb_bulk *p, const struct usb_bulk_ops *ops,
                    void *ctx)
{
    struct usb_bulk_buf *b;
    ub_u32 primed = 0u;
    ub_u32 consumed_any;

    if (!p || !ops || !ops->submit || !ops->reap) return -1;
    if (p->error) return p->error;

    /* Prime the pipe: every URB is posted before the first reap, so the
     * device never has to wait for the host to come back with a buffer. */
    while ((b = usb_bulk_next(p)) != 0) {
        if (ops->submit(ctx, b) != 0) {
            usb_bulk_submit_refused(p, b);
            break;
        }
        usb_bulk_submitted(p, b);
        primed++;
    }

    if (primed == 0u) {
        /* Nothing could be submitted: fall back to one-at-a-time reads. */
        return usb_bulk_fallback(p, ops, ctx);
    }

    for (;;) {
refill:
        consumed_any = 0u;
        /* Refill before consuming.  With nbuf >= depth + 1 a buffer is free
         * here even when the pipe is at depth, so the freed slot is re-posted
         * before the consumer touches the completion that freed it. */
        while ((b = usb_bulk_next(p)) != 0) {
            if (ops->submit(ctx, b) != 0) {
                usb_bulk_submit_refused(p, b);
                break;
            }
            usb_bulk_submitted(p, b);
        }
        if (p->error) break;

        /* Consume in sequence order.  A completion for seq N+1 sitting in a
         * DONE buffer is invisible until seq N has been released. */
        while ((b = usb_bulk_ready(p)) != 0) {
            if (b->actual > 0u && ops->write &&
                ops->write(ctx, b->data, b->actual) != 0) {
                p->error = -6;
                break;
            }
            usb_bulk_release(p, b);
            consumed_any = 1u;
        }
        if (p->error) break;

        /* Releasing a buffer may have made room.  Refill before blocking on
         * the next completion; this is what keeps the pipe full when nbuf is
         * exactly depth (the consume-before-refill case). */
        if (consumed_any) goto refill;

        if (usb_bulk_complete(p)) return 0;

        if (p->in_flight == 0u) {
            /* Drained.  A DONE buffer that is not at the head would mean a
             * hole in the sequence; falling back there would duplicate the
             * bytes already sitting in it, so treat it as a protocol error. */
            if (p->done_count != 0u) {
                p->error = -10;
                break;
            }
            break;  /* refused, or everything issued and still short */
        }

        {
            struct usb_bulk_buf done;
            done.cookie = 0u;
            done.status = 0;
            done.actual = 0u;
            if (ops->reap(ctx, &done) != 0) {
                p->error = -1;
                break;
            }
            if (usb_bulk_reaped(p, done.cookie, done.status, done.actual) == 0)
                break;  /* reaped() recorded the reason */
        }
    }

    if (p->error) {
        usb_bulk_cancel_all(p, ops, ctx);
        return p->error;
    }

    return usb_bulk_fallback(p, ops, ctx);
}
