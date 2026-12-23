/*
 * test_usb_async.c — host tests for the daemon depth-N usbfs adapter.
 * Build: gcc -O2 -Wall -Wextra usb_bulk.c usb_async.c test_usb_async.c
 */
#include <stdio.h>
#include <string.h>
#include "usb_async.h"

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); failures++; } \
} while (0)

#define T_SUBMIT   0x8038550aUL
#define T_DISCARD  0x0000550bUL
#define T_REAP     0x4008550dUL
#define T_BULK     0xc0185502UL
#define T_EAGAIN   11
#define T_URB_BULK 3u

struct test_urb {
    unsigned char type;
    unsigned char endpoint;
    int status;
    unsigned int flags;
    void *buffer;
    int buffer_length;
    int actual_length;
    int start_frame;
    int number_of_packets;
    int error_count;
    unsigned int signr;
    void *usercontext;
};

struct test_bulktransfer {
    ub_u32 ep, len, timeout, pad;
    void *data;
};

struct fake_io {
    struct test_urb urbs[40];
    struct test_urb *submitted[40]; /* pointer passed to SUBMITURB (kernel-owned) */
    int active[40];
    int cancelled[40];
    int order[40];
    int order_len;
    int submit_calls;
    int discard_calls;
    int discard_misses;
    int bulk_calls;
    int reap_calls;
    int sleep_calls;
    unsigned long long now;
    int submit_fail_at;       /* 1-based submit call that fails, 0 none */
    int completion_fail_at;   /* 1-based reap result that reports -32, 0 none */
    int timeout_mode;
    int timeout_reap_calls;
    int fill_on_reap;         /* 1 = fill short-mode at reap, 0 = at submit */
    int short_first_actual;   /* >0 cap first completion actual */
    int total;
    int delivered;
    int submit_offset;
    int completion_count;
    int reap_order;           /* 0 FIFO, 1 LIFO, 2 alternate first/last */
    int sync_fail;
    int sync_zero_once;
    int active_slots;         /* kernel-owned URBs not yet reaped */
    int submit_reuse;         /* SUBMITURB for a still-active slot */
    int fail_sync_if_active;  /* make sync BULK fail while async URBs are live */
    int zero_actual_limit;    /* first N completions report status=0, actual=0 */
};

static ub_u8 pat(int off)
{
    return (ub_u8)(((unsigned)off * 37u + ((unsigned)off >> 8) * 11u + 0x5au) & 0xffu);
}

static void fill_pattern(unsigned char *buf, int off, int len)
{
    int i;
    for (i = 0; i < len; i++) buf[i] = pat(off + i);
}

static long fake_ioctl(struct fake_io *f, unsigned long req, void *arg)
{
    if (req == T_SUBMIT) {
        struct test_urb *u = (struct test_urb *)arg;
        int slot, len;
        f->submit_calls++;
        if (f->submit_fail_at && f->submit_calls == f->submit_fail_at) return -5;
        slot = (int)(unsigned long long)(unsigned long)u->usercontext;
        if (slot < 0 || slot >= 40) return -5;
        if (f->active[slot] || f->submitted[slot]) {
            f->submit_reuse++;
            return -5;
        }
        f->urbs[slot] = *u;
        f->submitted[slot] = u; /* kernel writes completions into this address */
        len = u->buffer_length;
        if (!f->fill_on_reap && u->buffer) {
            fill_pattern((unsigned char *)u->buffer, f->submit_offset, len);
            f->submit_offset += len;
        }
        f->active[slot] = 1;
        f->cancelled[slot] = 0;
        f->active_slots++;
        if (f->order_len >= 40) return -5;
        f->order[f->order_len++] = slot;
        return 0;
    }
    if (req == T_REAP) {
        struct test_urb **out = (struct test_urb **)arg;
        struct test_urb *u;
        int idx, slot, actual, status;
        f->reap_calls++;
        if (f->timeout_mode) {
            f->timeout_reap_calls++;
            return -T_EAGAIN;
        }
        if (f->order_len == 0) return -T_EAGAIN;
        if (f->reap_order == 1) idx = f->order_len - 1;
        else if (f->reap_order == 2 && (f->completion_count & 1)) idx = f->order_len - 1;
        else idx = 0;
        slot = f->order[idx];
        for (int i = idx; i + 1 < f->order_len; i++) f->order[i] = f->order[i + 1];
        f->order_len--;
        f->completion_count++;
        status = 0;
        actual = 0;
        if (f->completion_fail_at && f->completion_count == f->completion_fail_at) {
            status = -32;
            actual = 0;
        } else if (f->cancelled[slot]) {
            status = -2; /* killed URB (usb_kill_urb/ENOENT) */
            actual = 0;
        } else if (f->fill_on_reap) {
            actual = f->urbs[slot].buffer_length;
            if (f->total - f->delivered < actual) actual = f->total - f->delivered;
            if (actual < 0) actual = 0;
            if (f->completion_count <= f->zero_actual_limit) actual = 0;
            if (f->short_first_actual > 0 && f->completion_count == 1 && actual > f->short_first_actual)
                actual = f->short_first_actual;
            if (actual > 0 && f->urbs[slot].buffer)
                fill_pattern((unsigned char *)f->urbs[slot].buffer, f->delivered, actual);
            f->delivered += actual;
        } else {
            actual = f->urbs[slot].buffer_length;
            f->delivered += actual;
        }
        u = f->submitted[slot];
        if (!u) return -5;
        /* Like usbfs processcompl(): update and return the submitted URB. */
        u->status = status;
        u->actual_length = actual;
        u->error_count = 0;
        f->urbs[slot].status = status;
        f->urbs[slot].actual_length = actual;
        f->active[slot] = 0;
        f->cancelled[slot] = 0;
        f->active_slots--;
        f->submitted[slot] = 0;
        *out = u;
        return 0;
    }
    if (req == T_DISCARD) {
        struct test_urb *u = (struct test_urb *)arg;
        int i;
        for (i = 0; i < 40; i++) {
            if (f->active[i] && f->submitted[i] == u) break;
        }
        if (i >= 40) {
            f->discard_misses++;
            return -22; /* EINVAL: not pending */
        }
        f->discard_calls++;
        f->cancelled[i] = 1; /* completion becomes reapable, status -2 */
        return 0;
    }
    if (req == T_BULK) {
        struct test_bulktransfer *bt = (struct test_bulktransfer *)arg;
        int actual;
        f->bulk_calls++;
        if (f->fail_sync_if_active && f->active_slots > 0) return -16;
        if (f->sync_fail) return -5;
        if (f->sync_zero_once) { f->sync_zero_once = 0; return 0; }
        actual = (int)bt->len;
        if (f->total - f->delivered < actual) actual = f->total - f->delivered;
        if (actual < 0) actual = 0;
        if (actual > 0 && bt->data) fill_pattern((unsigned char *)bt->data, f->delivered, actual);
        f->delivered += actual;
        return actual;
    }
    return -22;
}

/* The public callback lacks a ctx argument, so use a single global fake. */
static struct fake_io *g_fake;

static long ioctl_cb(int fd, unsigned long req, void *arg) { (void)fd; return fake_ioctl(g_fake, req, arg); }
static ub_u64 now_cb(void) { return g_fake->now; }
static void sleep_cb(ub_u32 us) { g_fake->sleep_calls++; g_fake->now += us; }
static long bulk_cb(int fd, ub_u32 ep, void *buf, ub_u32 len, ub_u32 tmo)
{
    struct test_bulktransfer bt;
    (void)fd; (void)ep; (void)tmo;
    bt.ep = ep; bt.len = len; bt.timeout = tmo; bt.pad = 0; bt.data = buf;
    return fake_ioctl(g_fake, T_BULK, &bt);
}

static const struct usb_async_io g_io = { ioctl_cb, now_cb, sleep_cb, bulk_cb };

struct sink_buf {
    unsigned char data[200000];
    ub_u32 len;
    ub_u32 fail_after;
};

static int sink_cb(void *ctx, const ub_u8 *data, ub_u32 len)
{
    struct sink_buf *s = (struct sink_buf *)ctx;
    if (s->fail_after && s->len >= s->fail_after) return -1;
    if (s->len + len > sizeof(s->data)) return -1;
    memcpy(s->data + s->len, data, len);
    s->len += len;
    return 0;
}

struct check_sink {
    ub_u32 off;
    int bad;
};

static int check_sink_cb(void *ctx, const ub_u8 *data, ub_u32 len)
{
    struct check_sink *s = (struct check_sink *)ctx;
    for (ub_u32 i = 0u; i < len; i++) {
        if (data[i] != pat((int)(s->off + i))) s->bad = 1;
    }
    s->off += len;
    return 0;
}

static void reset_fake(struct fake_io *f)
{
    memset(f, 0, sizeof(*f));
    f->now = 1000000ULL;
    g_fake = f;
}

static void check_pattern(const struct sink_buf *s, int total, const char *label)
{
    int ok = (s->len == (ub_u32)total);
    if (ok) {
        for (int i = 0; i < total; i++)
            if (s->data[i] != pat(i)) { ok = 0; break; }
    }
    CHECK(ok, label);
}

static void test_config_and_parse(void)
{
    struct usb_async_config c;
    ub_u32 v = 0;
    usb_async_config_init(&c);
    CHECK(c.enabled == 0u && c.chunk == 8192u && c.depth == 8u, "config defaults");
    CHECK(usb_async_config_validate(&c) == 0, "default valid");
    CHECK(usb_async_parse_u32("8192", &v) == 0 && v == 8192u, "parse 8192");
    CHECK(usb_async_parse_u32("0002048", &v) == 0 && v == 2048u, "parse leading zeros");
    CHECK(usb_async_parse_u32("0", &v) == 0 && v == 0u, "parse 0");
    CHECK(usb_async_parse_u32("", &v) != 0, "reject empty");
    CHECK(usb_async_parse_u32("12x", &v) != 0, "reject trailing");
    CHECK(usb_async_parse_u32("-1", &v) != 0, "reject negative");
    CHECK(usb_async_parse_u32(" 12", &v) != 0, "reject spaces");
    CHECK(usb_async_parse_u32("99999999999999999999", &v) != 0, "reject overflow");
    c.chunk = 1023u; CHECK(usb_async_config_validate(&c) != 0, "reject chunk small");
    c.chunk = 65537u; CHECK(usb_async_config_validate(&c) != 0, "reject chunk large");
    c.chunk = 65536u; c.depth = 0u; CHECK(usb_async_config_validate(&c) != 0, "reject depth 0");
    c.depth = 33u; CHECK(usb_async_config_validate(&c) != 0, "reject depth 33");
    c.depth = 32u; CHECK(usb_async_config_validate(&c) == 0, "accept max");
    CHECK(usb_async_cmd_supported(5u, 16384u) == 1, "capture supported");
    CHECK(usb_async_cmd_supported(12u, 0x1e0000u) == 1, "i8 supported");
    CHECK(usb_async_cmd_supported(13u, 0x1e0000u) == 1, "raw supported");
    CHECK(usb_async_cmd_supported(15u, 0x180000u) == 1, "ap8 supported");
    CHECK(usb_async_cmd_supported(5u, 16383u) == 0, "small stays sync");
    CHECK(usb_async_cmd_supported(2u, 0x1e0000u) == 0, "r32 not async");
}

static void test_async_out_of_order(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 1024 * 9 + 321;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.fill_on_reap = 0;
    f.reap_order = 2; /* alternate first/last: out-of-order completions */
    f.total = total;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 4u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == 0, "pure async rc");
    check_pattern(&s, total, "pure async pattern");
    CHECK(st.calls == 1u && st.bytes == (ub_u64)total, "pure async stats bytes");
    CHECK(st.high_water == 4u, "pure async high water == depth");
    CHECK(st.fallbacks == 0u && st.fallback_bytes == 0u && st.errors == 0u, "pure async no fallback/error");
    CHECK(f.bulk_calls == 0, "pure async no sync bulk");
    CHECK(f.submit_calls >= 10, "pure async submitted chunks");
}

static void test_initial_submit_refusal(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 5000;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    f.submit_fail_at = 1;
    f.sync_zero_once = 1;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 4u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == 0, "initial refusal fallback rc");
    check_pattern(&s, total, "initial refusal pattern");
    CHECK(st.fallbacks == 1u && st.fallback_bytes == (ub_u32)total, "initial refusal fallback stats");
    CHECK(st.high_water == 0u && f.bulk_calls >= 2, "initial refusal retries zero sync read");
}

static void test_mid_stream_refusal(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 5000;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    f.submit_fail_at = 5; /* depth=4 primes four URBs; the refill fails */
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 4u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == 0, "mid refusal rc");
    check_pattern(&s, total, "mid refusal pattern");
    CHECK(st.fallbacks == 1u && st.fallback_bytes == 904u, "mid refusal fallback bytes");
    CHECK(st.high_water == 4u && f.bulk_calls >= 1, "mid refusal async prefix + sync");
}

static void test_failed_urb_prefix(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 8192;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    f.completion_fail_at = 3; /* third completion is -32 */
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 4u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == -32, "failed urb rc");
    CHECK(s.len == 2048u, "only prefix before gap delivered");
    CHECK(st.errors == 1u && st.last_error == -32, "failed urb error stats");
    CHECK(f.discard_calls > 0 && f.discard_misses == 0, "failed urb cancels in-flight");
}

static void test_reap_timeout_cancel_poison(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st, st2;
    struct sink_buf s;
    unsigned long long t0;
    int submits_before, bulk_before;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    memset(&st2, 0, sizeof(st2));
    reset_fake(&f);
    f.total = 4096;
    f.timeout_mode = 1;
    t0 = f.now;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 2u;
    CHECK(usb_async_stream(4, &c, 4096, 1u, &g_io, sink_cb, &s, &st) == -1, "timeout rc");
    CHECK(s.len == 0u, "timeout no bytes");
    CHECK(f.discard_calls == 2 && f.discard_misses == 0, "timeout discards both URBs");
    CHECK(f.now - t0 < 5000ULL, "timeout reap polls bounded by fake clock");
    CHECK(st.errors == 1u && st.last_error == -1, "timeout error stats");
    /* Incomplete cancel poisons the static pool: no syscalls until reset. */
    f.timeout_mode = 0;
    submits_before = f.submit_calls;
    bulk_before = f.bulk_calls;
    CHECK(usb_async_poisoned() == 1, "poison flag visible to daemon");
    CHECK(usb_async_stream(4, &c, 4096, 1000u, &g_io, sink_cb, &s, &st2) == -16,
          "poisoned adapter rejects stream");
    CHECK(f.submit_calls == submits_before && f.bulk_calls == bulk_before,
          "poisoned adapter makes no syscalls");
    CHECK(st2.errors == 1u && st2.last_error == -16, "poisoned stats");
    /* After the caller closes the fd and resets, the pool is reusable. */
    usb_async_reset();
    CHECK(usb_async_poisoned() == 0, "poison cleared by reset");
    reset_fake(&f);
    f.total = 4096;
    memset(&s, 0, sizeof(s));
    memset(&st2, 0, sizeof(st2));
    CHECK(usb_async_stream(4, &c, 4096, 1000u, &g_io, sink_cb, &s, &st2) == 0,
          "post-reset stream rc");
    check_pattern(&s, 4096, "post-reset pattern");
    CHECK(st2.errors == 0u && f.discard_calls == 0, "post-reset clean");
}

static void test_sink_error_cancel(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    memset(&s, 0, sizeof(s));
    s.fail_after = 1024u;
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = 4096;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 2u;
    CHECK(usb_async_stream(4, &c, 4096, 1000u, &g_io, sink_cb, &s, &st) == -6, "sink error rc");
    CHECK(s.len == 1024u, "sink error ordered prefix");
    CHECK(f.discard_calls > 0 && f.discard_misses == 0 && st.errors == 1u,
          "sink error cancel/stats");
}

static void test_short_urb_fifo(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 4096;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    f.fill_on_reap = 1;
    f.reap_order = 0;
    f.short_first_actual = 700;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 2u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == 0, "short URB rc");
    check_pattern(&s, total, "short URB byte order");
    CHECK(st.high_water == 2u && st.errors == 0u && st.fallbacks == 0u, "short URB stats");
}

static void test_max_depth_and_chunk(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total;

    /* depth 32 (33-buffer pool): high water reaches 32 and order stays exact. */
    total = 33 * 1024 + 500;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 32u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == 0, "depth32 rc");
    check_pattern(&s, total, "depth32 pattern");
    CHECK(st.high_water == 32u, "depth32 high water");

    /* chunk 65536 (max): three chunks for 2*65536+123 bytes. */
    total = 2 * 65536 + 123;
    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 65536u; c.depth = 2u;
    CHECK(usb_async_stream(4, &c, total, 1000u, &g_io, sink_cb, &s, &st) == 0, "chunk65536 rc");
    check_pattern(&s, total, "chunk65536 pattern");
    CHECK(st.high_water == 2u && f.submit_calls == 3, "chunk65536 chunks/high water");
}

static void test_sync_after_async_has_no_pending_urbs(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    unsigned char next[16];
    int total = 100000;
    long n;

    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    usb_async_reset();
    f.total = total + (int)sizeof(next);
    f.fill_on_reap = 0;
    f.reap_order = 2; /* out of order */
    f.fail_sync_if_active = 1;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 4u;
    CHECK(usb_async_stream(4, &c, (ub_u32)total, 1000u, &g_io, sink_cb, &s, &st) == 0,
          "sync-after-async stream rc");
    check_pattern(&s, total, "sync-after-async stream pattern");
    CHECK(f.active_slots == 0 && f.order_len == 0 && f.submit_reuse == 0,
          "all async URBs reaped before success");
    CHECK(usb_async_poisoned() == 0, "successful stream not poisoned");
    CHECK(st.errors == 0u && st.fallbacks == 0u && st.bytes == (ub_u64)total,
          "sync-after-async stream stats");

    /* A synchronous bulk transfer must not see any kernel-owned async URB. */
    n = bulk_cb(4, 0x8bu, next, (ub_u32)sizeof(next), 500u);
    CHECK(n == (long)sizeof(next), "sync bulk after async succeeds");
    CHECK(next[0] == pat(total) && next[15] == pat(total + 15),
          "sync bulk after async preserves stream offset");
    CHECK(f.bulk_calls == 1 && f.active_slots == 0, "sync call saw no active async URB");
}

static void test_consecutive_async_streams_cumulative_stats(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s1, s2;
    int total1 = 5000, total2 = 7000;

    memset(&s1, 0, sizeof(s1));
    memset(&s2, 0, sizeof(s2));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total1 + total2;
    f.fill_on_reap = 0;
    f.reap_order = 2;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 4u;
    CHECK(usb_async_stream(4, &c, (ub_u32)total1, 1000u, &g_io, sink_cb, &s1, &st) == 0,
          "first consecutive stream rc");
    CHECK(f.active_slots == 0 && f.order_len == 0, "first stream drained");
    CHECK(usb_async_stream(4, &c, (ub_u32)total2, 1000u, &g_io, sink_cb, &s2, &st) == 0,
          "second consecutive stream rc");
    check_pattern(&s1, total1, "first consecutive stream pattern");
    CHECK(s2.len == (ub_u32)total2, "second consecutive stream length");
    for (int i = 0; i < total2; i++) {
        if (s2.data[i] != pat(total1 + i)) {
            CHECK(0, "second consecutive stream continuation pattern");
            break;
        }
    }
    CHECK(st.calls == 2u && st.bytes == (ub_u64)(total1 + total2) &&
          st.errors == 0u && st.fallbacks == 0u, "cumulative async stats");
    CHECK(f.active_slots == 0 && f.order_len == 0, "second stream drained");
}

static void test_live_shape_8192x8_async_then_sync(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct check_sink cs;
    unsigned char next[16];
    const ub_u32 total = 0x001e0000u; /* live host16 window */
    long n;

    memset(&st, 0, sizeof(st));
    memset(&cs, 0, sizeof(cs));
    reset_fake(&f);
    usb_async_reset();
    f.total = (int)total + (int)sizeof(next);
    f.fill_on_reap = 0;
    f.reap_order = 2;
    f.fail_sync_if_active = 1;
    usb_async_config_init(&c);
    c.enabled = 1u; c.chunk = 8192u; c.depth = 8u;
    CHECK(usb_async_stream(4, &c, total, 3000u, &g_io, check_sink_cb, &cs, &st) == 0,
          "live 8192x8 async stream rc");
    CHECK(cs.off == total && !cs.bad, "live 8192x8 byte order");
    CHECK(st.calls == 1u && st.bytes == (ub_u64)total && st.high_water == 8u &&
          st.errors == 0u && st.fallbacks == 0u, "live 8192x8 stats");
    CHECK(f.active_slots == 0 && f.order_len == 0 && f.submit_reuse == 0,
          "live 8192x8 drained");
    n = bulk_cb(4, 0x8bu, next, (ub_u32)sizeof(next), 500u);
    CHECK(n == (long)sizeof(next) && next[0] == pat((int)total) &&
          next[15] == pat((int)total + 15), "live 8192x8 sync command after stream");
}

static void test_zero_length_completion_tops_up(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 4096;

    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = total;
    f.fill_on_reap = 1;
    f.reap_order = 0;
    f.zero_actual_limit = 1;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 2u;
    CHECK(usb_async_stream(4, &c, (ub_u32)total, 1000u, &g_io, sink_cb, &s, &st) == 0,
          "zero-length completion rc");
    check_pattern(&s, total, "zero-length completion pattern");
    CHECK(st.errors == 0u && st.bytes == (ub_u64)total, "zero-length completion stats");
    CHECK(f.completion_count > total / 1024, "zero-length completion re-submitted");
    CHECK(f.active_slots == 0 && f.order_len == 0, "zero-length completion drained");
}

static void test_zero_only_completion_error(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    int total = 4096;

    memset(&s, 0, sizeof(s));
    memset(&st, 0, sizeof(st));
    reset_fake(&f);
    usb_async_reset();
    f.total = total;
    f.fill_on_reap = 1;
    f.zero_actual_limit = 1000000;
    usb_async_config_init(&c); c.enabled = 1u; c.chunk = 1024u; c.depth = 2u;
    CHECK(usb_async_stream(4, &c, (ub_u32)total, 1000u, &g_io, sink_cb, &s, &st) == -9,
          "persistent zero completion returns -9");
    CHECK(s.len == 0u, "persistent zero completion delivers no bytes");
    CHECK(st.errors == 1u && st.last_error == -9, "persistent zero completion stats");
    CHECK(f.active_slots == 0 && f.order_len == 0, "persistent zero completion cancels/reaps");
    CHECK(usb_async_poisoned() == 0, "complete cancel does not poison");
}

static void test_disabled_and_sync_fail(void)
{
    struct fake_io f;
    struct usb_async_config c;
    struct usb_async_stats st;
    struct sink_buf s;
    memset(&s, 0, sizeof(s)); memset(&st, 0, sizeof(st));
    reset_fake(&f);
    f.total = 100;
    usb_async_config_init(&c);
    CHECK(usb_async_stream(4, &c, 100, 1000u, &g_io, sink_cb, &s, &st) == -1, "disabled rejected");
    c.enabled = 1u; c.chunk = 1024u; c.depth = 1u;
    f.sync_fail = 1; f.submit_fail_at = 1;
    CHECK(usb_async_stream(4, &c, 100, 1000u, &g_io, sink_cb, &s, &st) < 0, "sync failure rc");
    CHECK(f.bulk_calls >= 1, "sync failure called bulk");
}

int main(void)
{
    test_config_and_parse();
    test_async_out_of_order();
    test_initial_submit_refusal();
    test_mid_stream_refusal();
    test_failed_urb_prefix();
    test_reap_timeout_cancel_poison();
    test_sink_error_cancel();
    test_short_urb_fifo();
    test_max_depth_and_chunk();
    test_sync_after_async_has_no_pending_urbs();
    test_live_shape_8192x8_async_then_sync();
    test_consecutive_async_streams_cumulative_stats();
    test_zero_length_completion_tops_up();
    test_zero_only_completion_error();
    test_disabled_and_sync_fail();
    if (failures) {
        printf("usb_async tests: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("usb_async tests: all checks passed\n");
    return 0;
}
