/*
 * field_trace.h — per-field qualification and delivery trace records.
 *
 * Shared by the host testbench, the freestanding E3T daemon, and offline
 * summaries. No libc, no allocation, no floating point.
 *
 * A V-sync completes a field only when more than 100 lines were decoded
 * since the last V-sync/restart and at least one picture row was written.
 * Unknown capture discontinuities never carry phase: they restart placement
 * and can truncate the field that straddles the boundary.
 */
#ifndef ODJI_FIELD_TRACE_H
#define ODJI_FIELD_TRACE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ODJI_FIELD_SHORT_LINES 100u

enum {
    ODJI_FIELD_QUAL_NONE  = 0,
    ODJI_FIELD_QUAL_OK    = 1,
    ODJI_FIELD_QUAL_SHORT = 2,  /* rows > 0, but <= 100 lines since restart/VSync */
    ODJI_FIELD_QUAL_EMPTY = 3   /* no decoded picture rows */
};

enum {
    ODJI_FIELD_DROP_NONE = 0,
    ODJI_FIELD_DROP_UNKNOWN_GAP = 1,
    ODJI_FIELD_DROP_NOT_QUALIFIED = 2,
    ODJI_FIELD_DROP_DEADLINE = 3,
    ODJI_FIELD_DROP_REPEAT = 4,
    ODJI_FIELD_DROP_FAILED = 5
};

static inline uint8_t odji_field_qualify(unsigned lines, unsigned rows_decoded)
{
    if (lines > ODJI_FIELD_SHORT_LINES && rows_decoded > 0u)
        return ODJI_FIELD_QUAL_OK;
    if (rows_decoded == 0u)
        return ODJI_FIELD_QUAL_EMPTY;
    return ODJI_FIELD_QUAL_SHORT;
}

static inline const char *odji_field_qual_name(uint8_t q)
{
    switch (q) {
    case ODJI_FIELD_QUAL_OK:    return "ok";
    case ODJI_FIELD_QUAL_SHORT: return "short";
    case ODJI_FIELD_QUAL_EMPTY: return "empty";
    default:                    return "none";
    }
}

static inline const char *odji_field_drop_name(uint8_t d)
{
    switch (d) {
    case ODJI_FIELD_DROP_UNKNOWN_GAP:   return "unknown_gap";
    case ODJI_FIELD_DROP_NOT_QUALIFIED: return "not_qualified";
    case ODJI_FIELD_DROP_DEADLINE:      return "deadline";
    case ODJI_FIELD_DROP_REPEAT:        return "repeat";
    case ODJI_FIELD_DROP_FAILED:        return "failed";
    default:                            return "none";
    }
}

/* One row in a per-field delivery trace.
 * Times use one monotonic microsecond clock; vsync_sample is decoder-rate
 * samples for replay comparison. source_id is filled by an external moving
 * counter/OCR pass and is 0 when unknown. */
typedef struct {
    uint32_t field_id;       /* published decoder field ID, 0 if not published */
    uint32_t source_id;      /* external moving-source counter, 0 if unknown */
    uint32_t epoch;          /* canvas/decoder epoch */
    uint32_t vsync_seq;      /* decoder V-sync sequence */
    uint64_t vsync_sample;   /* decoder sample position at V-sync */
    uint64_t vsync_us;       /* monotonic clock at V-sync detection */
    uint64_t ready_us;       /* decode complete / field ready */
    uint64_t publish_us;     /* publish or submit complete */
    uint16_t height;
    uint16_t lines;
    uint16_t rows_decoded;
    uint16_t rows_interpolated;
    uint16_t rows_held;
    uint16_t rows_blank;
    uint16_t staged;
    uint16_t staged_placed;
    uint8_t  parity;
    uint8_t  color;
    uint8_t  qual;           /* ODJI_FIELD_QUAL_* */
    uint8_t  drop;           /* ODJI_FIELD_DROP_* */
} odji_field_trace_t;

static inline int odji_field_trace_rows_valid(const odji_field_trace_t *r)
{
    if (!r || !r->height) return 0;
    return (unsigned)r->rows_decoded + r->rows_interpolated + r->rows_held +
           r->rows_blank == (unsigned)r->height;
}

#define ODJI_FIELD_TRACE_CSV_HEADER \
    "field,source,epoch,vsync_seq,vsync_sample,vsync_us,ready_us,publish_us," \
    "height,lines,rows,interpolated,held,blank,staged,staged_placed," \
    "parity,color,qual,drop"

/* Freestanding string/decimal writer for the CSV formatter. Every helper
 * keeps the buffer NUL-terminated when cap > 0 and truncates safely. */
static inline unsigned odji_ft_puts(char *buf, unsigned cap, unsigned pos,
                                    const char *s)
{
    if (cap == 0u) return 0u;
    if (pos >= cap) pos = cap - 1u;
    while (*s && pos + 1u < cap) buf[pos++] = *s++;
    buf[pos] = '\0';
    return pos;
}

static inline unsigned odji_ft_putc(char *buf, unsigned cap, unsigned pos, char c)
{
    if (cap == 0u) return 0u;
    if (pos >= cap) pos = cap - 1u;
    if (pos + 1u < cap) buf[pos++] = c;
    buf[pos] = '\0';
    return pos;
}

static inline unsigned odji_ft_putu(char *buf, unsigned cap, unsigned pos,
                                    uint64_t v)
{
    char t[24];
    unsigned n = 0u;
    if (v == 0u) return odji_ft_putc(buf, cap, pos, '0');
    while (v && n < sizeof(t)) {
        t[n++] = (char)('0' + (unsigned)(v % 10u));
        v /= 10u;
    }
    while (n) pos = odji_ft_putc(buf, cap, pos, t[--n]);
    return pos;
}

static inline unsigned odji_field_trace_format_csv(char *buf, unsigned cap,
                                                   const odji_field_trace_t *r)
{
    unsigned pos = 0u;
    if (cap == 0u) return 0u;
    buf[0] = '\0';
#define FT_FIELD(name, member) do { \
    pos = odji_ft_putu(buf, cap, pos, (uint64_t)(r->member)); \
    pos = odji_ft_putc(buf, cap, pos, ','); \
} while (0)
    FT_FIELD(field_id, field_id);
    FT_FIELD(source_id, source_id);
    FT_FIELD(epoch, epoch);
    FT_FIELD(vsync_seq, vsync_seq);
    FT_FIELD(vsync_sample, vsync_sample);
    FT_FIELD(vsync_us, vsync_us);
    FT_FIELD(ready_us, ready_us);
    FT_FIELD(publish_us, publish_us);
    FT_FIELD(height, height);
    FT_FIELD(lines, lines);
    FT_FIELD(rows, rows_decoded);
    FT_FIELD(interpolated, rows_interpolated);
    FT_FIELD(held, rows_held);
    FT_FIELD(blank, rows_blank);
    FT_FIELD(staged, staged);
    FT_FIELD(staged_placed, staged_placed);
    FT_FIELD(parity, parity);
    FT_FIELD(color, color);
    pos = odji_ft_puts(buf, cap, pos, odji_field_qual_name(r->qual));
    pos = odji_ft_putc(buf, cap, pos, ',');
    pos = odji_ft_puts(buf, cap, pos, odji_field_drop_name(r->drop));
    pos = odji_ft_putc(buf, cap, pos, '\n');
#undef FT_FIELD
    return pos;
}

#ifdef __cplusplus
}
#endif

#endif /* ODJI_FIELD_TRACE_H */
