/* Host test for the api.h helpers: odji_health_frame() must resolve the
 * loader's exported odji_health_signal(), and odji_flag_enabled() must follow
 * the file convention. Built with -rdynamic so dlsym(RTLD_DEFAULT) sees the
 * executable's own symbols (the loader is LD_PRELOADed in the real UI). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "../api.h"
#include "marker.h"

/* Stand-in for the loader's exported symbols. */
volatile unsigned long odji_frames_flowed;
volatile int odji_health_active;

void odji_health_signal(void)
{
    odji_health_active = 1;
    __atomic_add_fetch(&odji_frames_flowed, 1, __ATOMIC_RELAXED);
}

int main(void)
{
    int fail = 0;

    odji_health_frame();
    odji_health_frame();
    if (odji_frames_flowed != 2 || !odji_health_active) {
        printf("test_health: FAIL signal frames=%lu active=%d\n",
               odji_frames_flowed, odji_health_active);
        fail = 1;
    }

    char path[] = "/tmp/odji_flag_test_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { perror("mkstemp"); return 1; }
    close(fd);
    if (!odji_flag_enabled(path)) {
        printf("test_health: FAIL flag present not seen\n");
        fail = 1;
    }
    unlink(path);
    if (odji_flag_enabled(path)) {
        printf("test_health: FAIL flag removed still seen\n");
        fail = 1;
    }

    /* enabled/ marker filter: no dir -> all; dir -> marker only */
    char d[] = "/tmp/odji_marker_XXXXXX";
    if (!mkdtemp(d)) { perror("mkdtemp"); return 1; }
    if (!odji_marker_enabled(d, "x.so")) {
        printf("test_health: FAIL missing enabled dir must allow all\n");
        fail = 1;
    }
    char ed[512];
    snprintf(ed, sizeof ed, "%s/enabled", d);
    if (mkdir(ed, 0755) != 0) { perror("mkdir"); return 1; }
    if (odji_marker_enabled(d, "x.so")) {
        printf("test_health: FAIL empty enabled dir must skip\n");
        fail = 1;
    }
    char mk[1024];
    snprintf(mk, sizeof mk, "%s/x.so", ed);
    FILE *mf = fopen(mk, "w");
    if (!mf) { perror("fopen marker"); return 1; }
    fclose(mf);
    if (!odji_marker_enabled(d, "x.so")) {
        printf("test_health: FAIL marker must enable\n");
        fail = 1;
    }

    /* state-dir helpers: env override wins, path join handles slashes,
     * thread-local odji_state_file returns distinct slots per call. */
    char joined[32];
    if (odji_join_path(joined, sizeof joined, "/data/local/odji/", "x") != 0
        || strcmp(joined, "/data/local/odji/x") != 0) {
        printf("test_health: FAIL join trailing slash -> %s\n", joined);
        fail = 1;
    }
    if (odji_join_path(joined, sizeof joined, "/data/local/odji", "x") != 0
        || strcmp(joined, "/data/local/odji/x") != 0) {
        printf("test_health: FAIL join no slash -> %s\n", joined);
        fail = 1;
    }
    if (odji_join_path(joined, sizeof joined, "", "x") != 0
        || strcmp(joined, "x") != 0) {
        printf("test_health: FAIL join empty dir -> %s\n", joined);
        fail = 1;
    }
    if (odji_join_path(joined, 4, "/tmp", "abcdef") == 0) {
        printf("test_health: FAIL join truncation accepted: %s\n", joined);
        fail = 1;
    }
    setenv("ODJI_STATE_DIR", "/tmp/odji-state-test", 1);
    if (strcmp(odji_state_dir(), "/tmp/odji-state-test") != 0) {
        printf("test_health: FAIL state dir env -> %s\n", odji_state_dir());
        fail = 1;
    }
    const char *p1 = odji_state_file("one");
    const char *p2 = odji_state_file("two");
    if (strcmp(p1, "/tmp/odji-state-test/one") != 0
        || strcmp(p2, "/tmp/odji-state-test/two") != 0 || p1 == p2) {
        printf("test_health: FAIL state_file p1=%s p2=%s\n", p1, p2);
        fail = 1;
    }
    unsetenv("ODJI_STATE_DIR");

    if (!fail)
        printf("test_health: OK (frames=%lu active=%d, flags + markers + state ok)\n",
               odji_frames_flowed, odji_health_active);
    return fail;
}
