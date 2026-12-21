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

    if (g_fail) {
        printf("soc_temp test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("soc_temp host test: ALL PASS\n");
    return 0;
}
