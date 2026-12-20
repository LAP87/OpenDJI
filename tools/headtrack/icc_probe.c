// icc_probe.c — read-only ICC channel open/close probe for DJI Goggles 2 (ZV900).
//
// Build with the Android NDK (AArch64); run on a rooted unit:
//   aarch64-linux-android28-clang -O2 -o icc_probe icc_probe.c -ldl
//   adb push icc_probe /data/local/tmp/ && adb shell chmod 755 /data/local/tmp/icc_probe
//   adb shell /data/local/tmp/icc_probe 0
//
// It only opens and closes one MCU ICC channel pair (ap0-mcu0-N + mcu0-ap0-N)
// through libduml_hal.so and does not send or receive application data.
// On the bench G2 (build 10.00.81.84), channel 1 is held by dji_sys and
// channel 2 by dji_blackbox; channel 0 is free and opens cleanly from su.
//
// SELinux note: su is allowed to open /dev/icc_dev (device chr_file), but
// not to connect to the DUSS unix sockets.  Keep this probe free of writes.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*hal_init_fn)(void *);
typedef void (*hal_deinit_fn)(void);
typedef int (*hal_open_fn)(const char *, void *, void **);
typedef int (*hal_close_fn)(void *);

struct hal_entry {
    const char *name;
    void *attach;
    void *detach;
    void *priv;
};

// icc_chnl_open, kernel ABI (include/uapi dji icc): name[16], type u8,
// shm_type u8, (2 pad), shm_buf_size u32.
struct icc_open_cfg {
    uint32_t type;         // 0 = source (ap0-mcu0-*), 1 = target (mcu0-ap0-*)
    uint32_t shm_type;     // 0 = SRAM/DDR default used by the stock HAL
    uint32_t shm_buf_size; // 1024 bytes (0x400) used by dji_sys/dji_blackbox
    uint32_t pad;
};

int main(int argc, char **argv) {
    int ch = argc > 1 ? atoi(argv[1]) : 0;
    if (ch < 0 || ch > 2) {
        fprintf(stderr, "channel must be 0, 1 or 2\n");
        return 2;
    }

    void *h = dlopen("libduml_hal.so", RTLD_NOW);
    if (!h) {
        fprintf(stderr, "dlopen libduml_hal.so: %s\n", dlerror());
        return 1;
    }
    hal_init_fn hal_init = (hal_init_fn)dlsym(h, "duss_hal_initialize");
    hal_deinit_fn hal_deinit = (hal_deinit_fn)dlsym(h, "duss_hal_deinitialize");
    hal_open_fn hal_open = (hal_open_fn)dlsym(h, "duss_hal_device_open");
    hal_close_fn hal_close = (hal_close_fn)dlsym(h, "duss_hal_device_close");
    void *attach = dlsym(h, "duss_hal_attach_linux_icc");
    void *detach = dlsym(h, "duss_hal_detach_linux_icc");
    if (!hal_init || !hal_open || !attach || !detach) {
        fprintf(stderr, "missing libduml_hal symbols\n");
        dlclose(h);
        return 1;
    }

    char txname[64], rxname[64];
    snprintf(txname, sizeof txname, "/dev/icc_dev:ap0-mcu0-%d.0", ch);
    snprintf(rxname, sizeof rxname, "/dev/icc_dev:mcu0-ap0-%d.0", ch);

    struct hal_entry table[3];
    memset(table, 0, sizeof table);
    table[0].name = txname;
    table[0].attach = attach;
    table[0].detach = detach;
    table[1].name = rxname;
    table[1].attach = attach;
    table[1].detach = detach;
    hal_init(table);

    struct icc_open_cfg txcfg = {.type = 0, .shm_type = 0, .shm_buf_size = 0x400};
    struct icc_open_cfg rxcfg = {.type = 1, .shm_type = 0, .shm_buf_size = 0x400};
    void *tx = NULL, *rx = NULL;
    int rtx = hal_open(txname, &txcfg, &tx);
    int rrx = hal_open(rxname, &rxcfg, &rx);
    printf("ch=%d tx(%s) open=%d handle=%p errno=%d\n", ch, txname, rtx, tx, errno);
    printf("ch=%d rx(%s) open=%d handle=%p errno=%d\n", ch, rxname, rrx, rx, errno);

    if (rrx == 0 && rx) hal_close(rx);
    if (rtx == 0 && tx) hal_close(tx);
    if (hal_deinit) hal_deinit();
    dlclose(h);
    return (rtx == 0 && rrx == 0) ? 0 : 1;
}
