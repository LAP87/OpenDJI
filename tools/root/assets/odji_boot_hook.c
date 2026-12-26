/*
 * odji_boot_hook.so - N3 boot-start preload bootstrap for standalone mods.
 *
 * /vendor/odji_boot.rc starts the stock dji_services_exec binary
 * /system/bin/dji_glasses with this library preloaded and ODJI_BOOT=1.
 * Init's existing dji_services_exec transition puts that process in
 * u:r:dji_services:s0. The constructor only acts with the marker, drops the
 * preload/marker and execs the flat /vendor/odji_boot.sh launcher. The launcher
 * re-arms the stock /cache/upgrade_test saved-command trigger, starts the
 * mute loop, waits for the stock UI, then execs dji_glasses with
 * /vendor/libodji_loader.so preloaded.
 *
 * MIT, original OpenDJI code. Own hardware only.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void hook_log(const char *what)
{
    int fd = open("/data/local/odji/boot.log",
                  O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd >= 0) {
        (void)write(fd, "odji_boot_hook: ", 16);
        (void)write(fd, what, strlen(what));
        (void)write(fd, "\n", 1);
        close(fd);
    }
}

__attribute__((constructor)) static void odji_boot_hook_ctor(void)
{
    const char *en = getenv("ODJI_BOOT");
    if (!en || strcmp(en, "1") != 0)
        return;

    unsetenv("ODJI_BOOT");
    unsetenv("LD_PRELOAD");
    execl("/system/bin/sh", "sh", "/vendor/odji_boot.sh", (char *)0);
    hook_log("exec /vendor/odji_boot.sh failed");
    _exit(127);
}
