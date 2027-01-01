# Changelog

## Unreleased (Live Analog VTX Decode, Goggles 2/3 SDR Parity & Public Cleanup)

- **`n3_dump.sh` reads the active A/B slot from the goggles.** `--list` and
  `partition_index.txt` mark each slot partition active or inactive instead of
  always naming slot 2 as active on fw `0900`. Checked on N3 `1500`.
- **N3 runtime permissive through an init policy load.** `tools/root/n3_selinux_policy.py`
  switches a fw `0900` N3 between enforcing and permissive from the root ADB shell.
  init loads the unit's own policy, extended with `setenforce` for `su`. No kernel
  module, partition write or TCP listener. See
  [runtime permissive via init](findings/root-and-security/selinux-and-injection.md#6-runtime-permissive-via-an-init-policy-load).
- **N3 1300 `pwr.bin` transmit-power table mechanism mapped; live RAM re-point/restore
  verified.** Added `sdr/pwr_tables.py` (SDRH parser/validator, variant diff,
  byte-compatible container writer, `CMD_W32_BATCH` re-point planner, selftest) and
  `findings/sdr/pwr-tables.md`. Root-ADB pulls on `e3t_zv300` build `38448` confirm the
  live `pwr.bin` (`00329298…`, `wa520` `b7032c1c…`). Live LK dump showed N3 1300
  AP/L1C plaintext is byte-identical to N3 1000 (AP sum32 `0x97e58c22`, L1C `0x9f52c600`),
  enabling an `e3t_zv300_1300` bring-up profile sharing `s2_ap_hook_n3_1000.bin`, and
  `s2_usb3_ctl` gained `w32batch` for `CMD_W32_BATCH`. CP IPC `0x802f` selects one of 15
  8192-byte source blocks; AP loads `index<<13` to `0x73000000` and writes
  `share_info[13]=index+1` (live `01` vs stock `06`); only the active block is resident
  (blocks 1–11 overlap runtime/`rf_nvram`/`amt`, blocks 12–14 are L1C2 at `0x73018000`).
  L1C `0x7102b604`/`0x7102ca20` and CP `rrm_pwr_table` read the same base; N3 1000/1300
  bands 6–7 use 7 rows × 32 packed u32 records at `0x1cd4`/`0x2054`. Active block 0 was
  read, volatile-written and restored byte-exactly; disabling one channel's rows did not
  block RX tune. No RF/PA measurement or flash write; full unlock remains open.
- **Phase 6 offline target profiles, exact-vermagic builds and sys_perf transport
  prep (host/offline verified, no hardware).** Added `tools/root/target_profiles.py`
  for N3 `0900`/`1000` and G3 `1400`/`1600`, `tools/root/sys_perf_transport.py`
  for the `dji_services` shell path without `19/31` (16 `ktop.log.*` hooks in
  `/blackbox/system/sys_perf/{0..3}`, loopback adb forward, exact hook cleanup),
  and `n3_selinux_build.sh --target/--modules-only` with emitted-vermagic check.
  `n3_selinux.py` now detects/validates device/version/build profiles and checks
  both module vermagics for `enable`/`disable`, uses sys_perf transport/dmslice
  install on N3 `1000`, and
  refuses live G3 commands pending the carrier audit. Verified archived
  `kheaders.ko`/CIL/config/sys_perf facts, N3 `1000` zero 124 MiB OTA slice, four
  target module builds, and 137 host tests (136 OK + 1 skip; 20/20 with four
  real `kheaders.ko`). See
  [Phase 6 offline targets](findings/root-and-security/phase6-offline-targets.md).
- **N3 Phase 5.1 live volatile-hook bench (2026-12-23, stock N3 `0900`/29024).**
  Default TX/RX hook accepted TXDFE same-value write (`w32 0x52080000 = 0xc4680000`
  → `rb=0xc4680000`). `ODJI_PROFILE=1` daemon `host16` async snapshot
  (`8192×8`) reported `loop_ms=118`, `in_mbps=16.5`, `cpu_usb=72%`,
  `usb_calls=56`, `usb_bytes=110100480`, `usb_high_water=8`, 0 errors/fallbacks
  vs sync `loop_ms=122–127`, `in_mbps=15.3–16.0`, `cpu_usb=83–86%`; a separate
  async session stalled after one stream at the next synchronous command (open
  issue). Pool widen 16384 raised `bench-async` 8 MiB from 31.84 to
  96.13–97.79 MB/s and `revert` restored `2048/5`; N3 `demods8` ap8 was
  4.08–4.32 MB/s; coarse `gate-scan` estimated ~530 ms N3 cycle. Privileged
  RT/IRQ/debugfs readings remained permission denied under Enforcing.
  Staging `/data/local/tmp/odji` removed, stock `2ca3:1020` restored, boot_id
  unchanged, `/vendor` `ro` 14 entries, `crash_counter=0`, TCP 4444 closed. See
  [N3 SDR baseline §8](findings/sdr/n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved).
- **Default TX/RX SDR hook and wording cleanup.** `sdr/s2_ap_hook.c` now leaves
  TXDFE (`0x52080000..0x5209ffff`) writable in every N3/G3 default build while
  keeping the CP/TX core release window (`0x50013150..0x5001315f`) guarded for
  stability. Removed the `ODJI_TX_ENABLE`/`_tx.bin` build split and updated
  docs, comments, contract checks and the SDR contract test to describe TX/RX
  operation. See [SDR README](sdr/README.md) and
  [TX path](findings/sdr/tx-path.md).
- **N3 daemon depth-N usbfs async adapter (Phase 5.1, host-verified).** Added
  freestanding `sdr/usb_async.c/.h` over `usb_bulk_stream` behind opt-in
  `--usb-async`/`ODJI_USB_ASYNC=1` (`chunk` 1024..65536 default 8192, `depth`
  1..32 default 8; strict CLI/env validation; default sync path and progressive
  AP8 unchanged). Enabled mode routes large bulk-IN payloads (commands 5/12/13/15,
  len≥16384) through depth-N submit/reap/cancel with idle timeout, exact payload
  sink and sync fallback; errors reject partial payloads, and an incomplete
  cancel poisons the static pool and blocks sync bulk I/O on that fd until
  close + `usb_async_reset()`. `analog.status` adds
  `usb_async`, `usb_chunk`, `usb_depth`, `usb_calls`, `usb_bytes`,
  `usb_high_water`, `usb_fallbacks`, `usb_fallback_bytes` (64-bit), `usb_errors` only when
  enabled (9 flow-index records). Launcher validates `ODJI_USB_ASYNC*` before builds/deploy.
  Host tests: `test_usb_async.c` passes (incl. poison/reset, max depth/chunk); `test_usb_bulk`
  98 checks; `test_sdr_stage_dir.py` 7 tests; `test_n3_ap8.sh` QEMU builds/runs
  scalar+parallel with matching `--verify-ap8*` hashes + CLI smoke; contract tests
  updated. Live N3 async A/B remains pending an approved SD-OS/volatile-hook bench.
  See [N3 SDR baseline](findings/sdr/n3-sdr-baseline.md#7-daemon-depth-n-async-opt-in-host-verified).
- **N3 SDR runtime-USB baseline and passive USB/SPI/GPIO/VSync tracer (Phase 5).**
  Added `tools/field/usb_descriptor_parse.py` + live N3 `2ca3:1020` fixture
  (412 B, SHA-256 `4c1087d8…`): 11 `ff/43/01` interfaces, 22 bulk endpoints
  `wMaxPacketSize=1024`, all 22 SS companions `bMaxBurst=0`/`bmAttributes=0`
  (`MaxStreams=0`), iface 10 `0x0b`/`0x8b` unbound, ifaces 4/7/8/9 `usbfs` —
  Bulk Streams disproven as current capability and stale 512/no-companion claims
  corrected. Documented that `s2_sdr_daemon` remains synchronous (depth-N only in
  `s2_usb3_ctl bench-async`/`streamraw`), pool-widen/ap8/~507 ms remain unmeasured,
  and 5.3 native host `.ko` is not triggered. Added passive GPL v2
  `tools/kernel/n3_usb_spi_trace.c` (9 required probes + 5 optional module-local
  probes; live 9/9 `match=1`, 5/5 optional resolved, `gpio_ready=3`): ~295–302 URB
  submits/s cross-checked against `2-1/urbnum`, ep8 IN 12288 B actual ~4042–4044,
  SPI-slave callback cycle ~5.00 ms (~200 Hz), `dw_slave_irq`/`vsync_wait`/
  `gpio_set` 0; clean `rmmod_rc=0` and carrier/vendor restore. New tests: 7
  descriptor parser, 5 SDR source contract, 7 kprobe module. See
  [N3 SDR baseline](findings/sdr/n3-sdr-baseline.md) and
  [bring-up gates](docs/guides/n3-sdos-bringup-gates.md).
- **N3 USB-C OTG host and built-in USB drivers (Phase 4.3).** Added read-only
  `tools/field/n3_usb_census.py` (OTG/UDC/driver/binding/USB/regulator/DT census;
  9 host tests; no sysfs writes/modules) and documented N3's external USB0
  (`f9100000.usb` OTG) vs internal USB1 host (`f9000000.usb`), `otg_state` action
  vs read-index semantics, and the corrected `ac103_change_usb_debug_mode` path.
  Live read-only census plus two controlled cable-swap host windows with a
  self-powered OP5 USB-C ConfigFS gadget (ACM+ECM then ACM+RNDIS) verified automatic
  N3 `otg_state` `3 -> 9 host`/`as_dfp`, `xhci-hcd.0.auto` roots `usb3`/`usb4`,
  `3-1` `1d6b:0104` high-speed, built-in `cdc_acm` (`ttyACM0`), `cdc_ether` (ECM)
  and `rndis_host` (RNDIS) bindings/net `usb0`, and clean return to `3 peripheral`
  without reboot. OP5 `extcon0 SDP=1`/UDC configured with `vbus5v0_typec=disabled`
  showed host session/role; exact VBUS voltage/current, active UVC capture, RNDIS/ECM/
  ACM data paths and missing-chip drivers remain pending. Cleaned N3 watcher/log and
  OP5 gadget; restored the OP5 host DTB and reboot (verified); N3 stayed stock Enforcing
  boot_id `1f995947…`, vendor `ro`, `crash_counter=0`, TCP 4444 refused. See
  [N3 USB host/OTG baseline](findings/digital-video/n3-usb-host-otg-baseline.md) and
  [USB host bench](docs/guides/n3-usb-host-bench.md).
- **N3 display/VSync, input/PWM and codec ABI (Phase 4.2).** Added passive GPL v2
  `tools/kernel/n3_vsync_probe.c` (kprobes on exported VOP vsync/te_in/config
  IRQ handlers; live 60.0001 Hz VSYNC, 16.66664 ms mean, 15.5101 ms VSYNC→CFG
  offset; `te_in` no events) and `n3_input_probe.c` (passive `input_handler` for
  `gpio_keys`/`omc_keys` EV_KEY, no filter/grab/inject; live connected=2 and
  clean detach after fixing a NULL-`id_table` crash that produced a 61,906 B
  pstore panic record and stock rollback). Documented the stock read-only
  `/proc/display`/IRQ/PWM/input/codec baseline, non-passive `test_disp` risks,
  `/dev/codec-h264e` ioctl table and legacy ION/GET_PA ABI; active userspace
  display/codec tests remain pending. Tests: 13 new host tests (6 VSync + 7
  input), 71 `tools/kernel` tests with artifacts OK (1 optional skip). See
  [N3 display/VSync/input/DVR](findings/mods-and-ui/n3-display-vsync-input-dvr.md)
  and [bring-up gates](docs/guides/n3-sdos-bringup-gates.md).
- **N3 SD-OS Phase 4.1 read-only probe and preflight.** Added
  `tools/kernel/n3_probe_baseline.py`/`n3_probe_baseline.h`/`n3_probe_symvers.txt`
  (N3 `0900` image/kheaders/FDT baseline; proves `sdhci_dji_ops+0xC8` is
  `dji_save_tuning` `0xffffffc01082bc08`), `n3_ro_probe.c` (one-shot GPL v2
  read-only real-header module: transient kprobe lookup + `probe_kernel_read`,
  runtime-PM-guarded DMAC/DDR-trace `ioremap` reads, LCDC/MCTF clock-gate
  inspection via `__clk_is_enabled`; no MMIO writes, returns `-ECANCELED`),
  `n3_blk_trace.c` (passive GPL v2 `blk_mq_start_request` kprobe ring/proc for
  `mmcblk0` PID/LBA writes with a raw spinlock), and `n3_sdos_preflight.py`
  (backup/payload/card/read-only ADB stock gates). Host build verified against
  N3 `0900` `kheaders.ko` (14,256 B, 21 exports resolved, exact vermagic); live
  probe loaded as `dji_services` Enforcing with `sdhci_dji_ops+0xC8`
  `ARMED_MATCH`, LCDC/MCTF clock state and DMAC/DDR-trace reads; block kprobe
  captured 127 `mmcblk0` write events; ramoops/pstore bound and an 83,937 B
  record survived kexec; controlled one-shot SD-OS `kexec -e` booted with eMMC
  absent and stock rollback returned Enforcing with `crash_counter=0` and
  vendor `ro`; preflight 39/0/2; 58 `tools/kernel` tests OK (1 optional skip).
  Raw VOP quiesce writes and fresh panic-record survival remain pending. See
  [N3 SD-OS probe](findings/firmware/n3-sdos-probe.md) and
  [bring-up gates](docs/guides/n3-sdos-bringup-gates.md).
- **N3 runtime SELinux permissive.** `tools/root/n3_selinux.py` switches a fw `0900`
  N3 between enforcing and permissive. A kernel module loads from a labelled ext4
  image in an all-zero slice of the inactive vendor slot, and `restore`
  zeroes the slice and deletes dmslice; when dmslice is already absent it
  temporarily installs/removes the host-built helper from `--build` to inspect
  the slice (Phase 2.2 live-validated on stock Enforcing). See
  [runtime permissive](findings/root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module).
- **Runtime-permissive surface validation and Phase 0 reconciliation.** Cross-track
  review of PR #92 covers capability/DAC/userspace limits, module ABI and
  `kheaders.ko` embedded configs/exports, N3 `1000`/G3 applicability, storage
  alternatives, SD-card OS/bootchain, mods/display/input/DVR, SDR/USB/RT and
  external USB-video driver options (including built-in UVC/USB-net/serial drivers
  and absent chip drivers), with confirmed code-review follow-ups and validation
  plans. External R1–R4 scoping is clarified as a temporary bring-up guardrail
  (R5 remains out of scope). Tooling fixes: `install_mods.py` follows `mod.json`
  `preload` flags and supports `--only`; `memfd_probe.c` guards the missing ELF
  loader header; `tools/README.md` lists `n3_selinux.py` and `n3_dump.sh`. See
  [runtime permissive surface](findings/root-and-security/runtime-permissive-surface.md),
  [permissive-mod surface](findings/mods-and-ui/permissive-mod-surface.md),
  [permissive SDR host](findings/sdr/permissive-sdr-host.md),
  [USB host driver options](findings/digital-video/usb-host-driver-options.md) and
  [22 December log](findings/log/2026-12-22.md).
- **Phase 0.3 live-evidence absorption.** Integrates the N3 `01.00.0900`
  decompilation closeout (647 programs / 506,559 rows in
  `zv300-0900-plus.csv.gz`), post-closeout deep dives, N3 SD-OS permissive
  evaluation, live N3 SD-OS telemetry (display/backlight/PWM, `omc-v1`
  temperature, media storage, hardware H.264 encode, VTX route/antenna survey),
  freestanding DVR helpers/tests, temperature-validity propagation, 26-mod
  documentation, the N3 coverage roadmap and G3 `1600` SD-OS live validation.
  The flow index records 177 items including the new `temp_valid` status field.
  See [decompilation closeout](findings/firmware/zv300-decompilation-closeout.md),
  [N3 SD-OS permissive evaluation](findings/firmware/n3-sd-os-selinux-permissive.md),
  [N3 coverage roadmap](findings/firmware/n3-coverage-roadmap.md),
  [G3 1600 SD OS validation](findings/firmware/zv902-1600-sdos-live.md) and the
  [22 December log](findings/log/2026-12-22.md).
- **Phase 1 offline kernel ABI, export matrix and DJI subsystem map.** Added
  `tools/kernel/` offline parsers/tests and findings: N3 `0900` (5,410 non-GPL /
  4,707 GPL-only) and G3 `1600` production exports (5,418 / 4,707, +8 non-GPL
  including `dji_iris_*`/LZ4), identical PREL32 exports for G3 `1400`/`1600`
  `Image_k2`; a real-header GPL v2 module build chain from `kheaders.ko`
  confirming `struct module` `0x380`/`init` `0x188`/`exit` `0x330`, arm64
  placeholder sections and vermagic across N3 `0900`/`1000` and G3
  `1400`/`1600`; a DJI subsystem map covering 18 `dji_display_*` signatures,
  `/dev/mem` `DEVMEM_ADDR_LIMIT`/`DJI_STRICT_MEM` gates, SELinux
  disable/writable-hook conditions and monitors; and G3 storage/init checks
  showing a free all-zero 124 MiB slice on G3 `1400` vendor images (G3 `1600`
  raw image unavailable) and stock zram swap configuration. See
  [kernel export matrix](findings/root-and-security/kernel-export-matrix.md),
  [module build chain](findings/root-and-security/kernel-module-build-chain.md),
  [DJI kernel subsystems](findings/root-and-security/dji-kernel-subsystems.md)
  and [G3 storage/init](findings/firmware/g3-storage-init-offline.md).
- **Phase 2.1 `n3_selinux` hardening.** `n3_selinux_mod.c` now releases the
  `prepare_kernel_cred()` reference via an inline usage decrement + `__put_cred`
  only on zero (verified against target `cred.h`/layout on all four builds) and
  checks `kernel_write`/`filp_close` errors; `n3_selinux_dmslice.c` uses
  fail-closed `/proc/self/mountinfo` `st_rdev` matching, `_Alignas`, strict
  sector parsing with `BLKGETSIZE64` bounds and bounded target parameters;
  `n3_selinux.py` has strict slot/install checks, remote stderr capture,
  remount warnings, host image-SHA verification in `disable`, and `restore`
  without dmslice. Tests (`test_n3_selinux*.py`, including 175 C checks and
  module ELF/mock-kernel tests) are wired into CI. TCP 4444 remains documented
  as an all-interface root listener while running because stock busybox `nc`
  lacks `-s`. See
  [n3_selinux hardening](findings/root-and-security/n3-selinux-hardening.md).
- **Phase 2.2 N3 stock `0900` Enforcing live validation.** After backing up and
  removing the persistent SD-OS autoboot carrier (`/vendor/n3sd*` plus the
  `/cache/upgrade_test` saved-command trigger; two stock reboots confirmed no
  re-arm), the hardened `n3_selinux.py` completed
  `status`/`enable`/`disable`/`restore` as `dji_services` on stock N3
  `0900`/29024 Enforcing. `dmslice` mapped/removed a 4 MiB inactive-vendor-slot
  slice and refused mounted devices; the absent-dmslice `restore` path was found
  broken live and fixed to temporarily install/remove the host helper from
  `--build`, run every cleanup step in `finally` without masking slice errors,
  and clean the staged image even when the host helper is missing (verified on
  clean state and simulated partial cleanup). `vendor_push.rce_cmd()` now
  encodes the command and rejects client strings over 254 bytes including
  `foo;`, and its push script was shortened to 200 bytes (204 with prefix; was
  283/287 wrapping the length byte). A resident GPL v2 no-op module loaded/unloaded cleanly
  from the `system_file`-labelled ext4 carrier under Enforcing, while tmpfs and
  `/data/local/odji` copies were denied `module_load` (`permissive=0`); final
  state was Enforcing, `/vendor` `ro`, slice zeroed, dmslice absent, TCP 4444
  closed, with taint `4097` until reboot. Earlier partial SD-OS permissive smoke
  (tmpfs no-op, hardened one-shot, SD partition dmslice) remains in §6.1.
  Spare-microSD dedicated partition, `panic` carrier, vold/USB `attach_pc` and G3
  tests remain pending. See
  [n3_selinux hardening](findings/root-and-security/n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22).
- **Phase 3 N3 runtime-permissive live surface/injection audit.** On stock N3
  `0900`/29024 (2026-12-22), measured full capabilities (`0000003fffffffff`), no
  seccomp/NoNewPrivs and shared namespaces for `su`, `dji_services`, `dji_glasses`,
  `dji_sys`, `dji_media_server` and `dji_blackbox`; Enforcing vs Permissive
  `dmesg`/`/proc/iomem`/`/proc/kallsyms`/`/proc/modules`/pstore/debugfs/sysctl
  access (`kallsyms` remained 0 bytes, `/dev/mem` `EPERM`, `/dev/fmem` `EINVAL`);
  live driver registration (`cdc_acm`/`cdc_ether`/`rndis_host`/`uvcvideo`,
  `/dev/uinput`, `/sys/class/pwm/pwmchip0`); `su` `kexec -c -l/-u` load/unload;
  a backed-up 512-byte `su` block write to `panic` and byte-exact restore;
  read-only `ptrace` attach/peek/detach of `dji_glasses`; and real
  `LD_PRELOAD` `resource-redirect` (`RTLD_NEXT`) from `/data/local/tmp/odji` and
  tmpfs as `dji_services`. `mount --bind` returned `EINVAL` even under
  Permissive (`DISPROVEN` on this kernel/context); BackgroundRecord live start,
  UI preload relaunch, passive kprobe module and G3 remain pending. See
  [N3 runtime-permissive live audit](findings/root-and-security/n3-runtime-permissive-live-audit.md)
  and [22 December log](findings/log/2026-12-22.md).
- **Sparrow2 DSP documentation.** The [CEVA-X reference](findings/dsp/README.md)
  separates the N3 image checks, G3 and G2 comparisons and external SDK results.
- **Analog field timing and recovery.** AP8 shared memory publishes once
  per accepted field. The viewer records field IDs and repush results.
  Separate counters track decoded, interpolated, held and blanked rows.
  The [N3 bench](findings/sdr/n3-bench.md) includes opt-in NEON and
  parallel replay, PAL/NTSC gap tests and synthetic antenna comparisons.
  Older device replay missed deadlines despite a 59.943 fields/s average.
  The G3 transport experiments are documented separately.
- **Retune fence for sticky analog video.** A channel change (`set-mode analog`
  frequency, `center` fine-tune) while a video frame is retained no longer
  flashes the spectrum/meters canvas: the last picture stays on screen with a
  `RETUNING` HUD (target frequency + elapsed time, repainted every 250 ms)
  until the new channel locks, then video resumes on the first new field.  If
  the new channel does not lock within the fence timeout, the fence expires,
  sticky video drops and one meters repaint clears the frozen frame.  Search,
  digital switch and route/standard/bandwidth/window changes still reset to the
  meters canvas.  The timeout is `set-fence <ms>` in `analog.cmd` (default
  `4000`, clamp `60000`, `0` restores the previous flash-to-meters behaviour);
  live state is published as `fence=` / `fence_ms=` in `analog.status`.  The
  decision helpers (`odji_fence_arm/_step/_hud_due`) are pure and live in
  `video_state.h`; `test_video_state.c` covers arm/resolve/expire and HUD
  pacing (`video_state host test: ALL PASS`).  The daemon cross-compiles clean
  (`-Wall -Wextra`, aarch64 E3T target).

- **Analog `host16` no-skip intake: field phase now carries across capture gaps.**
  The daemon estimates the inter-window gap from the wall-clock interval between
  two consecutive captures minus the previous window's own length, passes it via
  `fm_cvbs_set_gap()` and feeds `fm_cvbs_push_i16()` on a monotonic sequence,
  instead of resetting the line state with `fm_cvbs_reset_line()` before every
  window. `fm_cvbs_gap()` advances `cur_line`/`field_parity` by the true elapsed
  time, so lines decoded after the gap land on their real rows instead of being
  placed backwards from the next V-sync; before lock, after a
  tune/antenna/standard/route change, or on a non-positive estimate it falls back
  to the reset path by itself. Live-verified on Goggles 3 (fw `01.00.1600`,
  NTSC VTX `5658 MHz`): the operator judged the picture clearly better than the
  reset-per-window baseline (less rolling, fewer re-lock artifacts); the
  field-completion rate stays gated by the windowed feed (~4.5 fields/s at
  ~11.5 windows/s), so the gain is row placement, not rate. Details:
  [`findings/sdr/analog-intake-chroma-snr.md`](findings/sdr/analog-intake-chroma-snr.md)
  §17.1.

- **`tools/duml`: discovery no longer assumes `lsusb` or a fixed product id.**
  `exp_blackbox_rce.py` gated every run on `lsusb -d 2ca3:0020`, which does not
  exist on Windows, so the tool reported "no DJI DUML device on USB bus" on a
  device the browser could see. Discovery now enumerates through pyusb (the
  same path that later opens the pipe) and prints every DJI device it can see
  when nothing matches, with the WinUSB/Zadig hint. `UsbTransport.find()` also
  selects on the MI4 interface (`0x04`/`0x85`) instead of `idProduct 0x0020`,
  because the goggles change PID with the USB mode — the G2 was observed as
  `2ca3:0021` in video mode. A failed `find()` is now a one-line error instead
  of a traceback. Tests: `tests/test_probe_usb.py` (5 cases, injected fake
  `usb.core`, no hardware).

- **Goggles 2 (`ZV900` / Pigeon) fullscreen `GRAP0` display fix + RTA7 `sh=8` / `--7m68` / `--lock-all-tables`.**
  Added mutex-serialized `odji_display_hook_repush_with_pre` and
  `odji_display_hook_set_hold_ui` in `display_hook.c` plus opt-in `g2-fullscreen`
  3x `pre_push` scaling in `sdr_view.c` (eliminates alternating stock-UI flash on
  Goggles 2; verified live with `setsid` launch). Upgraded `pigeon_rta7_hook.c`
  with shift tier `8`, `mb[11]=pk`/`mb[12]=zw` diagnostics, and `CMD_STREAM_7M68`
  (`--7m68` in `pigeon_sdr_daemon.c`/`pigeon_iq_tx.c`), and added opt-in
  `--lock-all-tables` (`0x0E8DDC..0x0E8DF4` 5.8 GHz search table) to
  `tools/pigeon/pigeon_patch_analog.py` and `sdr/g2_analog_start.sh`.

- **Goggles 2 (`ZV900` / Pigeon) internal 5.8 GHz analog RX + Route C `VIDEO0` pipeline.**
  Added [`tools/pigeon/`](tools/pigeon/README.md) (`pigeon_unpack.py`,
  `pigeon_repack.py`, `pigeon_patch_analog.py`), Pigeon volatile bringup &
  streaming stack (`sdr/pigeon_bringup.py`, `sdr/pigeon_adb.c`,
  `sdr/pigeon_rta7_hook.c` with 4-tier `ubfx` auto-shift + `DACR`/`VBAR`-safe
  `CMD_SET_NF`, `sdr/pigeon_iq_tx.c` 16 KiB `clz`-LUT `FM_S8` + 92 KB batching,
  `sdr/pigeon_sdr_daemon.c` 16-URB async `bulk10` + `analog.status`/`analog.cmd`,
  `sdr/g2_analog_start.sh`, plus `pigeon_dmi_cmd.c`/`pigeon_peek.c`/`pigeon_ddr_scan.c`),
  and Route C direct `VIDEO0` renderer [`mods/mods/g2-video0/`](mods/mods/g2-video0/README.md)
  (with `odji_display_hook_get_handle`/`odji_display_hook_push_direct` in
  `display_hook.c`). Live-verified on `e3t_zv900` (`10.00.81.84`) with R5 VTX,
  `VIDEO0` (`plane_id=4`), and full stock `--restore`. See
  [`docs/guides/g2-analog.md`](docs/guides/g2-analog.md) and
  [`findings/sdr/pigeon-zv900-architecture.md`](findings/sdr/pigeon-zv900-architecture.md).

[Earlier unreleased changes](archive/changelog/2026-12.md)

## v0.1.0 (2026-12-06)

- **Sparrow2 radio die opened on retail N3 (`fw 01.00.0900`):**
  - `gpio0` reset → BootROM `2ca3:0040` → `usbfs`-only `die_probe` `brload` → LK `18d1:d00d` (`eagle-fpga`) and `/dev/ttyS1` interactive console.
  - All 6 Sparrow2 firmware images (`lk`, `scp`, `dsp`, `l1c`, `cp`, `ap`) decrypted live to plaintext (`1.77 MB`).
  - Volatile AP hook (`usb0bulk10`, up to `27.37 MB/s`), `15.36/30.72/61.44 MSPS` 2×2 MIMO `RXDFE2/3` I/Q capture, and Band 4 expansion (`5470.5–5969.5 MHz`).
  - `s2_sdr_daemon` 47-channel 5.8 GHz scanner, `<100 ms` `DIGITAL <-> ANALOG` switch, and `mod_sdr_view.so` / `mod_analog_menu.so` v0.3.0 UI bridge.
- **Root & safe-restore tooling:**
  - N3 `fw 0900` `dji_blackbox` `19/31` RCE client, `sys_perf` hook armer, and G3 `fw 1400` session ADB enabler.
  - 9-gate `safe_restore.py` and `rescue_die.py`.
- **MIT `odji-mods` framework:**
  - `libodji_loader.so` (`flock` crash guard, render health) + `analog-menu`, `sdr-view`, `display-hook`, `menu-inject`, `input-guard`.
