/* LD_PRELOAD integration test for resource_redirect.c on the host.
 *
 * The mod is preloaded into this driver (like dji_glasses); the driver calls
 * libc file functions on fake stock paths.  The script writes the rules file
 * and placeholder files under $RR_TEST_ROOT and sets ODJI_REDIRECT_CONF /
 * ODJI_STATE_DIR.  This catches the interposition binding, read-only rule
 * enforcement, missing-target fallback, and the __open_2 wrapper.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

extern int __open_2(const char *path, int flags);

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { \
    fails++; fprintf(stderr, "FAILED: %s\n", what); } } while (0)

static const char *env_or_die(const char *name)
{
    const char *v = getenv(name);
    if (!v || !*v) {
        fprintf(stderr, "missing env %s\n", name);
        exit(2);
    }
    return v;
}

static int read_all_fd(int fd, char *buf, size_t n)
{
    ssize_t got = 0;
    while ((size_t)got + 1 < n) {
        ssize_t r = read(fd, buf + got, n - (size_t)got - 1);
        if (r <= 0) break;
        got += r;
    }
    buf[got] = 0;
    close(fd);
    return (int)got;
}

static int read_all_open(const char *path, char *buf, size_t n)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    return read_all_fd(fd, buf, n);
}

static int read_all_fopen(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t got = fread(buf, 1, n - 1, f);
    buf[got] = 0;
    fclose(f);
    return (int)got;
}

/* Bypass the interposers to inspect what actually reached disk. */
static int read_all_raw(const char *path, char *buf, size_t n)
{
    int fd = (int)syscall(SYS_openat, AT_FDCWD, path, O_RDONLY, 0);
    if (fd < 0) return -1;
    return read_all_fd(fd, buf, n);
}

int main(void)
{
    const char *root = env_or_die("RR_TEST_ROOT");
    char stock[512], prefix_stock[512], missing_stock[512], write_stock[512];
    char write_repl[512], buf[256];

    snprintf(stock, sizeof stock, "%s/stock-home.jpg", root);
    snprintf(prefix_stock, sizeof prefix_stock, "%s/prefix/a.bin", root);
    snprintf(missing_stock, sizeof missing_stock, "%s/missing.jpg", root);
    snprintf(write_stock, sizeof write_stock, "%s/write.jpg", root);
    snprintf(write_repl, sizeof write_repl, "%s/state/resources/write-repl.jpg", root);

    /* fopen() FIRST: map_path() probes the replacement with access(); the
     * mod must resolve RTLD_NEXT access even when access() was never called. */
    CHECK(read_all_fopen(stock, buf, sizeof buf) > 0 &&
          !strcmp(buf, "REPLACED\n"), "fopen redirects before access wrapper ran");

    CHECK(read_all_open(stock, buf, sizeof buf) > 0 &&
          !strcmp(buf, "REPLACED\n"), "open redirects");

    int fd = __open_2(stock, O_RDONLY);
    CHECK(fd >= 0 && read_all_fd(fd, buf, sizeof buf) > 0 &&
          !strcmp(buf, "REPLACED\n"), "__open_2 redirects");

    struct stat st;
    CHECK(access(stock, R_OK) == 0, "access redirects");
    CHECK(stat(stock, &st) == 0 && st.st_size > 0, "stat redirects");

    CHECK(read_all_open(prefix_stock, buf, sizeof buf) > 0 &&
          !strcmp(buf, "PREFIX-REPLACED\n"), "prefix rule redirects");

    /* A rule whose replacement is unreadable must fall through to stock. */
    CHECK(read_all_open(missing_stock, buf, sizeof buf) > 0 &&
          !strcmp(buf, "STOCK-MISSING\n"), "missing replacement falls back to stock");

    /* Write opens must never be redirected (mode 'w' stays on stock). */
    FILE *w = fopen(write_stock, "wb");
    CHECK(w != NULL, "write fopen opens");
    if (w) { fputs("WROTE-STOCK\n", w); fclose(w); }
    CHECK(read_all_raw(write_stock, buf, sizeof buf) > 0 &&
          !strcmp(buf, "WROTE-STOCK\n"), "write lands in the stock path");
    CHECK(read_all_raw(write_repl, buf, sizeof buf) > 0 &&
          !strcmp(buf, "ORIGINAL-WRITE-REPL\n"), "write never touches replacement");

    printf(fails ? "%d failed\n" : "ok\n", fails);
    return fails != 0;
}
