/*
 * applv_core — pure, host-testable helpers for the app-liveview-tap mod.
 *
 * Clean-room MIT implementation for OpenDJI. The OMX component/channel facts
 * are documented in the E420Z N3 reference tree (MIT): docs/GSTREAM.md,
 * docs/VIDEO-OUT.md, mods/h264/videoout.c. The G3 SPS/PPS bytes are the fixed
 * Goggles 3 encoder parameter sets captured by the third-eye project
 * (PROTOCOL.md / pryer/h264.py) and match the G3 encoder's EXTRA SIZE:39 log.
 * No AGPL code is used or copied.
 */
#ifndef APPLV_CORE_H
#define APPLV_CORE_H

#include <stdint.h>
#include <stddef.h>

#define APPLV_PORT 5571
#define APPLV_RING_SIZE (512u * 1024u)
#define APPLV_MAX_HEADER 64u
#define APPLV_SPS_BUF 48u

#define APPLV_CHANNEL_NAME "zv900_app_liveview_chn"
#define APPLV_CHANNEL_URI \
    "{\"channel_id\":1,\"device\":\"local_mdc\"," \
    "\"name\":\"zv900_app_liveview_chn\",\"type\":0}"

typedef enum {
    APPLV_PROFILE_N3 = 0,
    APPLV_PROFILE_G3 = 1,
    APPLV_PROFILE_CUSTOM = 2,
    APPLV_PROFILE_STREAM = 3
} applv_profile_t;

typedef struct {
    const uint8_t *data;
    size_t len;
    const char *name;
} applv_header_t;

extern const uint8_t APPLV_SPS_PPS_N3[];
extern const size_t APPLV_SPS_PPS_N3_LEN;
extern const uint8_t APPLV_SPS_PPS_G3[];
extern const size_t APPLV_SPS_PPS_G3_LEN;

const char *applv_profile_name(applv_profile_t profile);

/* Pick the built-in header for a ro.product.name value:
 * e3t_zv902 (Goggles 3) -> 39-byte G3 header (SPS VUI 30 fps);
 * e3t_zv300 (Goggles N3) / unknown -> 40-byte N3 header (SPS VUI 60 fps). */
applv_profile_t applv_profile_for_model(const char *model, applv_header_t *out);
int applv_profile_header(applv_profile_t profile, applv_header_t *out);

typedef struct {
    uint32_t nal_sps, nal_pps, nal_idr, nal_slice, nal_aud, nal_other;
    int has_sps, has_pps, has_idr, has_aud, has_vcl;
} applv_nal_summary_t;

/* Scan Annex-B bytes (3- or 4-byte start codes) and count NAL types. */
void applv_scan_nals(const uint8_t *data, size_t len,
                     applv_nal_summary_t *out);

/* Stateful SPS/PPS extractor. If an SPS NAL and a following PPS NAL are seen
 * (in one buffer or across consecutive buffers), builds a clean 4-byte-start-
 * code SPS/PPS header in cfg[0..*cfg_len). Returns 1 when a complete header
 * is available. */
typedef struct {
    uint8_t sps[APPLV_SPS_BUF];
    size_t sps_len;
    int have_sps;
} applv_cfg_extract_t;

void applv_cfg_extract_init(applv_cfg_extract_t *e);
int applv_cfg_extract_feed(applv_cfg_extract_t *e, const uint8_t *data,
                           size_t len, uint8_t *cfg, size_t cfg_cap,
                           size_t *cfg_len);

/* Fixed-capacity byte ring. Caller serialises producer/consumer. */
typedef struct {
    uint8_t *buf;
    size_t cap;
    uint64_t head;
    uint64_t tail;
} applv_ring_t;

void applv_ring_init(applv_ring_t *r, uint8_t *storage, size_t cap);
void applv_ring_reset(applv_ring_t *r);
size_t applv_ring_used(const applv_ring_t *r);
/* All-or-nothing append; returns 0 (without mutating) if it does not fit. */
int applv_ring_append(applv_ring_t *r, const uint8_t *data, size_t len);
size_t applv_ring_read(applv_ring_t *r, uint8_t *dst, size_t max);

typedef struct {
    int armed;
    int client;
    unsigned frames;
    uint64_t bytes;
    uint64_t dropped;
    uint64_t sent;
    unsigned nal_sps, nal_pps, nal_idr, nal_slice, nal_aud;
    applv_profile_t profile;
} applv_stats_t;

int applv_format_stats(char *out, size_t cap, const applv_stats_t *s);

#endif /* APPLV_CORE_H */
