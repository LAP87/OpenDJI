/* Read-only N3 status observer. No USB polling, receiver commands or pixel capture.
 * Build with Android NDK clang. Redirect stdout to a private on-device file. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int read_text(const char *path, char *out, size_t cap) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    size_t n = fread(out, 1, cap - 1, f);
    int ok = n && feof(f) && !ferror(f);
    fclose(f);
    if (!ok) return -1;
    out[n] = 0;
    return 0;
}

int main(void) {
    char version[128], build[256], a[4096], v[4096];
    if (chdir("/data/raven/run") || read_text("../state/version", version, sizeof version) ||
        read_text("../state/build", build, sizeof build)) return 1;
    version[strcspn(version, "\r\n")] = build[strcspn(build, "\r\n")] = 0;
    if (strncmp(build, "e3t_zv300-", 10)) return 2;
    printf("build=%s\nversion=%s\n", build, version);
    unsigned count = 0;
    for (unsigned i = 0; i < 450; i++) {
        struct timespec now, delay = {0, 200000000};
        if (clock_gettime(CLOCK_MONOTONIC, &now)) return 3;
        if (!read_text("raven-analog/analog.status", a, sizeof a) &&
            !read_text("twotoz_analog/view.stats", v, sizeof v) &&
            a[strlen(a)-1] == '\n' && v[strlen(v)-1] == '\n') {
            printf("@ %lld.%09ld\n%s+viewer\n%s", (long long)now.tv_sec, now.tv_nsec, a, v);
            count++;
        }
        if (nanosleep(&delay, NULL)) return 4;
    }
    puts("END");
    return count < 2 || fflush(stdout) || ferror(stdout);
}
