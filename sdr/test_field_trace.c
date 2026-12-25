/*
 * test_field_trace.c — Host tests for the shared per-field qualification and
 * delivery trace record/CSV contract (sdr/field_trace.h).
 *
 * Uses deterministic NTSC/PAL fixtures matching the N3-01H boundary trace and
 * the field-delivery/panel trace fields proposed for the next live run.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "field_trace.h"

static int failures;

#define CHECK(expr, msg) do {                                  \
    if (!(expr)) {                                             \
        fprintf(stderr, "FAIL field_trace line %d: %s\n", __LINE__, msg); \
        failures++;                                            \
    }                                                          \
} while (0)

static int csv_columns(const char *s)
{
    int n = 1;
    for (; *s; s++) if (*s == ',') n++;
    return n;
}

static int count_commas(const char *s)
{
    int n = 0;
    for (; *s; s++) if (*s == ',') n++;
    return n;
}

int main(void)
{
    /* Qualification boundary: >100 lines and >0 rows; empty takes priority. */
    CHECK(odji_field_qualify(100, 1) == ODJI_FIELD_QUAL_SHORT, "100 lines is short");
    CHECK(odji_field_qualify(101, 1) == ODJI_FIELD_QUAL_OK, "101 lines + row is ok");
    CHECK(odji_field_qualify(263, 0) == ODJI_FIELD_QUAL_EMPTY, "zero rows is empty");
    CHECK(odji_field_qualify(0, 0) == ODJI_FIELD_QUAL_EMPTY, "startup V-sync is empty");
    CHECK(odji_field_qualify(50, 0) == ODJI_FIELD_QUAL_EMPTY, "empty before short");
    CHECK(strcmp(odji_field_qual_name(ODJI_FIELD_QUAL_OK), "ok") == 0, "ok name");
    CHECK(strcmp(odji_field_qual_name(ODJI_FIELD_QUAL_SHORT), "short") == 0, "short name");
    CHECK(strcmp(odji_field_qual_name(ODJI_FIELD_QUAL_EMPTY), "empty") == 0, "empty name");
    CHECK(strcmp(odji_field_drop_name(ODJI_FIELD_DROP_UNKNOWN_GAP), "unknown_gap") == 0,
          "unknown gap name");
    CHECK(strcmp(odji_field_drop_name(ODJI_FIELD_DROP_DEADLINE), "deadline") == 0,
          "deadline name");

    /* Fixture 1: accepted NTSC field after the 60-field synthetic run. */
    odji_field_trace_t ok;
    memset(&ok, 0, sizeof(ok));
    ok.field_id = 41;
    ok.source_id = 41;
    ok.epoch = 0x12345;
    ok.vsync_seq = 45;
    ok.vsync_sample = 11275475;
    ok.vsync_us = 1000000;
    ok.ready_us = 1002500;
    ok.publish_us = 1003100;
    ok.height = 240;
    ok.lines = 263;
    ok.rows_decoded = 240;
    ok.rows_interpolated = 0;
    ok.rows_held = 0;
    ok.rows_blank = 0;
    ok.staged = 0;
    ok.staged_placed = 0;
    ok.parity = 1;
    ok.color = 1;
    ok.qual = odji_field_qualify(ok.lines, ok.rows_decoded);
    ok.drop = ODJI_FIELD_DROP_NONE;
    CHECK(ok.qual == ODJI_FIELD_QUAL_OK, "fixture ok qual");
    CHECK(odji_field_trace_rows_valid(&ok), "fixture ok rows partition");

    /* Fixture 2: N3-01H rejected boundary tail (vsync 32: lines 82, rows 78,
     * one blank row, 161 held rows, 82 staged lines offered, 79 placed). */
    odji_field_trace_t short_field;
    memset(&short_field, 0, sizeof(short_field));
    short_field.field_id = 30; /* last published ID */
    short_field.epoch = 0x12345;
    short_field.vsync_seq = 32;
    short_field.vsync_sample = 7944147;
    short_field.vsync_us = 800000;
    short_field.ready_us = 8000300;
    short_field.publish_us = 0;
    short_field.height = 240;
    short_field.lines = 82;
    short_field.rows_decoded = 78;
    short_field.rows_interpolated = 0;
    short_field.rows_held = 161;
    short_field.rows_blank = 1;
    short_field.staged = 82;
    short_field.staged_placed = 79;
    short_field.parity = 1;
    short_field.color = 1;
    short_field.qual = odji_field_qualify(short_field.lines, short_field.rows_decoded);
    short_field.drop = ODJI_FIELD_DROP_UNKNOWN_GAP;
    CHECK(short_field.qual == ODJI_FIELD_QUAL_SHORT, "fixture short qual");
    CHECK(odji_field_trace_rows_valid(&short_field), "fixture short rows partition");

    /* Fixture 3: first V-sync before any rows were decoded. */
    odji_field_trace_t empty;
    memset(&empty, 0, sizeof(empty));
    empty.vsync_seq = 1;
    empty.vsync_sample = 207;
    empty.height = 240;
    empty.lines = 1;
    empty.rows_held = 240;
    empty.qual = odji_field_qualify(empty.lines, empty.rows_decoded);
    empty.drop = ODJI_FIELD_DROP_NOT_QUALIFIED;
    CHECK(empty.qual == ODJI_FIELD_QUAL_EMPTY, "fixture empty qual");
    CHECK(odji_field_trace_rows_valid(&empty), "fixture empty rows partition");

    /* Fixture 4: PAL accepted field; row accounting is standard-independent. */
    odji_field_trace_t pal;
    memset(&pal, 0, sizeof(pal));
    pal.field_id = 7;
    pal.source_id = 7;
    pal.epoch = 0x22222;
    pal.vsync_seq = 8;
    pal.vsync_sample = 307200;
    pal.vsync_us = 2000000;
    pal.ready_us = 2003000;
    pal.publish_us = 2003900;
    pal.height = 288;
    pal.lines = 313;
    pal.rows_decoded = 288;
    pal.parity = 1;
    pal.color = 1;
    pal.qual = odji_field_qualify(pal.lines, pal.rows_decoded);
    CHECK(pal.qual == ODJI_FIELD_QUAL_OK, "PAL fixture qual");
    CHECK(odji_field_trace_rows_valid(&pal), "PAL fixture rows partition");

    odji_field_trace_t bad = ok;
    bad.rows_held = 1;
    CHECK(!odji_field_trace_rows_valid(&bad), "invalid row partition rejected");
    bad = ok;
    bad.height = 0;
    CHECK(!odji_field_trace_rows_valid(&bad), "zero height rejected");
    CHECK(!odji_field_trace_rows_valid(0), "NULL rejected");

    /* CSV header/line contract for host fixtures and the live trace parser. */
    CHECK(csv_columns(ODJI_FIELD_TRACE_CSV_HEADER) == 20, "header has 20 columns");
    char line[512];
    unsigned n = odji_field_trace_format_csv(line, sizeof(line), &short_field);
    CHECK(n > 0 && n == strlen(line), "formatter length");
    CHECK(count_commas(line) == 19, "formatted line has 20 columns");
    CHECK(strstr(line, ",82,78,0,161,1,82,79,1,1,short,unknown_gap\n") != 0,
          "formatted short field values");
    n = odji_field_trace_format_csv(line, sizeof(line), &ok);
    CHECK(strstr(line, "ok,none\n") != 0, "formatted ok field values");
    n = odji_field_trace_format_csv(line, sizeof(line), &empty);
    CHECK(strstr(line, ",empty,not_qualified\n") != 0, "formatted empty field values");
    n = odji_field_trace_format_csv(line, sizeof(line), &pal);
    CHECK(strstr(line, ",288,313,288,0,0,0,0,0,1,1,ok,none\n") != 0,
          "formatted PAL field values");

    /* Truncation must stay bounded and NUL-terminated. */
    char tiny[8];
    memset(tiny, 'x', sizeof(tiny));
    n = odji_field_trace_format_csv(tiny, sizeof(tiny), &ok);
    CHECK(n < sizeof(tiny) && tiny[sizeof(tiny) - 1] == '\0', "bounded truncation");
    CHECK(strlen(tiny) == sizeof(tiny) - 1, "truncated to capacity");
    (void)n;

    if (failures) {
        printf("field_trace host test: %d FAILED\n", failures);
        return 1;
    }
    printf("field_trace host test: ALL PASS\n");
    return 0;
}
