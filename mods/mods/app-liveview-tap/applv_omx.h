/*
 * applv_omx — read-only OMX client for the app-liveview tap (MIT, original).
 *
 * Opens OMX.dji.video_reader.avc.mdc with OMX_IndexParamContentURI set to the
 * zv900_app_liveview_chn channel JSON and hands every output buffer to the
 * frame callback. The component/channel sequence is documented in the E420Z
 * N3 reference (MIT docs/mods) and is implemented here from scratch.
 *
 * Only OMX_Init/OMX_GetHandle/OMX_FreeHandle are core exports; all component
 * operations go through the OMX_COMPONENTTYPE function-pointer table that
 * OMX_GetHandle fills in (the standard Khronos OMX_* macros).
 */
#ifndef APPLV_OMX_H
#define APPLV_OMX_H

#include <stdint.h>
#include <stddef.h>

#include <OMX_Types.h>
#include <OMX_Core.h>
#include <OMX_Component.h>
#include <OMX_Video.h>
#include <OMX_Index.h>

#define APPLV_OMX_MAX_BUF 8
#define APPLV_OMX_COMPONENT "OMX.dji.video_reader.avc.mdc"

/* Core library entry points resolved from libOmxCore.so. */
typedef struct {
    OMX_ERRORTYPE (*Init)(void);
    OMX_ERRORTYPE (*GetHandle)(OMX_HANDLETYPE *, OMX_STRING, OMX_PTR,
                               OMX_CALLBACKTYPE *);
    OMX_ERRORTYPE (*FreeHandle)(OMX_HANDLETYPE);
} applv_omx_api_t;

typedef struct applv_omx applv_omx_t;
typedef void (*applv_omx_log_fn)(void *ud, const char *msg);
typedef void (*applv_frame_fn)(void *ud, const uint8_t *data, size_t len,
                               OMX_U32 flags);

/* Load the OMX core symbols from libOmxCore.so (device only). */
int applv_omx_api_load(applv_omx_api_t *api);
extern const char *applv_omx_api_error;

/* Open reader, configure URI, allocate output buffers and reach Executing. */
applv_omx_t *applv_omx_open(const applv_omx_api_t *api,
                            applv_omx_log_fn log, void *log_ud,
                            applv_frame_fn frame, void *frame_ud);

int applv_omx_active(const applv_omx_t *o);

/* Go Idle, free output buffers on the discovered port and FreeHandle. */
void applv_omx_close(applv_omx_t *o);

#endif /* APPLV_OMX_H */
