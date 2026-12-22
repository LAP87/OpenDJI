/*
 * usb_async.h — opt-in depth-N usbfs backend for s2_sdr_daemon.
 *
 * Reuses the ordered usb_bulk state machine (sdr/usb_bulk.c) behind a small
 * daemon adapter.  Default daemon behavior stays synchronous; the caller must
 * enable this explicitly with --usb-async and provide the syscall callbacks.
 * No libc, no dynamic allocation, single-threaded; one stream at a time.
 */
#ifndef ODJI_USB_ASYNC_H
#define ODJI_USB_ASYNC_H

#include "usb_bulk.h"

#define USB_ASYNC_HDR_DEFAULT_CHUNK 8192u
#define USB_ASYNC_HDR_DEFAULT_DEPTH 8u
#define USB_ASYNC_HDR_MIN_CHUNK     1024u
#define USB_ASYNC_HDR_MAX_CHUNK     65536u
#define USB_ASYNC_HDR_MIN_DEPTH     1u
#define USB_ASYNC_HDR_MAX_DEPTH     32u

struct usb_async_config {
    ub_u32 enabled;
    ub_u32 chunk;
    ub_u32 depth;
};

struct usb_async_stats {
    ub_u64 calls;
    ub_u64 bytes;
    ub_u32 high_water;
    ub_u32 fallbacks;
    ub_u64 fallback_bytes;
    ub_u32 errors;
    ub_s32 last_error;
};

/*
 * Daemon-provided raw syscall callbacks (host tests supply fakes).
 *
 * Contract: ioctl() and bulk() must return the raw Linux syscall result, i.e.
 * a negative errno on failure (-EAGAIN/-EINTR are retried by the reaper), not
 * the libc convention of -1 with errno set.  sleep_us() should block for
 * about `us` microseconds; the reaper rechecks its monotonic deadline.
 */
struct usb_async_io {
    long (*ioctl)(int fd, unsigned long req, void *arg);
    ub_u64 (*now_us)(void);
    void (*sleep_us)(ub_u32 us);
    long (*bulk)(int fd, ub_u32 ep, void *buf, ub_u32 len, ub_u32 timeout_ms);
};

void usb_async_config_init(struct usb_async_config *cfg);

/* Strict unsigned decimal parser: digits only, no sign/spaces/trailing junk. */
int usb_async_parse_u32(const char *s, ub_u32 *out);

/* Validate chunk/depth ranges; returns 0 if valid, -1 otherwise. */
int usb_async_config_validate(const struct usb_async_config *cfg);

/* True for the large bulk-IN payload commands eligible for async reads. */
int usb_async_cmd_supported(ub_u32 cmd, ub_u32 len);

/*
 * Read exactly `total` bytes from ep 0x8b on `fd` into sink(ctx, data, len),
 * preserving byte order.  Returns 0 on success, negative on error (the
 * usb_bulk state-machine error code; -1 for invalid arguments).  On failure
 * the sink may have received only the exact ordered prefix before the failure.
 */
int usb_async_stream(int fd, const struct usb_async_config *cfg, ub_u32 total,
                     ub_u32 timeout_ms, const struct usb_async_io *io,
                     int (*sink)(void *ctx, const ub_u8 *data, ub_u32 len),
                     void *sink_ctx, struct usb_async_stats *stats);

/* True while an incomplete cancel has left kernel-owned URBs in the pool. */
int usb_async_poisoned(void);

/*
 * Clear the poisoned state after the caller has closed the usbfs fd (which
 * kills and reaps any URBs the kernel still owned).  Do not call while the fd
 * that left URBs behind is still open.
 */
void usb_async_reset(void);

#endif /* ODJI_USB_ASYNC_H */
