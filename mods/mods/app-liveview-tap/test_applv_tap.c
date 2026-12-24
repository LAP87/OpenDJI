/*
 * Host test for app-liveview-tap (x86-64, no device, no vendor libs).
 * Covers the built-in N3/G3 headers, Annex-B scanning, SPS/PPS extraction,
 * ring behaviour, stats formatting and the OMX reader against a fake core.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ODJI_APPLV_TEST 1
#include "applv_core.h"
#include "applv_omx.h"

static void test_headers(void)
{
    applv_header_t h;
    applv_profile_t p;

    assert(APPLV_SPS_PPS_N3_LEN == 40);
    assert(APPLV_SPS_PPS_G3_LEN == 39);
    assert(APPLV_SPS_PPS_N3[0] == 0 && APPLV_SPS_PPS_N3[1] == 0 &&
           APPLV_SPS_PPS_N3[2] == 0 && APPLV_SPS_PPS_N3[3] == 1 &&
           APPLV_SPS_PPS_N3[4] == 0x67);
    assert(APPLV_SPS_PPS_G3[0] == 0 && APPLV_SPS_PPS_G3[1] == 0 &&
           APPLV_SPS_PPS_G3[2] == 0 && APPLV_SPS_PPS_G3[3] == 1 &&
           APPLV_SPS_PPS_G3[4] == 0x67);
    /* The only content difference is the SPS VUI timing (N3 60 fps, G3 30 fps). */
    assert(APPLV_SPS_PPS_N3[22] == 0x03);
    assert(APPLV_SPS_PPS_G3[22] == 0xfa);
    assert(memcmp(APPLV_SPS_PPS_N3 + 32, APPLV_SPS_PPS_G3 + 31, 8) == 0);

    applv_nal_summary_t n3s, g3s;
    applv_scan_nals(APPLV_SPS_PPS_N3, APPLV_SPS_PPS_N3_LEN, &n3s);
    applv_scan_nals(APPLV_SPS_PPS_G3, APPLV_SPS_PPS_G3_LEN, &g3s);
    assert(n3s.nal_sps == 1 && n3s.nal_pps == 1 && n3s.nal_idr == 0);
    assert(g3s.nal_sps == 1 && g3s.nal_pps == 1 && g3s.nal_idr == 0);

    p = applv_profile_for_model("e3t_zv300", &h);
    assert(p == APPLV_PROFILE_N3);
    assert(h.len == 40 && strcmp(h.name, "n3") == 0);
    p = applv_profile_for_model("e3t_zv902", &h);
    assert(p == APPLV_PROFILE_G3);
    assert(h.len == 39 && strcmp(h.name, "g3") == 0);
    p = applv_profile_for_model("unknown", &h);
    assert(p == APPLV_PROFILE_N3 && h.len == 40);
    printf("  headers/profile selection: OK\n");
}

static void test_nals(void)
{
    const uint8_t au[] = {
        0, 0, 0, 1, 0x67, 0x64, 0x00, 0x34,
        0, 0, 0, 1, 0x68, 0xee, 0x3c, 0xb0,
        0, 0, 0, 1, 0x09, 0x10,
        0, 0, 0, 1, 0x65, 0x88, 0x84, 0x00,
        0, 0, 1, 0x41, 0x9a,
        0, 0, 1, 0x09, 0x30
    };
    applv_nal_summary_t s;
    applv_scan_nals(au, sizeof au, &s);
    assert(s.nal_sps == 1 && s.has_sps);
    assert(s.nal_pps == 1 && s.has_pps);
    assert(s.nal_idr == 1 && s.has_idr);
    assert(s.nal_slice == 1 && s.has_vcl);
    assert(s.nal_aud == 2 && s.has_aud);
    assert(s.nal_other == 0);
    printf("  Annex-B NAL scan (3/4-byte start codes): OK\n");
}

static void test_cfg_extract(void)
{
    /* Same SPS/PPS in one buffer, with 3-byte start codes and an IDR after it. */
    uint8_t buf[128];
    size_t n = 0, clen = 0;
    const uint8_t g3_sps[] = {
        0x67, 0x64, 0x00, 0x34, 0xac, 0x4d, 0x00, 0xf0, 0x04, 0x4f,
        0xcb, 0x35, 0x01, 0x01, 0x01, 0x40, 0x00, 0x00, 0xfa, 0x00,
        0x00, 0x3a, 0x98, 0x03, 0xc7, 0x0c, 0xa8
    };
    const uint8_t pps[] = { 0x68, 0xee, 0x3c, 0xb0 };
    applv_cfg_extract_t e;
    uint8_t cfg[APPLV_MAX_HEADER];

    buf[n++] = 0; buf[n++] = 0; buf[n++] = 1;
    memcpy(buf + n, g3_sps, sizeof g3_sps); n += sizeof g3_sps;
    buf[n++] = 0; buf[n++] = 0; buf[n++] = 1;
    memcpy(buf + n, pps, sizeof pps); n += sizeof pps;
    buf[n++] = 0; buf[n++] = 0; buf[n++] = 1; buf[n++] = 0x65; buf[n++] = 0x88;

    applv_cfg_extract_init(&e);
    assert(applv_cfg_extract_feed(&e, buf, n, cfg, sizeof cfg, &clen) == 1);
    assert(clen == APPLV_SPS_PPS_G3_LEN);
    assert(memcmp(cfg, APPLV_SPS_PPS_G3, clen) == 0);

    /* SPS in one buffer, PPS in the next (N3 bytes). */
    applv_cfg_extract_init(&e);
    n = 0;
    buf[n++] = 0; buf[n++] = 0; buf[n++] = 1;
    memcpy(buf + n, APPLV_SPS_PPS_N3 + 4, 28); n += 28;
    assert(applv_cfg_extract_feed(&e, buf, n, cfg, sizeof cfg, &clen) == 0);
    n = 0;
    buf[n++] = 0; buf[n++] = 0; buf[n++] = 1;
    memcpy(buf + n, APPLV_SPS_PPS_N3 + 36, 4); n += 4;
    assert(applv_cfg_extract_feed(&e, buf, n, cfg, sizeof cfg, &clen) == 1);
    assert(clen == APPLV_SPS_PPS_N3_LEN);
    assert(memcmp(cfg, APPLV_SPS_PPS_N3, clen) == 0);
    printf("  SPS/PPS extraction (same + split buffers): OK\n");
}

static void test_ring(void)
{
    uint8_t storage[8];
    uint8_t out[16];
    applv_ring_t r;
    applv_ring_init(&r, storage, sizeof storage);
    assert(applv_ring_append(&r, (const uint8_t *)"abcd", 4) == 1);
    assert(applv_ring_used(&r) == 4);
    assert(applv_ring_append(&r, (const uint8_t *)"efghij", 6) == 0);
    assert(applv_ring_used(&r) == 4);
    assert(applv_ring_read(&r, out, 2) == 2);
    assert(memcmp(out, "ab", 2) == 0);
    assert(applv_ring_append(&r, (const uint8_t *)"efghij", 6) == 1);
    assert(applv_ring_used(&r) == 8);
    assert(applv_ring_read(&r, out, sizeof out) == 8);
    assert(memcmp(out, "cdefghij", 8) == 0);
    assert(applv_ring_used(&r) == 0);
    assert(applv_ring_append(&r, (const uint8_t *)"123456789", 9) == 0);
    applv_ring_reset(&r);
    assert(applv_ring_used(&r) == 0);
    printf("  ring append/read/wrap/overflow: OK\n");
}

static void test_stats(void)
{
    applv_stats_t s;
    char out[256];
    memset(&s, 0, sizeof s);
    s.armed = 1;
    s.client = 1;
    s.frames = 12;
    s.bytes = 345;
    s.dropped = 2;
    s.sent = 123;
    s.nal_sps = 1;
    s.nal_pps = 1;
    s.nal_idr = 7;
    s.nal_slice = 8;
    s.nal_aud = 9;
    s.profile = APPLV_PROFILE_G3;
    assert(applv_format_stats(out, sizeof out, &s) > 0);
    assert(strcmp(out,
                  "armed=1 client=1 frames=12 bytes=345 dropped=2 sent=123 "
                  "sps=1 pps=1 idr=7 slices=8 aud=9 profile=g3\n") == 0);
    printf("  stats format: OK\n");
}

/* ---- fake OMX core ------------------------------------------------------ */

static struct {
    int inits;
    int free_handles;
    char comp_name[128];
    int uri_calls;
    int uri_nsize;
    int uri_version;
    char uri[256];
    int alloc_calls;
    OMX_U32 alloc_port;
    OMX_U32 alloc_size;
    int fill_calls;
    int free_buf_calls;
    OMX_U32 free_port;
    int send_cmd_calls;
    OMX_U32 last_state;
    OMX_BUFFERHEADERTYPE *bufs[APPLV_OMX_MAX_BUF];
    int nbufs;
    OMX_COMPONENTTYPE comp;
    OMX_PARAM_PORTDEFINITIONTYPE out_pd;
    OMX_CALLBACKTYPE cbs;
    OMX_PTR app;
} g;

static uint8_t g_frames[4][256];
static size_t g_frame_len[4];
static int g_frame_count;

static void reset_g(void)
{
    memset(&g, 0, sizeof g);
    memset(&g_frames, 0, sizeof g_frames);
    memset(&g_frame_len, 0, sizeof g_frame_len);
    g_frame_count = 0;
}

static OMX_ERRORTYPE fake_init(void)
{
    g.inits++;
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_free_handle(OMX_HANDLETYPE h);
static OMX_ERRORTYPE fake_get_param(OMX_HANDLETYPE h, OMX_INDEXTYPE idx,
                                    OMX_PTR p);
static OMX_ERRORTYPE fake_set_param(OMX_HANDLETYPE h, OMX_INDEXTYPE idx,
                                    OMX_PTR p);
static OMX_ERRORTYPE fake_send_cmd(OMX_HANDLETYPE h, OMX_COMMANDTYPE cmd,
                                   OMX_U32 param, OMX_PTR data);
static OMX_ERRORTYPE fake_alloc(OMX_HANDLETYPE h, OMX_BUFFERHEADERTYPE **out,
                                OMX_U32 port, OMX_PTR app, OMX_U32 size);
static OMX_ERRORTYPE fake_free_buf(OMX_HANDLETYPE h, OMX_U32 port,
                                   OMX_BUFFERHEADERTYPE *b);
static OMX_ERRORTYPE fake_fill(OMX_HANDLETYPE h, OMX_BUFFERHEADERTYPE *b);

static OMX_ERRORTYPE fake_get_handle(OMX_HANDLETYPE *h, OMX_STRING name,
                                     OMX_PTR app, OMX_CALLBACKTYPE *cbs)
{
    memset(&g.comp, 0, sizeof g.comp);
    g.comp.nSize = sizeof g.comp;
    g.comp.nVersion.s.nVersionMajor = 1;
    g.comp.pApplicationPrivate = app;
    g.comp.SendCommand = fake_send_cmd;
    g.comp.GetParameter = fake_get_param;
    g.comp.SetParameter = fake_set_param;
    g.comp.AllocateBuffer = fake_alloc;
    g.comp.FreeBuffer = fake_free_buf;
    g.comp.FillThisBuffer = fake_fill;
    g.cbs = *cbs;
    g.app = app;
    memset(&g.out_pd, 0, sizeof g.out_pd);
    g.out_pd.nSize = sizeof g.out_pd;
    g.out_pd.nVersion.s.nVersionMajor = 1;
    g.out_pd.nPortIndex = 1;
    g.out_pd.eDir = OMX_DirOutput;
    g.out_pd.nBufferCountActual = 3;
    g.out_pd.nBufferSize = 65536;
    g.out_pd.format.video.nFrameWidth = 1920;
    g.out_pd.format.video.nFrameHeight = 1080;
    g.out_pd.format.video.eCompressionFormat = OMX_VIDEO_CodingAVC;
    snprintf(g.comp_name, sizeof g.comp_name, "%s", name);
    *h = &g.comp;
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_free_handle(OMX_HANDLETYPE h)
{
    assert(h == &g.comp);
    g.free_handles++;
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_get_param(OMX_HANDLETYPE h, OMX_INDEXTYPE idx,
                                    OMX_PTR p)
{
    (void)h;
    if (idx != OMX_IndexParamPortDefinition)
        return OMX_ErrorUnsupportedIndex;
    OMX_PARAM_PORTDEFINITIONTYPE *pd = p;
    if (pd->nPortIndex == 1) {
        memcpy(pd, &g.out_pd, sizeof *pd);
        return OMX_ErrorNone;
    }
    return OMX_ErrorBadParameter;
}

static OMX_ERRORTYPE fake_set_param(OMX_HANDLETYPE h, OMX_INDEXTYPE idx,
                                    OMX_PTR p)
{
    (void)h;
    if (idx != OMX_IndexParamContentURI)
        return OMX_ErrorUnsupportedIndex;
    OMX_PARAM_CONTENTURITYPE *u = p;
    g.uri_calls++;
    g.uri_nsize = (int)u->nSize;
    g.uri_version = (int)u->nVersion.s.nVersionMajor;
    snprintf(g.uri, sizeof g.uri, "%s", (const char *)u->contentURI);
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_send_cmd(OMX_HANDLETYPE h, OMX_COMMANDTYPE cmd,
                                   OMX_U32 param, OMX_PTR data)
{
    g.send_cmd_calls++;
    if (cmd == OMX_CommandStateSet) {
        g.last_state = param;
        g.cbs.EventHandler(h, g.app, OMX_EventCmdComplete,
                           OMX_CommandStateSet, param, data);
    }
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_alloc(OMX_HANDLETYPE h, OMX_BUFFERHEADERTYPE **out,
                                OMX_U32 port, OMX_PTR app, OMX_U32 size)
{
    OMX_BUFFERHEADERTYPE *b;
    (void)h;
    b = calloc(1, sizeof *b);
    assert(b);
    b->pBuffer = calloc(1, size);
    assert(b->pBuffer);
    b->nAllocLen = size;
    b->pAppPrivate = app;
    g.alloc_calls++;
    g.alloc_port = port;
    g.alloc_size = size;
    if (g.nbufs < (int)APPLV_OMX_MAX_BUF)
        g.bufs[g.nbufs++] = b;
    *out = b;
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_free_buf(OMX_HANDLETYPE h, OMX_U32 port,
                                   OMX_BUFFERHEADERTYPE *b)
{
    (void)h;
    g.free_buf_calls++;
    g.free_port = port;
    free(b->pBuffer);
    free(b);
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE fake_fill(OMX_HANDLETYPE h, OMX_BUFFERHEADERTYPE *b)
{
    (void)h;
    (void)b;
    g.fill_calls++;
    return OMX_ErrorNone;
}

static void collect_frame(void *ud, const uint8_t *data, size_t len,
                          OMX_U32 flags)
{
    (void)ud;
    (void)flags;
    if (g_frame_count < 4 && len <= sizeof g_frames[0]) {
        memcpy(g_frames[g_frame_count], data, len);
        g_frame_len[g_frame_count] = len;
        g_frame_count++;
    }
}

static void test_omx(void)
{
    applv_omx_api_t api = {
        .Init = fake_init,
        .GetHandle = fake_get_handle,
        .FreeHandle = fake_free_handle,
    };
    const uint8_t au[] = {
        0, 0, 0, 1, 0x09, 0x10,
        0, 0, 0, 1, 0x65, 0x88, 0x84, 0x00
    };

    reset_g();
    applv_omx_t *o = applv_omx_open(&api, NULL, NULL, collect_frame, NULL);
    assert(o);
    assert(applv_omx_active(o));
    assert(g.inits == 1);
    assert(strcmp(g.comp_name, "OMX.dji.video_reader.avc.mdc") == 0);
    assert(g.uri_calls == 1);
    assert(g.uri_version == 1);
    assert(g.uri_nsize ==
           (int)(sizeof(OMX_PARAM_CONTENTURITYPE) + strlen(APPLV_CHANNEL_URI)));
    assert(strcmp(g.uri, APPLV_CHANNEL_URI) == 0);
    assert(strstr(g.uri, "\"name\":\"zv900_app_liveview_chn\"") != NULL);
    assert(g.alloc_calls == 3);
    assert(g.alloc_port == 1);
    assert(g.alloc_size == 65536);
    assert(g.fill_calls == 3);
    assert(g.last_state == OMX_StateExecuting);

    /* Emit one filled buffer through the fake component callback. */
    OMX_BUFFERHEADERTYPE *b = g.bufs[0];
    memcpy(b->pBuffer, au, sizeof au);
    b->nOffset = 0;
    b->nFilledLen = sizeof au;
    b->nFlags = 0;
    g.cbs.FillBufferDone(&g.comp, g.app, b);
    assert(g_frame_count == 1);
    assert(g_frame_len[0] == sizeof au);
    assert(memcmp(g_frames[0], au, sizeof au) == 0);
    assert(g.fill_calls == 4);

    applv_omx_close(o);
    assert(g.free_buf_calls == 3);
    assert(g.free_port == 1);
    assert(g.free_handles == 1);
    assert(g.last_state == OMX_StateIdle);
    printf("  fake OMX reader (name/URI/port/buffers/callback/teardown): OK\n");
}

int main(void)
{
    test_headers();
    test_nals();
    test_cfg_extract();
    test_ring();
    test_stats();
    test_omx();
    printf("test_applv_tap: ALL OK\n");
    return 0;
}
