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
 * Parse a sysfs integer strictly (optional sign, digits only, trailing whitespace).
 * Returns 1 and writes *out_val on success; returns 0 on malformed/overflow input.
 */
static inline int odji_parse_sys_i64(const char *raw, long long *out_val)
{
    if (!raw || !out_val) return 0;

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

    *out_val = neg ? -val : val;
    return 1;
}

/*
 * Parse a sysfs thermal value (degrees C or millidegrees C).
 * Returns 1 and writes *out_c on a valid numeric reading within
 * [ODJI_TEMP_MIN_C, ODJI_TEMP_MAX_C]. Returns 0 on NULL, empty input,
 * non-numeric content, trailing garbage, overflow, or out-of-range values.
 */
static inline int odji_parse_soc_temp_c(const char *raw, int *out_c)
{
    long long val = 0;
    if (!out_c || !odji_parse_sys_i64(raw, &val)) return 0;

    if (val > 1000 || val < -1000) val /= 1000;
    if (val < ODJI_TEMP_MIN_C || val > ODJI_TEMP_MAX_C) return 0;

    *out_c = (int)val;
    return 1;
}

/*
 * Parse omc-v1 `start` monitor state (live N3 reports `2` when running, `0` stopped).
 * Returns 1 and sets *out_running (1 if val > 0, else 0) on valid integer input.
 */
static inline int odji_parse_omc_start(const char *raw, int *out_running)
{
    long long val = 0;
    if (!out_running || !odji_parse_sys_i64(raw, &val)) return 0;
    *out_running = (val > 0) ? 1 : 0;
    return 1;
}

/*
 * Compute the integer median of 1..8 parsed SoC temperature samples.
 * Returns 1 and writes *out_c on success; returns 0 on invalid args/count.
 */
static inline int odji_median_soc_temp_c(const int *samples, int count, int *out_c)
{
    if (!samples || !out_c || count <= 0 || count > 8) return 0;

    int tmp[8];
    for (int i = 0; i < count; i++) tmp[i] = samples[i];
    for (int i = 1; i < count; i++) {
        int key = tmp[i];
        int j = i - 1;
        while (j >= 0 && tmp[j] > key) {
            tmp[j + 1] = tmp[j];
            j--;
        }
        tmp[j + 1] = key;
    }

    if (count & 1)
        *out_c = tmp[count / 2];
    else
        *out_c = (tmp[count / 2 - 1] + tmp[count / 2]) / 2;
    return 1;
}

#endif /* ODJI_SOC_TEMP_H */
