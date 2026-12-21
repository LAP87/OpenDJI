/* Host unit test for freestanding sdr/soc_temp.h. */
#include <stdio.h>
#include "soc_temp.h"

static int g_fail;

static void check_valid(const char *in, int expected)
{
    int out = -999;
    if (!odji_parse_soc_temp_c(in, &out) || out != expected) {
        printf("FAIL valid(%s): got ok=%d out=%d expected=%d\n",
               in ? in : "NULL", odji_parse_soc_temp_c(in, &out), out, expected);
        g_fail++;
    }
}

static void check_invalid(const char *in)
{
    int out = 77;
    if (odji_parse_soc_temp_c(in, &out)) {
        printf("FAIL invalid(%s): unexpectedly returned ok with out=%d\n",
               in ? in : "NULL", out);
        g_fail++;
    } else if (out != 77) {
        printf("FAIL invalid(%s): modified out on failure (%d)\n",
               in ? in : "NULL", out);
        g_fail++;
    }
}

int main(void)
{
    check_valid("48500\n", 48);
    check_valid("52", 52);
    check_valid("  0\n", 0);
    check_valid("-5000\n", -5);
    check_valid("+43000\r\n", 43);
    check_valid("125000", 125);
    check_valid("-20000", -20);

    check_invalid("");
    check_invalid("   \n");
    check_invalid("N/A\n");
    check_invalid("unknown");
    check_invalid("42abc");
    check_invalid("200000");
    check_invalid("-50000");
    check_invalid("999999999999");
    check_invalid(NULL);

    /* omc-v1 start parser */
    int running = -1;
    if (!odji_parse_omc_start("2\n", &running) || running != 1) {
        printf("FAIL omc_start(2)\n"); g_fail++;
    }
    if (!odji_parse_omc_start("1", &running) || running != 1) {
        printf("FAIL omc_start(1)\n"); g_fail++;
    }
    if (!odji_parse_omc_start("0\n", &running) || running != 0) {
        printf("FAIL omc_start(0)\n"); g_fail++;
    }
    if (odji_parse_omc_start("", &running) ||
        odji_parse_omc_start("abc", &running) ||
        odji_parse_omc_start(NULL, &running)) {
        printf("FAIL omc_start invalid\n"); g_fail++;
    }

    /* median helper */
    int med = -1;
    const int n3_live[5] = { 66, 64, 64, 64, 63 };
    if (!odji_median_soc_temp_c(n3_live, 5, &med) || med != 64) {
        printf("FAIL median n3_live: got %d\n", med); g_fail++;
    }
    const int even_s[2] = { 60, 64 };
    if (!odji_median_soc_temp_c(even_s, 2, &med) || med != 62) {
        printf("FAIL median even: got %d\n", med); g_fail++;
    }
    const int one_s[1] = { 55 };
    if (!odji_median_soc_temp_c(one_s, 1, &med) || med != 55) {
        printf("FAIL median single: got %d\n", med); g_fail++;
    }
    if (odji_median_soc_temp_c(n3_live, 0, &med) ||
        odji_median_soc_temp_c(n3_live, 9, &med) ||
        odji_median_soc_temp_c(NULL, 5, &med)) {
        printf("FAIL median invalid\n"); g_fail++;
    }

    if (g_fail) {
        printf("soc_temp test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("soc_temp host test: ALL PASS\n");
    return 0;
}
