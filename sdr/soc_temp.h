/*
 * soc_temp.h — Freestanding parser for Linux sysfs SoC thermal values.
 *
 * Original code (MIT). Zero libc headers or calls so it builds inside
 * freestanding s2_sdr_daemon.c (-nostdlib -nostdinc).
 */
#ifndef ODJI_SOC_TEMP_H
#define ODJI_SOC_TEMP_H

#define ODJI_TEMP_MIN_C (-20)
#define ODJI_TEMP_MAX_C 125

static inline int odji_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/*
 * Parse a sysfs thermal value (degrees C or millidegrees C).
 * Returns 1 and writes *out_c on a valid numeric reading within
 * [ODJI_TEMP_MIN_C, ODJI_TEMP_MAX_C]. Returns 0 on NULL, empty input,
 * non-numeric content, trailing garbage, overflow, or out-of-range values.
 */
static inline int odji_parse_soc_temp_c(const char *raw, int *out_c)
{
    if (!raw || !out_c) return 0;

    const char *p = raw;
    while (odji_is_space(*p)) p++;

    int neg = 0;
    if (*p == '-') {
        neg = 1;
        p++;
    } else if (*p == '+') {
        p++;
    }

    if (*p < '0' || *p > '9') return 0;

    long long val = 0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10 + (long long)(*p - '0');
        if (val > 10000000LL) return 0;
        p++;
    }

    while (odji_is_space(*p)) p++;
    if (*p != '\0') return 0;

    if (neg) val = -val;
    if (val > 1000 || val < -1000) val /= 1000;
    if (val < ODJI_TEMP_MIN_C || val > ODJI_TEMP_MAX_C) return 0;

    *out_c = (int)val;
    return 1;
}

#endif /* ODJI_SOC_TEMP_H */
