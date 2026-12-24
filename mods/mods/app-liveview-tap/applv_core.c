/*
 * applv_core.c — pure helpers for app-liveview-tap (MIT, original).
 */
#include "applv_core.h"

#include <stdio.h>
#include <string.h>

/*
 * Built-in vc8000e sequence headers.
 *
 * N3 (Goggles N3, fw 0900): 40 bytes, SPS 28 bytes + PPS 4 bytes + two
 * 4-byte start codes. SPS VUI timing = 60 fps. Measured on N3 hardware by
 * the E420Z reference (MIT): mods/h264/videoout.c / docs/GSTREAM.md.
 *
 * G3 (Goggles 3): 39 bytes, SPS 27 bytes + PPS 4 bytes + two 4-byte start
 * codes. SPS VUI timing = 30 fps. Captured on Goggles 3 hardware by
 * third-eye (PROTOCOL.md §5.1, pryer/h264.py GOGGLES3_PARAMETER_SETS) and
 * consistent with the G3 encoder log "append sps/pps ... EXTRA SIZE:39".
 * Both are High profile (100), level 5.2 (52), 1920x1080, same PPS
 * (68 ee 3c b0, CABAC, transform_8x8_mode).
 */
const uint8_t APPLV_SPS_PPS_N3[] = {
    0x00, 0x00, 0x00, 0x01, 0x67, 0x64, 0x00, 0x34,
    0xac, 0x4d, 0x00, 0xf0, 0x04, 0x4f, 0xcb, 0x35,
    0x01, 0x01, 0x01, 0x40, 0x00, 0x00, 0x03, 0x00,
    0x40, 0x00, 0x00, 0x1e, 0x03, 0xc7, 0x0c, 0xa8,
    0x00, 0x00, 0x00, 0x01, 0x68, 0xee, 0x3c, 0xb0
};
const size_t APPLV_SPS_PPS_N3_LEN = sizeof(APPLV_SPS_PPS_N3);

const uint8_t APPLV_SPS_PPS_G3[] = {
    0x00, 0x00, 0x00, 0x01, 0x67, 0x64, 0x00, 0x34,
    0xac, 0x4d, 0x00, 0xf0, 0x04, 0x4f, 0xcb, 0x35,
    0x01, 0x01, 0x01, 0x40, 0x00, 0x00, 0xfa, 0x00,
    0x00, 0x3a, 0x98, 0x03, 0xc7, 0x0c, 0xa8,
    0x00, 0x00, 0x00, 0x01, 0x68, 0xee, 0x3c, 0xb0
};
const size_t APPLV_SPS_PPS_G3_LEN = sizeof(APPLV_SPS_PPS_G3);

const char *applv_profile_name(applv_profile_t profile)
{
    switch (profile) {
    case APPLV_PROFILE_N3: return "n3";
    case APPLV_PROFILE_G3: return "g3";
    case APPLV_PROFILE_CUSTOM: return "custom";
    case APPLV_PROFILE_STREAM: return "stream";
    default: return "unknown";
    }
}

int applv_profile_header(applv_profile_t profile, applv_header_t *out)
{
    if (!out) return 0;
    switch (profile) {
    case APPLV_PROFILE_N3:
        out->data = APPLV_SPS_PPS_N3;
        out->len = APPLV_SPS_PPS_N3_LEN;
        out->name = "n3";
        return 1;
    case APPLV_PROFILE_G3:
        out->data = APPLV_SPS_PPS_G3;
        out->len = APPLV_SPS_PPS_G3_LEN;
        out->name = "g3";
        return 1;
    default:
        return 0;
    }
}

applv_profile_t applv_profile_for_model(const char *model, applv_header_t *out)
{
    applv_profile_t p = APPLV_PROFILE_N3;
    if (model && strstr(model, "zv902"))
        p = APPLV_PROFILE_G3;
    applv_profile_header(p, out);
    return p;
}

/* ---- Annex-B helpers ---------------------------------------------------- */

typedef void (*nal_cb_t)(void *ud, const uint8_t *payload, size_t len,
                         int type);

/* Find the next Annex-B start code at or after `from`.
 * Returns 1 and fills the pos and sc_len out-parameters when found. */
static int find_start_code(const uint8_t *data, size_t len, size_t from,
                           size_t *pos, size_t *sc_len)
{
    size_t i = from;
    while (i + 3 <= len) {
        if (data[i] == 0 && data[i + 1] == 0) {
            if (data[i + 2] == 1) {
                *pos = i;
                *sc_len = 3;
                return 1;
            }
            if (i + 4 <= len && data[i + 2] == 0 && data[i + 3] == 1) {
                *pos = i;
                *sc_len = 4;
                return 1;
            }
        }
        i++;
    }
    return 0;
}

static void scan_annexb(const uint8_t *data, size_t len, nal_cb_t cb,
                        void *ud)
{
    size_t pos = 0, sc = 0;
    if (!data || !len)
        return;
    if (!find_start_code(data, len, 0, &pos, &sc))
        return;

    for (;;) {
        size_t start = pos + sc;
        size_t next_pos = 0, next_sc = 0;
        size_t end;
        if (start < len && start <= len) {
            int next = find_start_code(data, len, start, &next_pos, &next_sc);
            end = next ? next_pos : len;
            if (end > start) {
                size_t plen = end - start;
                /* Tolerate zero padding between a NAL and the next start code. */
                while (plen > 0 && data[start + plen - 1] == 0)
                    plen--;
                if (plen > 0)
                    cb(ud, data + start, plen, data[start] & 0x1f);
            }
            if (!next)
                break;
            pos = next_pos;
            sc = next_sc;
        } else {
            break;
        }
    }
}

typedef struct {
    applv_nal_summary_t *s;
} scan_ctx_t;

static void scan_cb(void *ud, const uint8_t *p, size_t n, int type)
{
    scan_ctx_t *c = ud;
    applv_nal_summary_t *s = c->s;
    (void)p;
    (void)n;
    switch (type) {
    case 1:
        s->nal_slice++;
        s->has_vcl = 1;
        break;
    case 5:
        s->nal_idr++;
        s->has_idr = 1;
        s->has_vcl = 1;
        break;
    case 7:
        s->nal_sps++;
        s->has_sps = 1;
        break;
    case 8:
        s->nal_pps++;
        s->has_pps = 1;
        break;
    case 9:
        s->nal_aud++;
        s->has_aud = 1;
        break;
    default:
        s->nal_other++;
        break;
    }
}

void applv_scan_nals(const uint8_t *data, size_t len,
                     applv_nal_summary_t *out)
{
    applv_nal_summary_t tmp;
    scan_ctx_t ctx;
    memset(&tmp, 0, sizeof tmp);
    if (!out)
        return;
    ctx.s = &tmp;
    scan_annexb(data, len, scan_cb, &ctx);
    *out = tmp;
}

void applv_cfg_extract_init(applv_cfg_extract_t *e)
{
    if (e)
        memset(e, 0, sizeof *e);
}

typedef struct {
    applv_cfg_extract_t *e;
    uint8_t *cfg;
    size_t cap;
    size_t *cfg_len;
    int done;
} cfg_ctx_t;

static void cfg_cb(void *ud, const uint8_t *p, size_t n, int type)
{
    cfg_ctx_t *c = ud;
    applv_cfg_extract_t *e = c->e;
    if (c->done)
        return;
    if (type == 7) {
        if (n == 0 || n + 4 > sizeof e->sps) {
            e->have_sps = 0;
            e->sps_len = 0;
            return;
        }
        e->sps[0] = 0;
        e->sps[1] = 0;
        e->sps[2] = 0;
        e->sps[3] = 1;
        memcpy(e->sps + 4, p, n);
        e->sps_len = n + 4;
        e->have_sps = 1;
    } else if (type == 8 && e->have_sps && n > 0) {
        if (e->sps_len + 4 + n > c->cap)
            return;
        memcpy(c->cfg, e->sps, e->sps_len);
        c->cfg[e->sps_len] = 0;
        c->cfg[e->sps_len + 1] = 0;
        c->cfg[e->sps_len + 2] = 0;
        c->cfg[e->sps_len + 3] = 1;
        memcpy(c->cfg + e->sps_len + 4, p, n);
        *c->cfg_len = e->sps_len + 4 + n;
        c->done = 1;
    }
}

int applv_cfg_extract_feed(applv_cfg_extract_t *e, const uint8_t *data,
                           size_t len, uint8_t *cfg, size_t cfg_cap,
                           size_t *cfg_len)
{
    cfg_ctx_t ctx;
    if (!e || !cfg || !cfg_len)
        return 0;
    ctx.e = e;
    ctx.cfg = cfg;
    ctx.cap = cfg_cap;
    ctx.cfg_len = cfg_len;
    ctx.done = 0;
    *cfg_len = 0;
    scan_annexb(data, len, cfg_cb, &ctx);
    return ctx.done;
}

/* ---- ring --------------------------------------------------------------- */

void applv_ring_init(applv_ring_t *r, uint8_t *storage, size_t cap)
{
    if (!r)
        return;
    r->buf = storage;
    r->cap = storage ? cap : 0;
    r->head = 0;
    r->tail = 0;
}

void applv_ring_reset(applv_ring_t *r)
{
    if (!r)
        return;
    r->head = 0;
    r->tail = 0;
}

size_t applv_ring_used(const applv_ring_t *r)
{
    if (!r || r->head < r->tail)
        return 0;
    return (size_t)(r->head - r->tail);
}

int applv_ring_append(applv_ring_t *r, const uint8_t *data, size_t len)
{
    size_t used;
    size_t pos, first;
    if (!r || !r->buf || !r->cap)
        return 0;
    if (len == 0)
        return 1;
    if (!data || len > r->cap)
        return 0;
    used = applv_ring_used(r);
    if (used > r->cap - len)
        return 0;
    pos = (size_t)(r->head % r->cap);
    first = r->cap - pos;
    if (first > len)
        first = len;
    memcpy(r->buf + pos, data, first);
    if (len > first)
        memcpy(r->buf, data + first, len - first);
    r->head += len;
    return 1;
}

size_t applv_ring_read(applv_ring_t *r, uint8_t *dst, size_t max)
{
    size_t used, n, pos, first;
    if (!r || !r->buf || !r->cap || !dst || max == 0)
        return 0;
    used = applv_ring_used(r);
    n = used < max ? used : max;
    if (n == 0)
        return 0;
    pos = (size_t)(r->tail % r->cap);
    first = r->cap - pos;
    if (first > n)
        first = n;
    memcpy(dst, r->buf + pos, first);
    if (n > first)
        memcpy(dst + first, r->buf, n - first);
    r->tail += n;
    return n;
}

int applv_format_stats(char *out, size_t cap, const applv_stats_t *s)
{
    if (!out || !cap || !s)
        return -1;
    return snprintf(out, cap,
                    "armed=%d client=%d frames=%u bytes=%llu dropped=%llu "
                    "sent=%llu sps=%u pps=%u idr=%u slices=%u aud=%u "
                    "profile=%s\n",
                    s->armed ? 1 : 0, s->client ? 1 : 0, s->frames,
                    (unsigned long long)s->bytes,
                    (unsigned long long)s->dropped,
                    (unsigned long long)s->sent,
                    s->nal_sps, s->nal_pps, s->nal_idr, s->nal_slice,
                    s->nal_aud, applv_profile_name(s->profile));
}
