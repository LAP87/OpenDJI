/*
 * test_usb_bulk.c — host unit tests for the ordered depth-N bulk-IN pipeline.
 *
 *   gcc -O2 -Wall -Wextra usb_bulk.c test_usb_bulk.c -o test_usb_bulk
 *
 * No hardware, no kernel, no usbfs: the fake device below accepts submits,
 * completes them in a configurable order (FIFO, LIFO or pseudo-random), can
 * return short URBs, can fail one URB, and can refuse a submit.  Every byte
 * it "sends" comes from one contiguous reference stream, so any reordering or
 * duplication in the consumer shows up as a memcmp failure, not as a plausible
 * looking number.
 *
 * The checks that matter:
 *   - out-of-order completions still produce the stream in submission order;
 *   - a short URB is topped up and does not shift the stream;
 *   - a failed URB stops the stream at the gap and nothing after it is written;
 *   - with nbuf == depth+1 a freed buffer is re-posted before the consumer
 *     touches its completion (refill-before-consume);
 *   - a submit refusal falls back to synchronous reads without losing or
 *     duplicating bytes.
 */
#include <stdio.h>
#include <string.h>

#include "usb_bulk.h"

static int checks;
static int failures;

#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        checks++;                                                              \
        if (!(cond)) {                                                         \
            failures++;                                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                        \
            printf(__VA_ARGS__);                                               \
            printf("\n");                                                      \
        }                                                                      \
    } while (0)

#define MAXB        16u
#define CHUNK       1024u
#define MAX_TOTAL   (256u * 1024u)
#define MAX_EVENTS  8192u

enum {
    REAP_FIFO = 0,
    REAP_LIFO = 1,
    REAP_RANDOM = 2
};

enum {
    EV_SUBMIT = 1,
    EV_REAP,
    EV_WRITE,
    EV_SYNC,
    EV_REFUSE,
    EV_CANCEL
};

struct ev {
    int kind;
    ub_u32 seq;
    ub_u32 len;
};

struct fake_urb {
    ub_u32 cookie;
    ub_u32 seq;
    ub_u32 off;
    ub_u32 len;
    ub_u32 actual;
    int status;
};

struct fake {
    struct usb_bulk_buf *bufs;
    ub_u32 nbuf;
    ub_u8 *ref;
    ub_u32 total;
    ub_u32 dev_pos;
    ub_u32 submit_count;

    int submit_fail_at;     /* -1: never; else refuse that submit index   */
    int fail_at;            /* -1: never; else fail that submit index     */
    int short_every;        /* 0: no shorts                               */
    int short_mod;
    ub_u32 short_by;

    int reap_mode;
    ub_u32 rng;

    struct fake_urb pending[MAXB];
    ub_u32 npending;
    ub_u32 buf_seq[MAXB];

    ub_u8 out[MAX_TOTAL];
    ub_u32 out_len;

    struct ev ev[MAX_EVENTS];
    ub_u32 nev;

    int cancel_called;
    int sync_zero_reads;    /* return got=0 for this many sync reads first */
    ub_u8 syncbuf[4096];
};

static ub_u8 g_ref[MAX_TOTAL];
static ub_u8 g_bufdata[MAXB][CHUNK];
static struct usb_bulk_buf g_bufs[MAXB];
static struct fake g_fake;

static void ev_push(struct fake *f, int kind, ub_u32 seq, ub_u32 len)
{
    if (f->nev >= MAX_EVENTS) return;
    f->ev[f->nev].kind = kind;
    f->ev[f->nev].seq  = seq;
    f->ev[f->nev].len  = len;
    f->nev++;
}

static void fake_init(ub_u32 total, ub_u32 nbuf, int reap_mode,
                      int submit_fail_at, int fail_at,
                      int short_every, int short_mod, ub_u32 short_by)
{
    ub_u32 i;

    memset(&g_fake, 0, sizeof(g_fake));
    g_fake.total          = total;
    g_fake.nbuf           = nbuf;
    g_fake.bufs           = g_bufs;
    g_fake.ref            = g_ref;
    g_fake.reap_mode      = reap_mode;
    g_fake.submit_fail_at = submit_fail_at;
    g_fake.fail_at        = fail_at;
    g_fake.short_every    = short_every;
    g_fake.short_mod      = short_mod;
    g_fake.short_by       = short_by;
    g_fake.rng            = 0x12345678u;

    /* One contiguous reference stream; every accepted submit takes the next
     * slice of it, so submission order == stream order by construction. */
    for (i = 0u; i < total; i++) g_ref[i] = (ub_u8)((i * 37u + 11u) & 0xffu);

    for (i = 0u; i < nbuf; i++) {
        g_bufs[i].data = g_bufdata[i];
        g_bufs[i].cap  = CHUNK;
    }
}

static int fake_submit(void *ctx, struct usb_bulk_buf *b)
{
    struct fake *f = ctx;
    ub_u32 idx = f->submit_count;
    ub_u32 off, actual;
    int status = 0;
    struct fake_urb *u;

    if (f->submit_fail_at >= 0 && (int)idx == f->submit_fail_at) {
        ev_push(f, EV_REFUSE, idx, b->len);
        return -1;
    }
    if (f->npending >= MAXB) return -1;

    off    = f->dev_pos;
    actual = b->len;

    if (f->fail_at >= 0 && (int)idx == f->fail_at) {
        status = -32;           /* -EPIPE, the classic bulk stall */
        actual = 0u;
    } else if (f->short_every > 0 &&
               (int)(idx % (ub_u32)f->short_every) == f->short_mod) {
        actual = b->len > f->short_by ? b->len - f->short_by : 0u;
    }

    if (status == 0 && actual > 0u) {
        memcpy(b->data, f->ref + off, actual);
        f->dev_pos += actual;
    }

    u = &f->pending[f->npending];
    u->cookie = b->cookie;
    u->seq    = idx;
    u->off    = off;
    u->len    = b->len;
    u->actual = actual;
    u->status = status;
    f->npending++;

    f->buf_seq[b->cookie] = idx;
    f->submit_count++;
    ev_push(f, EV_SUBMIT, idx, b->len);
    return 0;
}

static int fake_reap(void *ctx, struct usb_bulk_buf *out)
{
    struct fake *f = ctx;
    ub_u32 pick, i;
    struct fake_urb u;

    if (f->npending == 0u) return -1;

    if (f->reap_mode == REAP_FIFO) {
        pick = 0u;
    } else if (f->reap_mode == REAP_LIFO) {
        pick = f->npending - 1u;
    } else {
        f->rng = f->rng * 1103515245u + 12345u;
        pick = (f->rng >> 16) % f->npending;
    }

    u = f->pending[pick];
    for (i = pick; i + 1u < f->npending; i++)
        f->pending[i] = f->pending[i + 1u];
    f->npending--;

    out->cookie = u.cookie;
    out->status = u.status;
    out->actual = u.actual;
    ev_push(f, EV_REAP, u.seq, u.actual);
    return 0;
}

static int fake_write(void *ctx, const ub_u8 *data, ub_u32 len)
{
    struct fake *f = ctx;
    ub_u32 i, seq = 0u;

    for (i = 0u; i < f->nbuf; i++) {
        if (f->bufs[i].data == data) { seq = f->buf_seq[i]; break; }
    }
    if (f->out_len + len > sizeof(f->out)) return -1;
    memcpy(f->out + f->out_len, data, len);
    f->out_len += len;
    ev_push(f, EV_WRITE, seq, len);
    return 0;
}

static int fake_sync_read(void *ctx, ub_u8 *dst, ub_u32 len, ub_u32 *got)
{
    struct fake *f = ctx;
    ub_u32 n = len;

    if (f->sync_zero_reads > 0) {
        f->sync_zero_reads--;
        *got = 0u;
        ev_push(f, EV_SYNC, 0u, 0u);
        return 0;
    }
    if (f->dev_pos + n > f->total) n = f->total - f->dev_pos;
    if (n > 0u) {
        memcpy(dst, f->ref + f->dev_pos, n);
        f->dev_pos += n;
    }
    *got = n;
    ev_push(f, EV_SYNC, 0u, n);
    return 0;
}

static void fake_cancel(void *ctx)
{
    struct fake *f = ctx;
    f->cancel_called = 1;
    f->npending = 0u;
    ev_push(f, EV_CANCEL, 0u, 0u);
}

static int run_ex(struct usb_bulk *p, ub_u32 depth, ub_u32 nbuf, ub_u32 chunk,
                  ub_u32 total, int reap_mode, int submit_fail_at, int fail_at,
                  int short_every, int short_mod, ub_u32 short_by,
                  int sync_zero_reads)
{
    struct usb_bulk_ops ops;

    fake_init(total, nbuf, reap_mode, submit_fail_at, fail_at,
              short_every, short_mod, short_by);
    g_fake.sync_zero_reads = sync_zero_reads;

    if (usb_bulk_init(p, g_bufs, nbuf, depth, chunk, total) != 0) return -99;

    memset(&ops, 0, sizeof(ops));
    ops.submit    = fake_submit;
    ops.reap      = fake_reap;
    ops.cancel    = fake_cancel;
    ops.write     = fake_write;
    ops.sync_read = fake_sync_read;
    ops.sync_buf  = g_fake.syncbuf;
    ops.sync_cap  = (ub_u32)sizeof(g_fake.syncbuf);

    return usb_bulk_stream(p, &ops, &g_fake);
}

static int run(struct usb_bulk *p, ub_u32 depth, ub_u32 nbuf, ub_u32 chunk,
               ub_u32 total, int reap_mode, int submit_fail_at, int fail_at,
               int short_every, int short_mod, ub_u32 short_by)
{
    return run_ex(p, depth, nbuf, chunk, total, reap_mode, submit_fail_at,
                  fail_at, short_every, short_mod, short_by, 0);
}

static void check_stream(const char *what, ub_u32 total)
{
    CHECK(g_fake.out_len == total, "%s: got %u bytes, want %u",
          what, g_fake.out_len, total);
    if (g_fake.out_len == total) {
        CHECK(memcmp(g_fake.out, g_ref, total) == 0,
              "%s: output is not the reference stream (reordered or corrupted)",
              what);
    }
}

/* Count how many REAP events are immediately followed by a SUBMIT. */
static ub_u32 reaps_followed_by_submit(ub_u32 limit)
{
    ub_u32 i, n = 0u;

    for (i = 0u; i + 1u < g_fake.nev && n < limit; i++) {
        if (g_fake.ev[i].kind == EV_REAP) {
            if (g_fake.ev[i + 1u].kind == EV_SUBMIT) n++;
            else break;
        }
    }
    return n;
}

/* Number of times a completion arrived with a lower sequence number than the
 * previous completion.  Non-zero proves the out-of-order tests are real. */
static ub_u32 reap_inversions(void)
{
    ub_u32 i, last = 0u, seen = 0u, inv = 0u;

    for (i = 0u; i < g_fake.nev; i++) {
        if (g_fake.ev[i].kind != EV_REAP) continue;
        if (seen && g_fake.ev[i].seq < last) inv++;
        last = g_fake.ev[i].seq;
        seen = 1u;
    }
    return inv;
}

static void test_in_order_refill_before_consume(void)
{
    struct usb_bulk p;
    ub_u32 total = 40u * CHUNK;
    int rc = run(&p, 4u, 5u, CHUNK, total, REAP_FIFO, -1, -1, 0, 0, 0u);

    CHECK(rc == 0, "in-order: rc=%d", rc);
    check_stream("in-order", total);
    CHECK(p.high_water == 4u, "in-order: high water %u, want 4", p.high_water);
    CHECK(p.fallback_used == 0u, "in-order: must not fall back");
    CHECK(reaps_followed_by_submit(10u) == 10u,
          "in-order: refill must follow each of the first 10 reaps");
}

static void test_out_of_order(void)
{
    ub_u32 total = 64u * CHUNK;
    struct usb_bulk p;
    int rc;

    rc = run(&p, 8u, 9u, CHUNK, total, REAP_LIFO, -1, -1, 0, 0, 0u);
    CHECK(rc == 0, "LIFO: rc=%d", rc);
    check_stream("LIFO", total);
    CHECK(p.high_water == 8u, "LIFO: high water %u, want 8", p.high_water);
    CHECK(reap_inversions() > 0u, "LIFO: completions must really be out of order");

    rc = run(&p, 8u, 9u, CHUNK, total, REAP_RANDOM, -1, -1, 0, 0, 0u);
    CHECK(rc == 0, "random: rc=%d", rc);
    check_stream("random", total);
    CHECK(p.high_water == 8u, "random: high water %u, want 8", p.high_water);
    CHECK(reap_inversions() > 0u, "random: completions must really be out of order");
}

static void test_short_urbs(void)
{
    struct usb_bulk p;
    ub_u32 total = 40u * CHUNK;
    int rc = run(&p, 4u, 5u, CHUNK, total, REAP_FIFO, -1, -1, 3, 2, 17u);

    CHECK(rc == 0, "short: rc=%d", rc);
    check_stream("short", total);
    CHECK(g_fake.submit_count > total / CHUNK,
          "short: expected re-issued URBs (%u submits for %u chunks)",
          g_fake.submit_count, total / CHUNK);
    CHECK(p.consumed == total, "short: consumed %u, want %u", p.consumed, total);
}

static void test_short_out_of_order(void)
{
    struct usb_bulk p;
    ub_u32 total = 48u * CHUNK;
    int rc = run(&p, 6u, 7u, CHUNK, total, REAP_RANDOM, -1, -1, 4, 1, 23u);

    CHECK(rc == 0, "short+random: rc=%d", rc);
    check_stream("short+random", total);
}

static void test_failed_urb(void)
{
    struct usb_bulk p;
    ub_u32 total = 40u * CHUNK;
    ub_u32 want_prefix = 6u * CHUNK;
    int rc = run(&p, 4u, 5u, CHUNK, total, REAP_FIFO, -1, 6, 0, 0, 0u);

    CHECK(rc == -32, "failed URB: rc=%d, want -32", rc);
    CHECK(g_fake.out_len == want_prefix,
          "failed URB: wrote %u bytes, want exactly the %u-byte prefix",
          g_fake.out_len, want_prefix);
    if (g_fake.out_len <= want_prefix) {
        CHECK(memcmp(g_fake.out, g_ref, g_fake.out_len) == 0,
              "failed URB: prefix is not the reference stream");
    }
    CHECK(g_fake.cancel_called, "failed URB: in-flight URBs must be cancelled");
    CHECK(p.error == -32, "failed URB: sticky error %d", p.error);
}

/* A failure that is reaped before some earlier completions must still leave
 * only a correct prefix: the gap is never jumped and nothing after it leaks. */
static void test_failed_urb_out_of_order(void)
{
    struct usb_bulk p;
    ub_u32 total = 40u * CHUNK;
    ub_u32 limit = 6u * CHUNK;
    int rc = run(&p, 6u, 7u, CHUNK, total, REAP_RANDOM, -1, 6, 0, 0, 0u);

    CHECK(rc == -32, "failed URB random: rc=%d, want -32", rc);
    CHECK(g_fake.out_len <= limit,
          "failed URB random: wrote %u bytes past the %u-byte gap",
          g_fake.out_len, limit);
    CHECK(g_fake.out_len % CHUNK == 0u,
          "failed URB random: partial chunk in the output (%u bytes)",
          g_fake.out_len);
    CHECK(memcmp(g_fake.out, g_ref, g_fake.out_len) == 0,
          "failed URB random: output is not a prefix of the reference stream");
    CHECK(g_fake.cancel_called, "failed URB random: URBs must be cancelled");
}

static void test_fallback_initial(void)
{
    struct usb_bulk p;
    ub_u32 total = 12u * CHUNK;
    ub_u32 i;
    int rc = run(&p, 8u, 9u, CHUNK, total, REAP_FIFO, 0, -1, 0, 0, 0u);

    CHECK(rc == 0, "initial fallback: rc=%d", rc);
    check_stream("initial fallback", total);
    CHECK(p.fallback_used == 1u, "initial fallback: flag not set");
    CHECK(p.fallback_bytes == total, "initial fallback: %u bytes, want %u",
          p.fallback_bytes, total);
    CHECK(g_fake.submit_count == 0u, "initial fallback: no submit may be accepted");
    for (i = 0u; i < g_fake.nev; i++) {
        CHECK(g_fake.ev[i].kind != EV_REAP,
              "initial fallback: no async completion expected");
    }
}

static void test_fallback_midstream(void)
{
    struct usb_bulk p;
    ub_u32 total = 40u * CHUNK;
    ub_u32 accepted = 4u * CHUNK;
    int rc = run(&p, 8u, 9u, CHUNK, total, REAP_FIFO, 4, -1, 0, 0, 0u);

    CHECK(rc == 0, "mid-stream fallback: rc=%d", rc);
    check_stream("mid-stream fallback", total);
    CHECK(p.fallback_used == 1u, "mid-stream fallback: flag not set");
    CHECK(p.fallback_bytes == total - accepted,
          "mid-stream fallback: %u bytes, want %u",
          p.fallback_bytes, total - accepted);
    CHECK(g_fake.submit_count == 4u, "mid-stream fallback: %u submits, want 4",
          g_fake.submit_count);
    CHECK(p.high_water == 4u, "mid-stream fallback: high water %u, want 4",
          p.high_water);
}

static void test_fallback_zero_completion(void)
{
    struct usb_bulk p;
    ub_u32 total = 12u * CHUNK;
    int rc = run_ex(&p, 8u, 9u, CHUNK, total, REAP_FIFO, 0, -1, 0, 0, 0u, 1);

    CHECK(rc == 0, "fallback zero completion: rc=%d", rc);
    check_stream("fallback zero completion", total);
    CHECK(p.fallback_used == 1u && p.fallback_bytes == total,
          "fallback zero completion: stats fallback=%u bytes=%u",
          p.fallback_used, p.fallback_bytes);
    CHECK(g_fake.sync_zero_reads == 0, "fallback zero completion: zero read consumed");
}

static void test_fallback_zero_persistent(void)
{
    struct usb_bulk p;
    ub_u32 total = 12u * CHUNK;
    int rc = run_ex(&p, 8u, 9u, CHUNK, total, REAP_FIFO, 0, -1, 0, 0, 0u, 1000010);

    CHECK(rc == -5, "fallback zero persistent: rc=%d, want -5", rc);
    CHECK(g_fake.out_len == 0u, "fallback zero persistent: no bytes written");
    CHECK(p.fallback_used == 1u && p.fallback_bytes == 0u,
          "fallback zero persistent: fallback flag set, no bytes consumed");
}

static void test_no_spare_buffer(void)
{
    struct usb_bulk p;
    ub_u32 total = 40u * CHUNK;
    ub_u32 i, pairs = 0u;
    int rc = run(&p, 4u, 4u, CHUNK, total, REAP_FIFO, -1, -1, 0, 0, 0u);

    CHECK(rc == 0, "no spare: rc=%d", rc);
    check_stream("no spare", total);
    CHECK(p.high_water == 4u, "no spare: high water %u, want 4", p.high_water);

    /* With no spare buffer the driver must consume before it can refill. */
    for (i = 0u; i + 1u < g_fake.nev && pairs < 5u; i++) {
        if (g_fake.ev[i].kind == EV_REAP) {
            CHECK(g_fake.ev[i + 1u].kind == EV_WRITE,
                  "no spare: reap must be followed by consume, got event %d",
                  g_fake.ev[i + 1u].kind);
            pairs++;
        }
    }
    CHECK(pairs == 5u, "no spare: only %u reap/consume pairs seen", pairs);
}

/* Direct state-machine checks, no driver. */
static void test_state_machine(void)
{
    struct usb_bulk p;
    struct usb_bulk_buf *b;
    ub_u32 i;

    fake_init(256u, 4u, REAP_FIFO, -1, -1, 0, 0, 0u);
    CHECK(usb_bulk_init(&p, g_bufs, 4u, 4u, 64u, 256u) == 0, "init");

    for (i = 0u; i < 4u; i++) {
        b = usb_bulk_next(&p);
        CHECK(b != 0, "state: submit %u available", i);
        if (!b) return;
        CHECK(b->len == 64u, "state: len %u", b->len);
        usb_bulk_submitted(&p, b);
    }
    CHECK(p.in_flight == 4u, "state: in flight %u", p.in_flight);
    CHECK(usb_bulk_next(&p) == 0, "state: must not exceed depth");

    /* Complete seq 2 before seq 0/1.  It must not be handed out. */
    CHECK(usb_bulk_reaped(&p, 2u, 0, 64u) != 0, "state: reap seq 2");
    CHECK(usb_bulk_ready(&p) == 0, "state: seq 2 must wait for seq 0");

    /* A stale cookie must be rejected and must not free anything. */
    CHECK(usb_bulk_reaped(&p, 2u, 0, 64u) == 0, "state: double reap rejected");
    CHECK(p.error == -2, "state: double reap must set error -2");
    p.error = 0;

    CHECK(usb_bulk_reaped(&p, 0u, 0, 64u) != 0, "state: reap seq 0");
    b = usb_bulk_ready(&p);
    CHECK(b != 0 && b->seq == 0u, "state: seq 0 is first out");
    if (b) usb_bulk_release(&p, b);
    CHECK(usb_bulk_ready(&p) == 0, "state: seq 1 must wait for its completion");

    CHECK(usb_bulk_reaped(&p, 1u, 0, 64u) != 0, "state: reap seq 1");
    b = usb_bulk_ready(&p);
    CHECK(b != 0 && b->seq == 1u, "state: seq 1 next");
    if (b) usb_bulk_release(&p, b);

    b = usb_bulk_ready(&p);
    CHECK(b != 0 && b->seq == 2u, "state: seq 2 now visible");
    if (b) usb_bulk_release(&p, b);
    CHECK(p.consumed == 192u, "state: consumed %u, want 192", p.consumed);
}

/* A short completion must give the missing bytes back to the issuer. */
static void test_state_machine_short(void)
{
    struct usb_bulk p;
    struct usb_bulk_buf *b;
    ub_u32 i;

    fake_init(256u, 4u, REAP_FIFO, -1, -1, 0, 0, 0u);
    CHECK(usb_bulk_init(&p, g_bufs, 4u, 4u, 64u, 256u) == 0, "init short");

    for (i = 0u; i < 4u; i++) {
        b = usb_bulk_next(&p);
        if (!b) return;
        usb_bulk_submitted(&p, b);
    }
    CHECK(p.issued == 256u, "short: issued %u", p.issued);

    CHECK(usb_bulk_reaped(&p, 0u, 0, 50u) != 0, "short: reap seq 0 short");
    CHECK(p.issued == 242u, "short: issued %u, want 242", p.issued);

    /* The short buffer must be consumed before its slot can carry the
     * deficit; that is the buffer-lifetime invariant, not a bug. */
    b = usb_bulk_ready(&p);
    CHECK(b != 0 && b->seq == 0u, "short: seq 0 is ready");
    if (b) usb_bulk_release(&p, b);

    b = usb_bulk_next(&p);
    CHECK(b != 0 && b->len == 14u,
          "short: re-issue must ask for exactly the 14-byte deficit");
    if (b) usb_bulk_submitted(&p, b);
    CHECK(p.issued == 256u, "short: issued %u after top-up", p.issued);
}

/* A double submit of the same buffer would alias memory the kernel owns. */
static void test_state_machine_double_submit(void)
{
    struct usb_bulk p;
    struct usb_bulk_buf *b;

    fake_init(256u, 4u, REAP_FIFO, -1, -1, 0, 0, 0u);
    CHECK(usb_bulk_init(&p, g_bufs, 4u, 4u, 64u, 256u) == 0, "init dbl");

    b = usb_bulk_next(&p);
    CHECK(b != 0, "dbl: a buffer is available");
    if (!b) return;
    usb_bulk_submitted(&p, b);
    CHECK(p.error == 0, "dbl: first submit is clean");
    usb_bulk_submitted(&p, b);
    CHECK(p.error == -11, "dbl: second submit must set error -11, got %d",
          p.error);
    CHECK(p.in_flight == 1u, "dbl: in flight %u, want 1", p.in_flight);
}

int main(void)
{
    test_in_order_refill_before_consume();
    test_out_of_order();
    test_short_urbs();
    test_short_out_of_order();
    test_failed_urb();
    test_failed_urb_out_of_order();
    test_fallback_initial();
    test_fallback_midstream();
    test_fallback_zero_completion();
    test_fallback_zero_persistent();
    test_no_spare_buffer();
    test_state_machine();
    test_state_machine_short();
    test_state_machine_double_submit();

    printf("\n%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
