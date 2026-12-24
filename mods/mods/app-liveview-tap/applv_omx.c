/*
 * applv_omx.c — original MIT OMX reader implementation for app-liveview-tap.
 */
#define _GNU_SOURCE
#include "applv_omx.h"
#include "applv_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef ODJI_APPLV_TEST
#include <dlfcn.h>
#endif

const char *applv_omx_api_error = "";

struct applv_omx {
    const applv_omx_api_t *api;
    applv_omx_log_fn log;
    void *log_ud;
    applv_frame_fn frame;
    void *frame_ud;

    OMX_HANDLETYPE comp;
    OMX_U32 out_port;
    OMX_BUFFERHEADERTYPE *bufs[APPLV_OMX_MAX_BUF];
    int nbufs;

    volatile int state_ok;
    volatile int err;
    volatile int closing;
    int active;
};

static void olog(applv_omx_t *o, const char *fmt, ...)
{
    char b[256];
    va_list ap;
    if (!o || !o->log)
        return;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    o->log(o->log_ud, b);
}

/* ---- callbacks ---------------------------------------------------------- */

static OMX_ERRORTYPE cb_event(OMX_HANDLETYPE h, OMX_PTR app, OMX_EVENTTYPE e,
                              OMX_U32 d1, OMX_U32 d2, OMX_PTR ed)
{
    applv_omx_t *o = (applv_omx_t *)app;
    (void)h;
    (void)d2;
    (void)ed;
    if (!o)
        return OMX_ErrorNone;
    if (e == OMX_EventCmdComplete && d1 == OMX_CommandStateSet) {
        __atomic_store_n(&o->state_ok, 1, __ATOMIC_RELEASE);
    } else if (e == OMX_EventError) {
        __atomic_store_n(&o->err, (int)d1, __ATOMIC_RELEASE);
        olog(o, "event error=%d", (int)d1);
    }
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE cb_empty(OMX_HANDLETYPE h, OMX_PTR app,
                              OMX_BUFFERHEADERTYPE *b)
{
    (void)h;
    (void)app;
    (void)b;
    return OMX_ErrorNone;
}

static OMX_ERRORTYPE cb_fill(OMX_HANDLETYPE h, OMX_PTR app,
                             OMX_BUFFERHEADERTYPE *b)
{
    applv_omx_t *o = (applv_omx_t *)app;
    (void)h;
    if (!o || !b)
        return OMX_ErrorNone;
    if (!__atomic_load_n(&o->closing, __ATOMIC_ACQUIRE) && b->nFilledLen &&
        b->pBuffer && b->nOffset <= b->nAllocLen &&
        (size_t)b->nFilledLen <= (size_t)(b->nAllocLen - b->nOffset)) {
        if (o->frame)
            o->frame(o->frame_ud, b->pBuffer + b->nOffset,
                     (size_t)b->nFilledLen, b->nFlags);
    }
    if (!__atomic_load_n(&o->closing, __ATOMIC_ACQUIRE) && o->comp)
        (void)OMX_FillThisBuffer(o->comp, b);
    return OMX_ErrorNone;
}

static OMX_CALLBACKTYPE g_cbs = { cb_event, cb_empty, cb_fill };

/* ---- helpers ------------------------------------------------------------ */

static void set_ver(OMX_PARAM_PORTDEFINITIONTYPE *pd)
{
    memset(pd, 0, sizeof *pd);
    pd->nSize = sizeof *pd;
    pd->nVersion.s.nVersionMajor = 1;
    pd->nVersion.s.nVersionMinor = 0;
    pd->nVersion.s.nRevision = 0;
    pd->nVersion.s.nStep = 0;
}

static int wait_state(applv_omx_t *o, OMX_STATETYPE st, int timeout_ms)
{
    __atomic_store_n(&o->state_ok, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&o->err, 0, __ATOMIC_RELEASE);
    OMX_ERRORTYPE e = OMX_SendCommand(o->comp, OMX_CommandStateSet,
                                      (OMX_U32)st, NULL);
    if (e != OMX_ErrorNone) {
        olog(o, "state %d send failed=%d", (int)st, (int)e);
        return -1;
    }
    for (int i = 0; i < timeout_ms / 10; i++) {
        if (__atomic_load_n(&o->state_ok, __ATOMIC_ACQUIRE))
            return 0;
        if (__atomic_load_n(&o->err, __ATOMIC_ACQUIRE))
            return -1;
        usleep(10 * 1000);
    }
    olog(o, "state %d timeout", (int)st);
    return -1;
}

static int set_channel_uri(applv_omx_t *o)
{
    union {
        OMX_PARAM_CONTENTURITYPE u;
        unsigned char storage[512];
    } ub;
    const char *json = APPLV_CHANNEL_URI;
    size_t jl = strlen(json);
    if (sizeof ub.storage < sizeof(OMX_PARAM_CONTENTURITYPE) + jl) {
        olog(o, "uri too long");
        return -1;
    }
    memset(&ub, 0, sizeof ub);
    ub.u.nSize = (OMX_U32)(sizeof(OMX_PARAM_CONTENTURITYPE) + jl);
    ub.u.nVersion.s.nVersionMajor = 1;
    ub.u.nVersion.s.nVersionMinor = 0;
    ub.u.nVersion.s.nRevision = 0;
    ub.u.nVersion.s.nStep = 0;
    memcpy(ub.u.contentURI, json, jl + 1);
    OMX_ERRORTYPE e =
        OMX_SetParameter(o->comp, OMX_IndexParamContentURI, &ub.u);
    olog(o, "uri ret=%d", (int)e);
    if (e != OMX_ErrorNone)
        return -1;
    return 0;
}

static int find_output_port(applv_omx_t *o, OMX_PARAM_PORTDEFINITIONTYPE *out)
{
    OMX_PARAM_PORTDEFINITIONTYPE pd;
    for (OMX_U32 i = 0; i < 4; i++) {
        set_ver(&pd);
        pd.nPortIndex = i;
        if (OMX_GetParameter(o->comp, OMX_IndexParamPortDefinition,
                             &pd) != OMX_ErrorNone)
            continue;
        if (pd.eDir == OMX_DirOutput) {
            *out = pd;
            o->out_port = i;
            return 0;
        }
    }
    return -1;
}

/* ---- public ------------------------------------------------------------- */

#ifndef ODJI_APPLV_TEST
int applv_omx_api_load(applv_omx_api_t *api)
{
    void *core;
    if (!api) {
        applv_omx_api_error = "null api";
        return -1;
    }
    memset(api, 0, sizeof *api);
    dlerror();
    core = dlopen("libOmxCore.so", RTLD_NOW);
    if (!core) {
        const char *e = dlerror();
        applv_omx_api_error = e ? e : "dlopen libOmxCore.so failed";
        return -1;
    }
#define LOAD_FN(field, sym)                                                    \
    do {                                                                       \
        void *p = dlsym(core, sym);                                            \
        if (!p) {                                                              \
            applv_omx_api_error = "missing " sym;                              \
            return -1;                                                         \
        }                                                                      \
        *(void **)(&api->field) = p;                                           \
    } while (0)
    LOAD_FN(Init, "OMX_Init");
    LOAD_FN(GetHandle, "OMX_GetHandle");
    LOAD_FN(FreeHandle, "OMX_FreeHandle");
#undef LOAD_FN
    applv_omx_api_error = "";
    return 0;
}
#endif

applv_omx_t *applv_omx_open(const applv_omx_api_t *api,
                            applv_omx_log_fn log, void *log_ud,
                            applv_frame_fn frame, void *frame_ud)
{
    applv_omx_t *o;
    OMX_ERRORTYPE e;
    OMX_PARAM_PORTDEFINITIONTYPE opd;
    OMX_U32 want, bsize;
    OMX_COMPONENTTYPE *c;

    if (!api || !api->GetHandle || !api->FreeHandle)
        return NULL;
    o = calloc(1, sizeof *o);
    if (!o)
        return NULL;
    o->api = api;
    o->log = log;
    o->log_ud = log_ud;
    o->frame = frame;
    o->frame_ud = frame_ud;
    o->out_port = (OMX_U32)-1;

    if (api->Init) {
        e = api->Init();
        olog(o, "init=%d", (int)e);
        if (e != OMX_ErrorNone)
            olog(o, "warning: OMX_Init returned %d, continuing", (int)e);
    }

    e = api->GetHandle(&o->comp, (OMX_STRING)APPLV_OMX_COMPONENT, o, &g_cbs);
    olog(o, "handle=%d", (int)e);
    if (e != OMX_ErrorNone || !o->comp) {
        free(o);
        return NULL;
    }
    c = (OMX_COMPONENTTYPE *)o->comp;
    if (!c->SetParameter || !c->GetParameter || !c->SendCommand ||
        !c->AllocateBuffer || !c->FreeBuffer || !c->FillThisBuffer) {
        olog(o, "component ops missing");
        if (api->FreeHandle)
            api->FreeHandle(o->comp);
        free(o);
        return NULL;
    }

    if (set_channel_uri(o) != 0) {
        /* Match the documented reference behaviour: log, try to continue. */
        olog(o, "warning: content URI rejected");
    }

    if (find_output_port(o, &opd) != 0) {
        olog(o, "no output port");
        applv_omx_close(o);
        return NULL;
    }
    want = opd.nBufferCountActual;
    if (want == 0)
        want = opd.nBufferCountMin;
    if (want == 0)
        want = 4;
    if (want > APPLV_OMX_MAX_BUF)
        want = APPLV_OMX_MAX_BUF;
    bsize = opd.nBufferSize;
    if (bsize == 0) {
        olog(o, "bad output buffer size 0");
        applv_omx_close(o);
        return NULL;
    }
    olog(o, "out_port=%u bufs=%u size=%u", (unsigned)o->out_port,
         (unsigned)want, (unsigned)bsize);

    for (OMX_U32 i = 0; i < want; i++) {
        OMX_BUFFERHEADERTYPE *b = NULL;
        e = OMX_AllocateBuffer(o->comp, &b, o->out_port, NULL, bsize);
        if (e != OMX_ErrorNone || !b) {
            olog(o, "alloc[%u] err=%d", (unsigned)i, (int)e);
            break;
        }
        o->bufs[o->nbufs++] = b;
    }
    if (o->nbufs == 0) {
        olog(o, "no buffers");
        applv_omx_close(o);
        return NULL;
    }

    if (wait_state(o, OMX_StateIdle, 3000) != 0) {
        olog(o, "idle failed");
        applv_omx_close(o);
        return NULL;
    }
    if (wait_state(o, OMX_StateExecuting, 3000) != 0) {
        olog(o, "exec failed");
        applv_omx_close(o);
        return NULL;
    }

    for (int i = 0; i < o->nbufs; i++) {
        e = OMX_FillThisBuffer(o->comp, o->bufs[i]);
        if (e != OMX_ErrorNone)
            olog(o, "fill[%d] err=%d", i, (int)e);
    }
    o->active = 1;
    olog(o, "capturing");
    return o;
}

int applv_omx_active(const applv_omx_t *o)
{
    return o && o->active;
}

void applv_omx_close(applv_omx_t *o)
{
    if (!o)
        return;
    __atomic_store_n(&o->closing, 1, __ATOMIC_RELEASE);
    o->active = 0;
    if (o->comp && o->api) {
        OMX_COMPONENTTYPE *c = (OMX_COMPONENTTYPE *)o->comp;
        if (c->SendCommand)
            (void)wait_state(o, OMX_StateIdle, 1000);
        for (int i = 0; i < o->nbufs; i++) {
            if (o->bufs[i] && c->FreeBuffer)
                (void)OMX_FreeBuffer(o->comp, o->out_port, o->bufs[i]);
            o->bufs[i] = NULL;
        }
        o->nbufs = 0;
        if (o->api->FreeHandle)
            o->api->FreeHandle(o->comp);
        o->comp = NULL;
    }
    olog(o, "component closed");
    free(o);
}
