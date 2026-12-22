# N3 early boot hook and pre-free `.init` capture

**Date:** 2026-12-18 · **Device:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`,
active slot 2, SELinux enforcing · **Scope:** normal cold boot. No SD card or partition
was changed.

## Mechanism

N3 `/init` is a DJI-forked Android 9 init. In the second stage,
`property_load_boot_defaults()` runs before `LoadBootScripts()` and reads
`/system/etc/prop.default`, `/product/build.prop` and `/vendor/default.prop`.
Properties loaded from the `/vendor` prefix are applied under `u:r:vendor_init:s0`;
`ro.boot.init_rc` resolves to `default_prop`, is unset in stock boot, and
`vendor_init` is allowed to set `default_prop`.

`LoadBootScripts()` checks `ro.boot.init_rc`. When the property is non-empty, init
parses **only** that file. Otherwise the stock parse list is:

1. `/init.rc` (imports `/init.environ.rc`)
2. `/init.devtmpfs.rc`
3. `/system/etc/init` (29 sorted `*.rc` files)

N3 has no `/init.ueventd.rc`, and its init has no `/vendor/etc/init`,
`/product/etc/init` or `/odm/etc/init` branch.

A stock-preserving hook imports the same list and imports its own rc last:

```text
import /init.rc
import /init.devtmpfs.rc
import /system/etc/init
import /vendor/<hook>.rc
```

The flat stock file `/vendor/default.prop` (`vendor_file`, 210 B, SHA-256
`fd8116d7cc98266f73ae2e769c375585d53356d6adc3fc894b1f0d402d463619`) receives one appended
line, `ro.boot.init_rc=/vendor/<hook>.rc`. Flat `/vendor` files are sufficient; no
directory creation in `/vendor` or `/vendor/etc` write is required. The hook rc starts
a disabled, oneshot `early-init` service using a `dji_services_exec` binary
(`/system/bin/dji_kmsg` is the small carrier; `/system/bin/dji_glasses` is the
alternative) with `LD_PRELOAD` pointing to a flat `/vendor/*.so`. The constructor runs
before the carrier's `main`, performs its work and exits. If the service fails, the
imported stock rc files still boot normally.

The `early-init` action runs earlier than the previously assessed N3 candidates:
`gps.default.so` loading (~3–7 s estimated), `coredump_monitor` (~5.8–6.5 s),
`/cache/upgrade_test` (~9.19 s) and `sys_perf` (~68 s first scan). It also avoids the
G3-style delay pad for pre-free capture.

## Live boot timeline

Kernel timestamps from the hook boot (normal cold boot, N3 fw 0900 / build 29024):

| Event | Uptime (s) |
|---|---:|
| init parses `/vendor/<hook>.rc` | 0.600265 |
| init parses `/vendor/<early>.rc` | 0.619565 |
| init starts the capture service | 0.637077 |
| constructor start (`CLOCK_BOOTTIME`) | 0.747478 |
| constructor end | 0.751816 |
| `Freeing unused kernel memory: 576K` (`free_initmem`) | 1.842629 |

The constructor took 4.3 ms: it opened `/dev/fmem`, read 589,824 B from physical
`0xEB0000..0xF3FFFF` (`.init`, System RAM below `0x3b9fffff`), wrote them to a
devtmpfs file under `/dev` and exited. Status reported `result=ok`,
`read_bytes=589824`, `write_bytes=589824`, `fmem_open_errno=0`, `uid=euid=0`.
The capture used **zero eMMC writes** and completed about 1.09 s before
`free_initmem()`; the G3 `/data/remote_cache` hardlink pad is not needed.

## Capture hashes and init witnesses

- Capture: 589,824 B, SHA-256
  `53cebd08f54d00a334c3699b237456a6bb1bc7ce63b6e8b46933f5ba9c79fe82`.
- `init_text_sha256` (`capture[0:0x36A40]`, `_sinittext.._einittext`):
  `6ac4b348f624a5e8d9a5e90046d192590c0fbcb94ba5e1d67a8884a9f2da1e4e`.
- The earlier warm dumps do not contain pre-free `.init` bytes (freed and reused
  pages); this is the pre-free data for build 29024.

| Witness | Capture bytes | Result |
|---|---|---|
| `start_kernel+0x34` | `6bc9c997` | matches expected branch |
| `optee_driver_init+0x374` | `55fae697` | matches expected branch |
| `genpd_power_off_unused+0x50` | `737646f9…` | N3-specific encoding (G3 expectation was `73ba45f9…`); use N3 bytes as the profile baseline |

## Stock preservation, restore and recovery

The install stages and verifies flat `/vendor` files first, changes
`/vendor/default.prop` last in place, and leaves `/vendor` read-only. After the test
the stock `default.prop` was restored byte-exact (`fd8116…`), the flat hook files were
removed, `/vendor` was remounted `ro`, and the device was rebooted. Post-reboot live
checks showed stock USB (`2ca3:0020`, 8 interfaces, no ADB), stock UI service running,
empty `ro.boot.init_rc`, and no remaining hook or mod files. A further hard reboot also
returned stock.

The stock DUML `19/31` handler remains available in the stock no-ADB composition; a
`dji_services` inline USB switch restored root ADB in about 5 s. The stock rescue
baseline is the verified 26-target raw backup from `tools/safe-restore` and the stock
0900 vendor image.

## Limitations

- Verified on one N3 unit, fw `01.00.0900` / build `29024`, normal boot only; charger
  boot was not tested.
- Modifying `/vendor/default.prop` is boot-critical: a missing or malformed hook rc
  prevents init from loading the stock scripts. Flat files must be verified before the
  property edit, and restore must put the stock `default.prop` back before deleting the
  flat files.
- The hook was verified as a pre-free `.init` capture mechanism. Early SD-card mount,
  `kexec`, full SD-hosted OS integration and DVR/media storage on SD remain separate
  work items; see [N3 SD-card OS](n3-sd-card-os.md).
- Runtime SELinux permissive (PR #92) is volatile stock-kernel RAM state that returns
  to Enforcing on reboot and does not carry across `kexec`; it is not a cold-boot
  carrier and does not replace this hook or the SD-OS boot gate. See the
  [runtime-permissive implications](n3-sd-card-os.md#runtime-permissive-implications-and-validation-plan-2026-12-22).
