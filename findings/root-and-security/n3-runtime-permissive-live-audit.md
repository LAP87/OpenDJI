# N3 runtime-permissive live surface audit (Phase 3)

[Boot and recovery research](README.md) · [Runtime permissive surface](runtime-permissive-surface.md) · [Permissive-mod surface](../mods-and-ui/permissive-mod-surface.md) · [n3_selinux hardening](n3-selinux-hardening.md)

| Field | Value |
|---|---|
| Device / build | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`, active `/vendor` on `mmcblk0p16` (`vendor_2`) |
| Date | 2026-12-22 |
| Method | **LIVE** controlled bench session on stock internal-eMMC boot. Root ADB via the `19/31` blackbox RCE prop sequence (`u:r:su:s0`, `service.adb.root=1`), `dji_services` shell via the same RCE; runtime permissive via the hardened `n3_selinux.py` (Phase 2.2 build artifacts). Baseline was captured under Enforcing, then `enable --yes`, controlled tests, `disable`, `restore`, and cleanup. `/system` was not written; active `/vendor` was only temporarily changed by the Phase 2.2 helper and restored `ro`; the backed-up `panic` partition was restored and verified byte-exact. |
| Limitations | Single N3 `0900`/29024 unit. `su` here is the root-ADB shell (`service.adb.root=1`, full capabilities); earlier reports of denied raw block reads may reflect a different root-entry/context and were not reproduced. `kexec -e`, `reboot`, `dji_sys` ptrace, a UI `dji_glasses` relaunch with `/data` preload, full mod-suite injection, passive-kprobe module and BackgroundRecord start/landing were not performed. No spare microSD was attached. Taint was `4097` from the Phase 2.2 MIT helper modules until reboot. |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence).
Raw outputs and scratch helper sources/binaries are kept in the local session
scratch (`n3-phase3-live/`), not committed here. The verified 26-target
`safe_restore` backup and a fresh 16 MiB `panic` backup were retained.

## 1. Capabilities, credentials and namespaces

All values were read live from `/proc/<pid>/status`, `/proc/<pid>/attr/current`
and `/proc/<pid>/ns/*` under stock Enforcing then Permissive; the same values
were observed in both modes because Linux capabilities are not changed by the
SELinux mode.

| Process (pid) | SELinux context | CapInh | CapPrm = CapEff = CapBnd | CapAmb | NoNewPrivs | Seccomp | coredump_filter |
|---|---|---|---|---|---|---|---:|
| `su` shell | `u:r:su:s0` | `0` | `0000003fffffffff` | `0` | `0` | `0` | `0x23` (targets); shell `prctl(PR_GET_DUMPABLE)` = `1` |
| `dji_services` shell | `u:r:dji_services:s0` | `0` | `0000003fffffffff` | `0` | `0` | `0` |  |
| `dji_glasses` (898) | `u:r:dji_services:s0` | `0` | `0000003fffffffff` | `0` | `0` | `0` | `0x23` |
| `dji_sys` (896) | `u:r:dji_services:s0` | `0` | `0000003fffffffff` | `0` | `0` | `0` | `0x23` |
| `dji_media_server` (904) | `u:r:dji_services:s0` | `0` | `0000003fffffffff` | `0` | `0` | `0` | `0x23` |
| `dji_blackbox` (894) | `u:r:dji_services:s0` | `0` | `0000003fffffffff` | `0` | `0` | `0` |  |

- All processes share the same mount, net, pid and user namespaces:
  `mnt:[4026531840]`, `net:[4026531890]`, `pid:[4026531836]`,
  `user:[4026531837]`; `/proc/1/ns/mnt` is the same mount namespace.
- `Uid`/`Gid` are `0` for all. `Dumpable` is not exposed as a field in the
  5.4 `/proc/<pid>/status`; `su`'s shell reported `PR_GET_DUMPABLE=1` via the
  static helper. `dji_glasses`/`dji_sys`/`dji_media_server` are all in
  `u:r:dji_services:s0` (not separate domains) with the same full capability
  sets.
- The `su` shell had `/sys/fs/selinux/enforce` readable only after `enable`
  (AVC `permissive=1` logged); `getenforce` returned `Permissive` after
  `enable` and Enforcing was restored by `disable`.

## 2. Proc/sysfs/debugfs and driver surface

| Surface | Stock Enforcing | Stock Permissive | Evidence |
|---|---|---|---|
| `getenforce` / `enforce` | `su`: read denied; `dji_services`: `getenforce` = `Enforcing` | `su`: `Permissive`, `enforce=0`; `dji_services`: `Permissive` | `/sys/fs/selinux/enforce`, AVC `permissive=1` |
| `dmesg` | `su`: `klogctl: Permission denied`; `dji_services`: readable (305,147 B) | `su`: readable (315,137 B) | `dmesg` byte counts and tails |
| `/proc/iomem` | `su`: denied; `dji_services`: readable (System RAM / Kernel code / reserved / Crash kernel) | `su`: readable | `head /proc/iomem` |
| `/proc/kallsyms` | `dji_services`: `0` bytes | `su`: `0` bytes | `wc -c`; not readable through procfs despite full caps |
| `/proc/modules` | `su`: denied; `dji_services`: 19 modules | `su`: 19 modules; `lsmod` header + 19 rows | `cat /proc/modules`, `/system/bin/lsmod` |
| `/proc/version` | (not rechecked after disable) | `su`: readable (`Linux version 5.4.123-rt59...`) | `head -1 /proc/version` |
| `/proc/sys/kernel/*` | `su`: `kptr_restrict`/`dmesg_restrict`/`modules_disabled` denied; `kexec_load_disabled=0`, `perf_event_paranoid=2`; `dji_services`: `kptr_restrict=0`, `dmesg_restrict=0`, `modules_disabled=0`, `kexec_load_disabled=0`, `perf_event_paranoid=2` | `su`: all readable, `kptr_restrict=0`, `dmesg_restrict=0`, `modules_disabled=0`, `kexec_load_disabled=0`, `perf_event_paranoid=2` | sysctl reads |
| `/sys/fs/pstore` | `su`: denied; `dji_services`: empty directory | `su`: empty directory | `ls -la` |
| `/sys/kernel/debug` | `su`: listing denied (individual known paths stat-able); `dji_services`: 74 entries, `wakeup_sources` denied | `su`: listing and entries readable | `ls`/`ls -ld` |
| `/dev/mem` | (not rechecked) | `dd if=/dev/mem` -> `Operation not permitted` | `dd` stderr |
| `/dev/fmem` | (not rechecked) | write -> `Invalid argument` | `dd` stderr |

**Live built-in modules/drivers (stock Enforcing `dji_services`):**

- 19 modules loaded in `/proc/modules` / `lsmod`: `snd_usb_audio`,
  `spi_slave_nrf52810_rx`, `spi_nrf52810_rx`, `snd_usbmidi_lib`,
  `snd_rawmidi`, `snd_hwdep`, `snd_soc_dji_dummy_codec`, `designware_i2s`,
  `snd_soc_simple_card`, `snd_soc_simple_card_utils`, `vc_decoder`,
  `vc_encoder`, `codec_h264e_e3t`, `codec_r2t_e3t`, `codec_cdma_e3t`,
  `codec_h265e_e3t`, `codec_pm`, `vc_encoder_pm_jpeg`, `icc_chnl`.
- `/sys/bus/usb/drivers` contains `cdc_acm`, `cdc_ether`, `rndis_host`,
  `uvcvideo`, `usbhid`, `usb-storage` (plus `cdc_eem`, `cdc_ncm`,
  `cdc_subset`, `cdc_wdm`, `net1080`, `option`, `qmi_wwan*`, `usb_aoa`,
  `usbfs`, `snd-usb-audio`, `hub`, `usb`, `apple_roleswitch`). The built-in
  drivers are registered in the running stock kernel.
- `/sys/class/pwm/pwmchip0 -> .../f804c000.pwm0/pwm/pwmchip0` exists.
- `/dev/uinput` is a `10:223` char device and `/proc/misc` lists `223 uinput`.
- `/sys/class/video4linux` lists `video1`..`video20` (plus `v4l-subdev*`);
  sample names are `vdev<rin>`, `vdev<yin>`, `vdev<bout0>`, `vdev<cout1>` —
  DJI VOP nodes, not a UVC camera. `uvcvideo` is registered as a driver, but
  no UVC device/`/dev/video0` is bound in this session.

**Debugfs entries (stock Permissive `su`; also visible from Enforcing `dji_services` except `wakeup_sources`):**

- `/sys/kernel/debug/dji_lcdc_debug/lcdc/sv_tests/` contains read-only
  `axi_rd_err_test`, `axi_wr_err_test`, `close_out_en_test`, `pattern_test`,
  `sec_ddr_test`, `underflow_test`.
- `/sys/kernel/debug/kprobes/` has `enabled` (`1`), `blacklist` (216 lines),
  `list` (empty); `tracing` is absent (no tracefs/ftrace).
- `/sys/kernel/debug/offcpu_trace/` has `enable=0`, `pid_to_trace=0`,
  `threshold_ns=10000000`.
- `/sys/kernel/debug/rtmon/` (not `rt_mon`) has `enable` and
  `latency`/`runtime`/`tick_check` subdirectories; `/sys/kernel/debug/dji_breakpoint/`
  has `register`/`result`/`unregister`; `/sys/kernel/debug/reg_entry` is
  read-only. Top-level `rt_mon` and `dji_reg_tracer` do not exist; the actual
  entries are `rtmon` and `reg_entry`.

## 3. Controlled safety/injection tests (stock Permissive unless noted)

- **Block read/write and panic backup:** `su` read 512 B from
  `/dev/block/by-name/panic` and `/dev/block/by-name/vendor` successfully under
  **Enforcing** too in this root-ADB session (`service.adb.root=1`, full
  `CapEff`), which differs from the earlier Phase 0 statement that Enforcing
  denied `su` raw reads; that earlier result was not reproduced in this
  context. Under Permissive, `dd if=/dev/zero of=/dev/block/by-name/panic
  bs=512 count=1` wrote 512 zero bytes (`rc=0`, readback SHA-256
  `076a27c79e5ace2a3d47f9dd2e83e4ff6ea8872b3c2218f66c92b89b55f36560`). A fresh
  16,777,216-byte backup of the current panic partition was taken first
  (SHA-256 `b12ae898f9123110f304e3c59632b1966a826ea363de5e3d2284d80799957e13`;
  the older 2026-12-12 backup differed at `080acf35...`). Restore via `dd` from
  that backup returned `rc=0` and the readback 16,777,216-byte image matched
  `b12ae898...`; `/data/local/tmp/panic-restore.bin` was removed.
- **`kexec -c -l/-u` (load-only):** as `su` under Permissive, using
  `/data/dji/dbg-Image`, `dbg-retail-ram.dtb`, `dbg-rootfs.cpio.gz` and
  `dbg-bootargs` with `--mem-min=0x5000000 --mem-max=0x1dffffff`:
  `kexec -c -l` returned `rc=0` (`kexec_loaded` `0 -> 1`), and `kexec -c -u`
  returned `rc=0` (`kexec_loaded` `1 -> 0`). `kexec_crash_loaded` stayed `1`;
  no `-e`/`-p` was used and no reboot occurred. (`su` has full capabilities and
  the `kexec` load/unload path works under Permissive; `kexec -e`/reboot was
  not executed.)
- **Read-only `ptrace`:** static helper `ptrace_probe` (55,312 B, SHA-256
  `06889f2a22be7568a221c0cbc5710dc8d25cf643da3e316276b8444694411563`) as `su`
  under Permissive performed `PTRACE_ATTACH` + `waitpid` + `PTRACE_PEEKDATA` +
  `PTRACE_DETACH` on a scratch `sleep 30` process (`attach=ok`, `peek=...`,
  `detach=ok`, target alive) and on `dji_glasses` pid 898 (`attach=ok`,
  `peek=0x1c0001c970`, `detach=ok`, target alive in
  `u:r:dji_services:s0` after 1 s). `dji_sys` was not touched and no code/register
  modification was attempted.
- **`LD_PRELOAD` from `/data/local/tmp/odji` and tmpfs:** a freestanding
  constructor `.so` (67,728 B) printed `ODJI_PRELOAD_OK` when loaded via
  `LD_PRELOAD=... /system/bin/getprop ro.product.device` as `dji_services`
  under Permissive from both `/data/local/tmp/odji/test_preload.so` and
  `/tmp/test_preload.so`. The real `resource-redirect` mod was compiled with
  NDK r27c (`aarch64-linux-android28-clang`, 14,952 B, SHA-256
  `455723ea47a72587a42827e1e3feb53dd5a64019794a1fca2769f3c7d3acbfdb`) and run
  the same way from both `/data/local/tmp/odji` and `/tmp/odji-test`; its
  `open`/`stat` interposition with `dlsym(RTLD_NEXT)` redirected
  `stock.txt -> ours.txt` (`OURS_OK`/`OURS_TMP_OK`) and logged
  `rules loaded: 1`, `init, rules=1`, `redirect: ...`. No `/vendor` file was
  changed. Live labels observed on N3: `/data/local/tmp` and files created via
  adb/su there are `u:object_r:system_data_file:s0` (not `shell_data_file`);
  files created by `dji_services` under `/tmp` are
  `u:object_r:dji_services_tmpfs:s0`. Full `dji_glasses` UI relaunch with the
  `/data` preload list was not performed.
- **`mount --bind` in RAM:** toybox `mount --bind`/`-o bind` and a direct
  `mount(2)` helper (`mount_probe`, 25,920 B) returned `errno=22` (`Invalid
  argument`) for directory and file bind attempts under `/data/local/tmp` and
  on a freshly mounted tmpfs, from both `su` and `dji_services` under
  Permissive. `mount -t tmpfs tmpfs ...` itself succeeded (`rc=0`, permissive=1
  AVC `mount` logged), then was unmounted. No bind mount was created and no
  `/system/etc/audio/buzzer.json` or `/mnt/media_rw/emulated` change was
  attempted. This **disproves** `mount --bind` on this N3 `0900` kernel/context
  even under runtime Permissive.
- **`BackgroundRecord` storage:** baseline counters and files were inspected
  (`mmcblk0p24/stat` write I/O 2/sectors 16; `mmcblk1p3/stat` present; existing
  `/mnt/media_rw/emulated/0.mov..9.mov` from 2026-12-04), but no new
  BackgroundRecord start/stop was triggered (to avoid deliberate eMMC writes,
  with bind mounts unavailable); live start/landing and path-interposition
  redirection remain unverified.

## 4. Cleanup and final state

All scratch files created on the device (`/data/local/tmp/odji`,
`ptrace_probe`, `mount_probe`, test directories, `/tmp/odji-test`,
`/tmp/test_preload.so`, `/data/local/tmp/panic-restore.bin`) were removed;
`n3_selinux.py disable` returned `SELinux: Enforcing` and `restore` returned
`restored: vendor slice zeroed and verified, dmslice removed`. Final `status`:
`dji_services: Enforcing`, `adb su: Enforcing (su read denied)`,
`dmslice: absent`; `/vendor` on `mmcblk0p16` `ro` with 14 entries, no
`/vendor/n3_selinux*`, no `/data/dji/n3_selinux*` or `.vendor_push_stage`, TCP
4444 closed after every command, `ro.boot.init_rc` empty, `ro.boot.selinux`
Enforcing. Taint is `4097` from the temporary MIT helper modules until the next
reboot. The `panic` partition was restored byte-exact; `/system` was untouched
and the active vendor contents were not rewritten beyond the temporary
`n3_selinux_dmslice` helper.
