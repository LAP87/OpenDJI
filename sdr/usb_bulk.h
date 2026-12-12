/*
 * usb_bulk.h — ordered depth-N bulk-IN pipeline for Linux usbfs.
 *
 * Why this exists
 * ---------------
 * The Sparrow2 `usb0bulk10` pipe is read with exactly one transfer in flight
 * today (`USBDEVFS_BULK`, one blocking ioctl per 64 KiB).  At 25.5 MB/s that
 * is 2.45 ms per transfer; the third-party fit attributes up to ~1.8 ms of it
 * to host round trip, depending on the device node size
 * (findings/sdr/urb-pool.md §3.3).  A third-party stack gets 94 MB/s on the
 * same endpoint with the same device-side depth of one by keeping 128 bulk-IN
 * URBs posted, so the device never waits for the host to come back with a
 * buffer.
 *
 * The hard part is not submitting N URBs; it is *reassembling the stream*.
 * usbfs reaps completions in whatever order the HCD finishes them, and a
 * short URB is legal.  A naive "write what I reaped" loop silently reorders
 * the stream, which for I/Q or a framed dump is data corruption.  This module
 * is the state machine that makes ordering a property of the code rather than
 * of the kernel's scheduling:
 *
 *   - submission order is a monotonically increasing sequence number;
 *   - a completion is stored under its sequence number and may arrive in any
 *     order;
 *   - only the buffer whose sequence number equals `head_seq` may be handed to
 *     the consumer, and `head_seq` only advances when that buffer is released;
 *   - a failed URB stops the stream: nothing after the gap is ever consumed.
 *
 * Buffer lifetime
 * ---------------
 * The caller owns `nbuf` buffers of `cap` bytes.  A buffer is FREE, IN_FLIGHT
 * (the kernel owns it), DONE (completed, waiting for its turn), or CONSUMED
 * (the consumer is looking at it).  It is reused only after release(), so a
 * submitted buffer can never be overwritten by a completion that has not been
 * consumed.  With `nbuf == depth + 1` there is always one spare buffer, which
 * is what lets the driver refill the pipe *before* consuming the completion it
 * just reaped.  With `nbuf == depth` the driver still works, but refills after
 * consuming.
 *
 * Freestanding: no libc, no headers beyond this one.  The ioctl calls live
 * behind `struct usb_bulk_ops`, so the whole state machine and its driver run
 * on a workstation against a fake device (sdr/test_usb_bulk.c).
 */
#ifndef ODJI_USB_BULK_H
#define ODJI_USB_BULK_H

typedef unsigned char      ub_u8;
typedef unsigned short     ub_u16;
typedef unsigned int       ub_u32;
typedef unsigned long long ub_u64;
typedef int                ub_s32;

/* Buffer states.  The numeric values are part of the test trace. */
#define USB_BULK_FREE       0u
#define USB_BULK_IN_FLIGHT  1u
#define USB_BULK_DONE       2u
#define USB_BULK_CONSUMED   3u

struct usb_bulk_buf {
    ub_u8  *data;       /* caller-owned buffer                         */
    ub_u32  cap;        /* capacity in bytes                           */
    ub_u32  len;        /* bytes requested for the current submission  */
    ub_u32  actual;     /* bytes completed (<= len)                    */
    ub_s32  status;     /* 0, or the negative completion status        */
    ub_u32  seq;        /* submission sequence number                  */
    ub_u32  cookie;     /* stable identity handed back by the backend  */
    ub_u32  state;
};

struct usb_bulk {
    struct usb_bulk_buf *buf;
    ub_u32 nbuf;        /* number of buffers in the pool               */
    ub_u32 depth;       /* max URBs in flight (<= nbuf)                */
    ub_u32 chunk;       /* requested bytes per URB                     */
    ub_u32 total;       /* bytes wanted from the stream                */

    ub_u32 issued;      /* stream bytes covered by successful submits  */
    ub_u32 consumed;    /* stream bytes handed to the consumer         */
    ub_u32 next_seq;    /* next sequence number to assign              */
    ub_u32 head_seq;    /* oldest sequence number not yet released     */
    ub_u32 free_cursor; /* round-robin hint for a free buffer          */

    ub_u32 in_flight;
    ub_u32 done_count;
    ub_u32 high_water;  /* deepest the pipe actually got               */
    ub_u32 empty_reaps; /* zero-length completions (loop guard)        */

    ub_u32 refused;     /* a submit was refused; stop submitting       */
    ub_u32 fallback_used;
    ub_u32 fallback_bytes;
    ub_s32 error;       /* sticky first error, 0 while healthy         */
};

/*
 * Backend operations.  All return 0 on success and < 0 on failure.
 *
 * submit:      hand `b` to the kernel; the backend must keep b->data stable
 *              and must return the same `cookie` on completion.
 * reap:        wait for one completion and fill out->cookie, out->status and
 *              out->actual.  Other fields are ignored.
 * cancel:      cancel and reap every URB the backend still owns.  Called only
 *              on the error path; it must not block forever on a device that
 *              has stopped answering.
 * write:       consume `len` bytes; may be NULL when the caller only wants
 *              throughput (the bench tool does exactly that).
 * sync_read:   one synchronous bulk-IN read for the fallback path.  Returns
 *              the number of bytes read in *got (0 is allowed and retried).
 */
struct usb_bulk_ops {
    int (*submit)(void *ctx, struct usb_bulk_buf *b);
    int (*reap)(void *ctx, struct usb_bulk_buf *out);
    void (*cancel)(void *ctx);
    int (*write)(void *ctx, const ub_u8 *data, ub_u32 len);
    int (*sync_read)(void *ctx, ub_u8 *dst, ub_u32 len, ub_u32 *got);
    ub_u8 *sync_buf;    /* scratch buffer for the fallback path        */
    ub_u32 sync_cap;
};

/* Initialise a pipeline over `bufs`.  The caller must set bufs[i].data and
 * bufs[i].cap before calling.  `depth` is clamped to `nbuf`; `total` must be
 * non-zero.  Returns 0, or -1 if the configuration cannot work. */
int usb_bulk_init(struct usb_bulk *p, struct usb_bulk_buf *bufs, ub_u32 nbuf,
                  ub_u32 depth, ub_u32 chunk, ub_u32 total);

/* Next buffer to submit (len already set), or NULL when the pipe is full,
 * the stream is fully issued, or a submit was refused.  Does not change
 * state; the caller must report the outcome with submitted()/refused(). */
struct usb_bulk_buf *usb_bulk_next(struct usb_bulk *p);

/* A successful USBDEVFS_SUBMITURB. */
void usb_bulk_submitted(struct usb_bulk *p, struct usb_bulk_buf *b);

/* The kernel refused the URB.  Stops further submissions; the driver drains
 * what is already in flight and falls back to sync reads for the remainder. */
void usb_bulk_submit_refused(struct usb_bulk *p, struct usb_bulk_buf *b);

/* One completion.  Returns the buffer it belongs to, or NULL if the cookie is
 * unknown / already reaped (a real bug, recorded as error -2).  A negative
 * `status` sets the sticky error and makes ready() return nothing, so no byte
 * after the gap can ever be consumed. */
struct usb_bulk_buf *usb_bulk_reaped(struct usb_bulk *p, ub_u32 cookie,
                                     ub_s32 status, ub_u32 actual);

/* The next in-order completed buffer, or NULL.  The returned buffer is marked
 * CONSUMED; the caller must release() it after writing its bytes. */
struct usb_bulk_buf *usb_bulk_ready(struct usb_bulk *p);

/* Return a CONSUMED buffer to the pool and advance the ordering head. */
void usb_bulk_release(struct usb_bulk *p, struct usb_bulk_buf *b);

/* True when every requested byte has been consumed and nothing is in flight. */
int usb_bulk_complete(const struct usb_bulk *p);

/* Cancel everything the backend still owns and reset the pool.  Used on the
 * error path so a failed bench run does not leave URBs queued on the endpoint. */
void usb_bulk_cancel_all(struct usb_bulk *p, const struct usb_bulk_ops *ops,
                         void *ctx);

/*
 * Drive the pipeline to completion.
 *
 *   - primes the pipe to `depth`;
 *   - refills before consuming, so a freed buffer is re-posted before the
 *     consumer touches the completion that freed it;
 *   - consumes strictly in sequence order;
 *   - on an initial submit refusal, or a refusal after the pipe was primed,
 *     drains the in-flight URBs and reads the rest synchronously through
 *     ops->sync_read (the `bulk_read_exact` fallback);
 *   - on a failed URB or an out-of-order protocol violation, cancels and
 *     returns an error without writing anything past the gap.
 *
 * Returns 0 on success (consumed == total), negative otherwise.
 */
int usb_bulk_stream(struct usb_bulk *p, const struct usb_bulk_ops *ops,
                    void *ctx);

#endif /* ODJI_USB_BULK_H */
