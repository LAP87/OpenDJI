/*
 * capture_diag.h — freestanding response classification for CMD_IQ_CAPTURE
 * (cmd 5), no libc, integer only.
 *
 * A dead RXDFE DMA window still returns a valid response header with
 * `len == 0` or a short payload; only a transport/header failure returns an
 * error.  Counting these three valid outcomes separately lets a future bench
 * tell a dead-window empty reply from a persistent USB/DMA stall without
 * changing command semantics.  Only successful CMD_IQ_CAPTURE replies are
 * counted; other commands and invalid lengths are ignored.
 */
#ifndef ODJI_CAPTURE_DIAG_H
#define ODJI_CAPTURE_DIAG_H

#include <stdint.h>

#define ODJI_CAPTURE_CMD_IQ_CAPTURE 5u
#define ODJI_IQ_CAPTURE_DEFAULT_LEN 0x00078000u
#define ODJI_IQ_CAPTURE_MAX_LEN     0x001e8000u

struct odji_capture_counts {
    uint64_t empty;
    uint64_t short_len;
    uint64_t ok;
};

enum odji_capture_reply {
    ODJI_CAPTURE_IGNORED = 0, /* cmd != CMD_IQ_CAPTURE */
    ODJI_CAPTURE_EMPTY,
    ODJI_CAPTURE_SHORT,
    ODJI_CAPTURE_OK,
    ODJI_CAPTURE_INVALID      /* expected 0 or reply_len > expected */
};

static inline uint32_t odji_capture_expected_len(uint32_t a1)
{
    uint32_t want = a1 ? a1 : ODJI_IQ_CAPTURE_DEFAULT_LEN;
    if (want > ODJI_IQ_CAPTURE_MAX_LEN) want = ODJI_IQ_CAPTURE_MAX_LEN;
    return want & ~7u;
}

static inline enum odji_capture_reply
odji_capture_classify(uint32_t cmd, uint32_t a1, uint32_t reply_len)
{
    uint32_t want;

    if (cmd != ODJI_CAPTURE_CMD_IQ_CAPTURE) return ODJI_CAPTURE_IGNORED;
    want = odji_capture_expected_len(a1);
    if (want == 0u) return ODJI_CAPTURE_INVALID;
    if (reply_len == 0u) return ODJI_CAPTURE_EMPTY;
    if (reply_len < want) return ODJI_CAPTURE_SHORT;
    if (reply_len == want) return ODJI_CAPTURE_OK;
    return ODJI_CAPTURE_INVALID;
}

static inline void odji_capture_account(struct odji_capture_counts *counts,
                                        uint32_t cmd, uint32_t a1,
                                        uint32_t reply_len)
{
    if (!counts) return;
    switch (odji_capture_classify(cmd, a1, reply_len)) {
    case ODJI_CAPTURE_EMPTY:
        counts->empty++;
        break;
    case ODJI_CAPTURE_SHORT:
        counts->short_len++;
        break;
    case ODJI_CAPTURE_OK:
        counts->ok++;
        break;
    default:
        break;
    }
}

#endif /* ODJI_CAPTURE_DIAG_H */
