# Changelog

## Unreleased (Live Analog VTX Decode, Goggles 3 SDR Parity & Public Cleanup)

- **Goggles 2 (`ZV900`) Pigeon SDR die mapped and its firmware decrypted offline.**
  The ZV900 radio is not Sparrow2: it enumerates as `2ca3:5002` **`pigeon`**
  (USB 3.0, 2 RNDIS + 9 vendor bulk interfaces), and the host boots it through
  `gpio0` → BootROM `2ca3:0040` → `brload bootarea.img` → LK `18d1:d00d` →
  seven fastboot partitions. `normal.img` / `cp.img` / `info.img` are `IM*H` v2
  `PRAK`/`TBIE`; the public o-gs **`TBIE-2020-02`** key unwraps the content key,
  and the single continuous AES-CTR v2 stream (32 B chunk padding) decrypts
  `TZOS + KERN + LRFS + LDTB` (Pigeon Linux 4.9.130-rt125 ARMv7, 512 MB,
  Android-6 initramfs) and `RTOS + M0IM + X164/X450/X451 + SHRI/PHYS/RFNV`
  (the SDR cores). `plain_cksum` verifies 3/3 images. New read-only tool
  [`tools/pigeon/pigeon_unpack.py`](tools/pigeon/pigeon_unpack.py) (keyless
  `list`, keyed `extract`, `--extract-cpio`, synthetic `selftest`) and the full
  map in [`findings/sdr/pigeon-zv900-architecture.md`](findings/sdr/pigeon-zv900-architecture.md).
  The live owning surface is `dji_hdvt_gnd`'s `SDR_AP_CMD_SDR_DEBUG_READ/WRITE`
  (processor source, data type, address, value) plus scan/select/role/analog
  commands; ADB is off because `setup_usb.sh` sees `mp_state=production` and no
  `secure_debug=0`. The Pigeon UART shell is on its own `ttyS0`; the host
  `ttyS1` is the Pigeon `ttyS1` log link.

- **Pigeon LK bringup is live, and the public `sys_perf` hook is dead on ZV900.**
  With the host agent stopped, `gpio0` `0 → 1 s → 1` puts the die in BootROM
  `2ca3:0040`; the raw-usbfs `sdr/die-usb/die_probe brload
  /vendor/modem_firmware/pigeon/bootarea.img` completes the `enuflag`/`D`/`J`/`I`
  handshake (`brload OK`), and LK `18d1:d00d` enumerates with
  `fbgetvar` = `version:0.5`, `serialno:0x123456`, `kernel:lk`,
  `product:eagle-fpga`; `oem` commands are `FAILunknown command` (same as
  Sparrow2). The UART console did not answer on host
  `ttyS1`/`ttyS0`/`ttyS2`/`ttyS4`. Recovery is the running agent's `gpio0`
  re-run: `brload` + fastboot returns the die to `2ca3:5002` in ~10 s (verified
  twice). The public N3/G3 `sys_perf` filename hook was armed in all five
  `/blackbox/system/sys_perf/{0..4}` dirs, four hooks per dir, with a 10 MiB
  trigger and a reboot — **no marker and no probe output**; it does not fire on
  `10.00.81.84`. The new
  [`findings/sdr/pigeon-sdr-command-map.md`](findings/sdr/pigeon-sdr-command-map.md)
  structures the SDR surface: the `0xFEEDFACE` hdvt AP→CP frame, all 27
  `SDR_AP_CMD_*` set/id values (debug read `3/0x06`, write `3/0x07`), the
  `hdvt_sdr_debug_read/write` payloads, the DUSS route tables, the Pigeon
  `dji_amt` `popen(cmdstr)` surface at `vt_gnd/2`, and the shared status block.

- **Pigeon AMT is an arbitrary root exec, but gated; the N3 `0x54/0x30` sink is
  absent on ZV900.** The Pigeon `dji_amt` `task_start` payload carries an
  arbitrary `cmdstr` at `+0x222`; it is copied and run by `popen` as root
  (`0x2d76`), with no command-string whitelist. Preconditions are **ENG/factory
  state or `androidboot.secure_debug=1`**, a one-time auth blob, a non-zero
  timeout and in-bounds lengths; file transfers additionally need CRC32. The
  host `dji_amt` does not forward an arbitrary `cmdstr` — its only sends are
  auth/unrd/onetime responses and the factory notify (`msg_id 0x00061a80`,
  dst `vt_gnd/2`); the Pigeon AMT service is addressed independently. The N3
  `(0x54,0x30)` md-upgrade sink is **not compiled into ZV900**:
  `host_dji_sys` has no `md_upgrade` strings or `(0x54,0x30)` registration, and
  `sys_platform_zv900_post_init` registers only `(3,0x43)` FC-OSD. See
  [`findings/sdr/pigeon-sdr-command-map.md`](findings/sdr/pigeon-sdr-command-map.md) §6.3.

- **Pigeon LK is fully readable offline; `dji_blackbox 19/31` is not exploitable
  on ZV900.** `bootarea.img` is a 0x400 head blob + an `IM*H` v2 PRAK/TBIE
  container; the public `TBIE-2020-02` key unwraps it and `PRAK-2020-01`
  verifies the RSA-2048 signature, with no efuse/inner layer. Chunks: `BLLK`
  (`0x600`, `0x259dc`, `0xFAB80000`), `BLFA` (`0x25fe0`, `0x80`, `0xFABAE000`),
  `PL*I` (`0x2c000`), `boardinfo`/`BDIF` (`0x2d000`/`0x2d0c0`). LK verbs:
  `flash:`, `erase:`, `boot` (stub), `continue`, `reboot`,
  `reboot-bootloader`, `download:`, `getvar:`; no `oem`/`stage`/`get_staged`.
  Partition gate: `boot_verify_init` (`0xFAB87C38`) mode 0 = checksum-only when
  `se_lcs_get` fails; `flash:modem-pub_key` initialises the verifier and loads
  the 0x400-byte pubkey. Separately, `dji_blackbox` `19/31`
  (`bb_event_cb_log_export_ext` @ `0x1e5a0`) exists, but the N3
  `busybox df | grep %s` template is absent and the client input is one byte;
  the N3 0900 RCE is not reproducible. The residual second-order
  filename→shell in `log_expo_generate_todo_list` (`/blackbox/info/*.json`
  paths → `busybox tar -cf - %s | pv | pigz` via `sh -c`) is real but **gated
  off on the AP**: the AP `dji.json` has no `log_export` (0 hits; `tools` is
  only `log_alignment`), so `bb_log_export_init` never runs and `0x00/0xEB`
  returns `0xFF`. The **Pigeon `dji.json` has 9 `log_export` entries**, so the
  sink is latent on the die. See
  [`findings/sdr/pigeon-zv900-architecture.md`](findings/sdr/pigeon-zv900-architecture.md) §2c/§7.F.
  The offline reader now auto-detects the 0x400 `bootarea.img` wrapper
  (`tools/pigeon/pigeon_unpack.py list/extract bootarea.img`) and a synthetic
  wrapper test is in `tools/pigeon/test_pigeon_unpack.py`.

- **All public ZV900 firmware packages downloaded and SHA-256 verified.** The
  DDD web catalog exposes 11 Goggles 2 packages, `01.01.0000`–`01.13.0000`
  (2.3 GiB total). All were fetched and verified; the manifest is
  [`findings/firmware/zv900-firmware-matrix.md`](findings/firmware/zv900-firmware-matrix.md).
  The binaries stay off-repo. No DJI Assistant/update was run against the
  loaner unit.

- **ZV900 downgrade is not package-blocked, but the RPMB gate is unproven.**
  All 11 packages carry `antirollback="0"`/`enforce="0"` and the main `IM*H`
  `anti_version=0`. The host `dji_update_engine` (1.88 MB) contains the same
  `verify_package` + RPMB counter/MAC stack as N3/G3, and `unrd`/`boot_control`
  show a healthy A/B state (active slot 2, both bootable/successful). The RPMB
  anti-rollback TEE is the decider; do not attempt a downgrade on the loaner.
  See [`findings/firmware/zv900-firmware-matrix.md`](findings/firmware/zv900-firmware-matrix.md).

- **Divide-free, scale-invariant int8 phase LUT for the Pigeon AP0 discriminator.**
  `fast_atan2_s8` was bound by `__aeabi_uidiv` (~195 ns/sample on a 60 ms
  burst). New `sdr/fm_atan2_lut.c`/`.h` normalises both inputs by the exponent
  of the larger one (`clz` + one shift), so the table is scale-invariant — a
  plain `(y >> k, x >> k)` grid collapses to the origin at low amplitude and
  measured up to 30 LSB error. Table: 127×127 int8 (16,129 B, L1), built once at
  startup from a degree-11 `atan` (no libm). ARMv7 inner path: `clz` + two
  shifts + `mul` + `ldrsb`, no libcalls (~20 cycles/sample). Host test
  `sdr/test_fm_atan2_lut.c`: ≤2 LSB vs libm, mean 0.3–0.5 LSB across 8–120
  amplitude, better than the divide-based `fm_s8_ap.h` (mean 0.9 LSB). Wired
  into `.github/workflows/test.yml` and `sdr/build.sh`.

- **The G2 OLED path is mapped from the unit's own files.** The display set
  (`dji_glasses`, `libew_gls.so`, `libwlm.so`, `libduml_hal.so`,
  `libdisp_eng.so`, `zv90x_gui_disp.json`, the four `*_lvpipe`/`lcdcwb` OMX
  pipes, `recorder_cfg.json`) was pulled read-only with
  [`tools/g2/pull_display.sh`](tools/g2/pull_display.sh) and analyzed offline.
  The UI is 1920×1080 `ARGB8_I32` on **GRAP0** (`lcdc`, DSI2DSI, blend order 2);
  the local liveview sink is `OMX.dji.iv_renderer.yuv.liveview` and the mdc
  channels are `zv900_liveview_lcdc_chn` / `zv900_liveview_pigeon_chn`
  (`local_mdc`, `ChlId 1`; `framerate 3932160` = 60.0 fps Q16.16). The HAL wraps
  `/dev/dji_display`: `device_open` → `display_open(inst, vop)` →
  `display_aquire_plane(inst, type 6, &plane)` → `display_push_frame(inst,
  plane 0..8, frame)`; the per-frame caller is `EwAddons::DisplayEngine` in
  `libdisp_eng.so`. Three render routes (UI-plane overlay, mdc liveview
  injection, direct plane push) are in
  [`findings/mods-and-ui/g2-display-and-liveview.md`](findings/mods-and-ui/g2-display-and-liveview.md).
  The follow-up pull (`libduml_fb.so`, `libduml_media.so`,
  `libewplatform_unity.so`) closed route C: plane ids 0–3 `OSD0`–`OSD3`,
  **4 `VIDEO0`**, 5 `GRAP0`, 6 `GRAP1`, 7 `WRB`, 8 `NBLD`; format ids
  `ARGB8_I32` = 20014, NV12 = 2; `duss_frame_buffer` layout (`+0x20` mem,
  `+0x28` fmt, `+0x38/0x3c` w/h, `+0x40..+0x6c` planes, `+0x80` count);
  `fb_mem_init/alloc/map/paddr/free` + `fb_generate_frame_info`; ioctls
  `0xc4204460` (acquire) / `0xc4204462` (push), `_IOWR('D', 0x60/0x62, 0x420)`;
  `display_aquire_plane(inst, type, &id)` type 6 = explicit id.
  `libduml_media.so` is the record pipeline; the mdc liveview is the media data
  centre stack (`libOmxMdcSource.so` = `OMX.dji.video_reader.mdc`,
  `libOmxMdcSenderSink.so` = `iv_renderer.*.mdc_sender`, `libmdcclient/server/
  buffer.so`), with the writer sequence `mdc_service_get_channel` →
  `mdc_service_create_sender` → `mdc_sender_configure_channel` →
  `mdc_buffer_create_from_dussfb` → `mdc_sender_send` (no serialized header; a
  `duss_frame_buffer` handle + optional 0xa388 B liveview metadata). N3/G3
  copies and decompilations are local; the G2 build still needs a pull.
  Family cross-check: plane ids (`VIDEO0` = 4), `duss_frame_buffer` offsets
  (`+0x20`/`+0x28`), ioctl numbers (`0xc4204460`/`0xc4204462`) and the `0x420`
  request payload (`[0]`=vop, `[0x10]`=plane) are identical on G2/N3/G3; the
  **pixel-format ids are not** (`ARGB8_I32` 20014 on G2 vs 20015 on N3/G3,
  tiled 30021 vs 30023; NV12 = 2 everywhere). G2's HAL is a subset (988 vs
  1224/1227 exports), so N3/G3 mods must not assume the newer calls exist.

- **The ZV900 AP module is `PRAK`/`UFIE`, and no public key opens it.** The
  package is a plain tar (`zv900.cfg.sig` + `2803` CPLD + `2805` `ZV900_E3T`);
  the `2805` module is `IM*H` v2 with `enc=UFIE` (`01.05`: 221,856,288 B,
  header `0xE0`, sig `0x180`). All six public UFIE keys fail the decrypted-chunk
  checksum, and `01.13` is `UFIE` too. So the AP rootfs (`dji_glasses`,
  `libew_gls.so`, `libdji_display.so`, `libwlm*`, `app_liveview_pipe.json`)
  cannot be extracted offline — it must be read from the unit. New guarded
  read-only puller [`tools/g2/pull_display.sh`](tools/g2/pull_display.sh) with a
  `manifest.tsv` (size + SHA-256), `--dry-run`, and a hard guard that refuses to
  run while the Pigeon die is under manual control
  (`dji.sdrs_agent_service=0`, BootROM `2ca3:0040` or LK `18d1:d00d` present).
  See [`findings/firmware/zv900-firmware-matrix.md`](findings/firmware/zv900-firmware-matrix.md).

- **Pigeon is rooted live on the current build, and no host downgrade is needed.**
  The radio die boots a repacked `normal.img` straight into DDR: `gpio0` →
  BootROM `2ca3:0040` → `die_probe brload bootarea.img` → LK `18d1:d00d`, then
  `/system/bin/fastboot` loads the six RAM-backed `modem-*` partitions while
  **omitting `modem-pub_key`**, which leaves LK in verify mode 0 (flags `0x214`,
  checksum-only, no RSA check). No OTP/efuse/RPMB is touched; the LK stages
  the images and the stock agent re-flashes every `modem-*` partition from
  `/vendor` at each boot, so `--restore` or a power cycle returns stock. Live: `uid=0(root)`,
  `context=u:r:adbd:s0`, `Linux 4.9.130-rt125-gcc9451ceb armv7l` on
  `10.00.81.84`. New offline/volatile tools:
  [`tools/pigeon/pigeon_repack.py`](tools/pigeon/pigeon_repack.py) (lossless
  in-stream `newc` cpio patch; 7/7 tests in the `tools/pigeon` suite), [`sdr/pigeon_bringup.py`](sdr/pigeon_bringup.py)
  (volatile partition order with `modem-pub_key`/`efuse`/`bootloader`/`flyctrl`/
  `m7fw`/`cmpu_kdr` denied) and [`sdr/pigeon_adb.c`](sdr/pigeon_adb.c)
  (freestanding ARM64 raw-usbfs ADB client, Pigeon `ff/42/01` ep `0x06/0x87`).
  The `01.05.0000` downgrade is therefore unnecessary for SDR work and remains
  unproven against RPMB; do not flash the loaner.

- **Full offline Ghidra pass over ZV900: 147 programs, 139,550 functions.**
  All 9 host E3T binaries, all 132 unique Pigeon rootfs ELFs and the 6 ARM raw
  images (`TZOS` `0x1F600000`, `vmlinux` `0xC0008000`, `RTOS` `0x10020000`,
  `M0IM` `0x0FFFC000`, `BLLK` `0xFAB80000`, `BLFA` `0xFABAE000`) were imported
  with Ghidra 12.2/JDK 21. The summaries independently confirm
  `hdvt_sdr_debug_read/write`, `hdvt_send_cmd_to_cp`, `sys_run_cmd`/
  `popen_run_cmd`, `duss_event_register_dynamic_command`,
  `amt_alloc_and_run_task_thread`, `log_expo_generate_todo_list` and
  `boot_verify_init`. The custom DSP images (`X164`, `X450`, `X451`) have no
  Ghidra processor and stay a data-only target. Reusable script in
  [`tools/ghidra/ExportSummary.java`](tools/ghidra/ExportSummary.java); coverage
  in [`findings/firmware/zv900-ghidra-pass.md`](findings/firmware/zv900-ghidra-pass.md).

- **The quiet window is confirmed on the N3: 0 changed bytes at `0x73340000`.**
  With the `za530_lite` AP hook loaded, `quiet_window_probe.py` sampled 30 times at
  100 ms: the 512 KiB window and the old-ring negative control never changed, while
  stock's `HARQRAM0` changed **9,918,554 bytes across 29 pairs**. The ring move and the
  future D-cache window are safe. The positive control also shows the default 16 ms
  `CMD_IQ_CAPTURE` path, still in `HARQRAM0`, is exposed to those writes — the next
  thing to measure. See [`findings/sdr/m7-dcache.md`](findings/sdr/m7-dcache.md) §2.3.

- **Recovery kit live-verified on N3 (`safe_restore.py` v2.0).** The shipped tool
  could not actually run against the unit: toybox `dd` rejects `bs=4M` and has
  `conv=` disabled, `adb exec-in` does not exist, and `adb exec-out` merges
  stderr into stdout. v2.0 uses numeric `bs=1048576`, double-read confirmation,
  streaming hashes (no multi-GiB RAM), `2>/dev/null` on reads, stdin writes via
  `adb shell dd ... && sync` (no `/data` staging), `force_ro` handling for
  `boot0`/`boot1`, a 180 s stall watchdog, and `--all` / `--complete` /
  `--snapshot-live` / `rehearse`. A full 26-target kit (24 GPT partitions +
  `boot0`/`boot1`, 7.3 GiB) was taken and `verify --complete --live` matched
  22/22 non-snapshot partitions; the live write path was proven with `rehearse`
  on `panic` and an inactive-slot `vendor` restore. The kit also exposed a real
  drift: `dji_sdrs_agent` remounts `/vendor` rw at boot to switch the Sparrow2
  multi-type firmware and copy NVRAM into `/cali`; a write-quiescence guard now
  waits for the block counters to settle before a snapshot. Under enforcing
  SELinux `su:s0` cannot open block devices, so restores use the
  `dji_services` `19/31` RCE (`--auto` / `--via-services`) with unique chunked
  staging and a completion marker; verified on inactive `vendor` (144 MiB) and
  `system` (624 MiB). See
  [`tools/safe-restore/README.md`](tools/safe-restore/README.md) and
  [`findings/root-and-security/rescue-matrix.md`](findings/root-and-security/rescue-matrix.md).

- **clip-poll measured on the N3: 62 % → 20 % of one core.** With ten clips and the
  mod preloaded from `/vendor`, `dji_media_server` falls from 1,491 ticks/24 s
  (`mode=0`, query passing through) to 513 ticks/26 s (`mode=1`, answer cached).
  That is ~42 percentage points of one core (~10.5 % of all four), and
  `clip-poll.state` shows one real query per ~8 s (the 10 s age cap) with ~1 hit/s.
  The A/B ran in the `dji_services` domain via the stock `sys_perf` hook, because
  the adb `su` domain cannot read `/proc`; the method notes are in
  [`findings/firmware/analog-cpu-re.md`](findings/firmware/analog-cpu-re.md) §7/§8.1.

- **Pigeon: the `0x0904` DUSS route does not exist on N3 0900.**
  `duss_shell msg_send host_id=0x904 cmd_set=0x0 cmd_id=0xb data=0002` from
  `dji_services` returns `-1007 Fail for no enough resource`, and no service's
  `mb_route_table` in `dji.json` has `vt_air:4` (`94`/`904`): `camera_service` has
  `92`/`96`, `system_service` and `gls_sdr` have `90/91/95/97`. The shutdown frame
  cannot be delivered through a compiled route; the WLM `0x51/0x1D` frame remains
  the candidate. Method and log in
  [`findings/sdr/radio-control-and-telemetry.md`](findings/sdr/radio-control-and-telemetry.md) §5.9.

- **Pigeon shutdown: the `0x0049xx` word decoded, and the stock path corrected.**
  [`findings/sdr/radio-control-and-telemetry.md`](findings/sdr/radio-control-and-telemetry.md)
  §5.5–§5.8 now answer the last two open questions from the agent's own code.
  The "class word" is not one field: the 32-bit constant at message `+0x06` is
  `dst_host` (`0x0900` profile, `0x0904` reboot, `0x0907` route switch) plus
  `attrib = 0x0040`, proven by the `mov w8,#0xb` / `mov w9,#0x904` /
  `movk w9,#0x40,lsl#16` / `stur w9,[x8,#0xff]` sequence in
  `sa_relay_shutdown_pigeon` (`0x2d1ac`)
  and by `duss_event_send_sync_v2`'s own `to machine/host` log format. Host type
  9 is `vt_air` in `libduml_frwk`'s 32-entry name table (`duss_parse_host_id`),
  so `0x0904` is `vt_air:4`; `dji_sys`'s `sys_platform_e1e_wm260_reset`
  (`0xe19c0`) sends the identical `0x00/0x0B` frame to peer `0x0904` after
  printing "Send power off cmd to sdrs_agent for rebooting p1". The relay handle
  is the agent's DUSS event client (`sa_info+0x20`, route table
  `sdrs_agent_service/sdrs_agent`, host `0x0e04`), not a CDC/ttyACM channel.
  **Correction:** the relay path never runs on stock — `sa_relay_init` is gated
  on `-r` and on a `relay` config object that `dji.json` does not have, the boot
  kmsg shows the non-relay branch (`brload`), and no blackbox log line mentions
  "relay". What does run is WLM's `0x51/0x1D` (54 B, power level at data[4]) to
  `0x0e04`; with no `reboot_host` configured, level 2 only holds reset and cuts
  GPIO 96/99. Also documented: the exact `duss_shell` grammar
  (`duss_shell msg_send host_id=0x904 cmd_set=0x0 cmd_id=0xb data=0002`), that
  the shell is itself a `0x00/0x89` command, and the two-step test that
  separates "route resolves" from "RF actually drops".
- **The device-side USB cap is one 2 KiB class element per DMA (`CMD_USB_POOL`).**
  Host depth is solved (PR #49/#50) and saturates at ~30–32 MB/s. That ceiling is
  the stock CherryUSB `f_bulk` pool: in the live N3 `01.00.0900` image
  `usbd_bulk_init` stores `(0x800, 5)` twice at `0xa458..0xa462` and
  `usbd_bulk_write` (`0xab80`) loops `n = min(elem->cap, remaining); memcpy;
  queue`, so a 64 KiB `DEV_WRITE` is **32 submissions on EP `0x8b`**, each with
  its own completion, ZLP and task wakeup. 2048 B / 32.6 MB/s = **62.8 µs per
  element**, against the third-party `47 µs + 9.2 ns/B` fit's 65.8 µs (31.1
  MB/s) for the same stock pool — the same mechanism on two units. That also
  excludes our own chunking (the matrix is flat 8→64 KiB at depth ≥ 8), the
  512-byte max packet (4 packets ≈ 5 µs of a 63 µs element) and the host
  handshake (depth 8→32 does not move). `sdr/s2_ap_hook.c` gains
  `CMD_USB_POOL` (id 19): a **read-only report** of the class, both `(size,
  count)` configs, the ring mask and all five `{elem, buf, cap}` triples in
  every build, plus a **widen/revert** action that exists only in an
  `ODJI_USB_POOL_WIDEN=1` build, needs a magic word, refuses unless the class
  still matches the stock shape, requires all five elements parked (idle), and
  range-checks every pointer before dereferencing it. Five 16 KiB replacement
  buffers live in `.bss` (184,512 B, inside the 256 KiB `HOOK_RAM`).
  `s2_usb3_ctl pool [report|widen [size]|revert]` drives it; `size` is
  512-aligned up to the built slot (16 KiB by default, so 8 and 16 KiB are both
  real experiments; 32 KiB needs a rebuild *and* a bigger `.bss`). The widen
  records the class/pool/array/element identity and `revert` revalidates it, so
  a torn-down class drops the record instead of writing stale pointers.
  Predicted 8/16 KiB → 67/83 MB/s (third-party fit, not measured). Addresses, mechanism, bench plan and the
  falsification table are in [`findings/sdr/usbdev-bulk-pool.md`](findings/sdr/usbdev-bulk-pool.md);
  no hardware run yet.
- **`mod_clip_poll`: the analog CPU spent on O4's background-clip question, removed
  (N3 fw 0900).** While O4's background recorder is idle, `RecordManager::bgRecTask`
  in `dji_glasses` asks the media service for the last background clip every second.
  The service caches nothing: `MediaBackgroundRecorderObj::getPlayBackUrl()` opens
  every `.mov` in `/mnt/media_rw/emulated` and runs `avformat_find_stream_info` on
  each to read its length, so the cost is one ffmpeg probe per clip per second. In
  analog that recorder never starts and the loop runs for the whole flight at UI
  priority. The new mod interposes `media_recorder_get_param` (exported by
  `libMediaRecorderClient.so`, called through `libapp_util.so`'s PLT) and answers
  only mask `0x10` / recorder id `1` from the first successful reply while
  `analog.conf` says `mode=1`; every other query — including DJI's own frame-rate and
  record-state calls — forwards through `dlsym(RTLD_NEXT, ...)`. The kept answer is
  dropped after a 10 s pause in the asking, on another recorder handle, on a failed
  call, outside analog, and after 10 s of age (our addition: with only the pause rule,
  1 Hz polling refreshes the timer forever and a new O4 clip would never be seen).
  Only the 8-byte head and the 256-byte path at `+0x54` are written back. Opt-in,
  `LD_PRELOAD` (a dlopen-only copy is not in the PLT's lookup order); host test covers
  hit, pause, freshness, pass-through, handle change, failure, analog off and the
  `analog.conf` parser. Firmware evidence (addresses, mask literal, the ffmpeg call
  chain), the upstream G3 numbers (9.3 % → 2.7 % of four cores, **theirs, not ours**),
  the A/B measurement plan and the interaction with `setprop dji.media_server 0` are
  in [`findings/firmware/analog-cpu-re.md`](findings/firmware/analog-cpu-re.md) §5/§7/§8.1.

- **Depth-N host USB reads (`sdr/usb_bulk.c`).** The host used one blocking
  `USBDEVFS_BULK` per 64 KiB (25.5 MB/s, 2.45 ms per transfer). A new freestanding
  ordered pipeline posts K bulk-IN URBs of S bytes (`bench-async`, default
  8 KiB × 8; up to 64 KiB × 128), reaps with the non-blocking form of
  `USBDEVFS_REAPURB`, refills before consuming, and reassembles strictly by
  submission sequence. A short URB is topped up, a failed URB stops at the gap,
  and a refused submit falls back to synchronous reads. 98 host checks cover
  FIFO/LIFO/random completions, shorts, failure, refill and fallback. The old
  `streamraw ... async` path wrote completions in reap order; it now uses the
  same ordered pipeline. `bash sdr/build.sh` and CI run the new test. The
  chunk × depth matrix and the pool-dependent 31/67/94 MB/s prediction are in
  [`findings/sdr/urb-pool.md`](findings/sdr/urb-pool.md); no hardware run yet.
- **Ring moved out of stock's I/Q pool; M7 D-cache window ported, default off, with a runnable quiet-window probe.** Our streaming ring sat at `0x731d8000`, 1.875 MiB, which runs through stock's `SHARERAM`, all of `HARQRAM0` and the bottom of `HARQRAM1`; L1C keeps two live 4 × 122,880 B I/Q blocks in `HARQRAM0`, so stock's own DMA could overwrite the middle of every capture. `sdr/s2_ap_hook.c` now derives one base and one ring length for every streaming consumer from a placement block (`ODJI_RING_QUIET`, **default on**; `-DODJI_RING_QUIET=0` restores the old base and lengths, and with it the N3 image is byte-identical to `841563d`, `dd55b18…`). The only quiet 512 KiB is `0x73340000..0x733bffff`: one RXDFE subframe is 122,880 B (15,360 sample pairs × 8 B), `bw=4` two lanes delivers 122,880 B/ms, so 4 subframes = 491,520 B = **4.000 ms** (2.000 ms at `bw=5`), and 524,288 − 491,520 = 32,768 B is the packer's frame buffer — a 5th subframe (614,400 B) does not fit, which is why the ring stops at four. The earlier memo's "4 subframes = 2 ms at `bw=4`" applied the `bw=5` rate to `bw=4` and is corrected. The 16 ms `CMD_IQ_CAPTURE` snapshot (the default analog route) cannot move — no 1.9 MiB window is quiet — so it stays at `0x731d8000` and is the remaining exposure. On G3 `ODJI_RING_QUIET` is forced to 0: every G3 M7 image is PRAK/TBIE-encrypted, so the window is unverified there and the G3 images are unchanged. [`findings/sdr/m7-dcache.md`](findings/sdr/m7-dcache.md) re-implements the Tinkerglass cache technique clean-room: `sdr/m7_cache.h` maps the same window as write-back cacheable Normal memory in MPU `R13`, invalidates before enabling `CCR.DC`, maintains by set/way (`CCISW`/`CCSIDR`), and cleans + disables + drops the region on exit. `run_iq_demod_s8` uses it only with `-DODJI_M7_DCACHE=1` **and** `a3` bit 25 (new `s2_usb3_ctl demods8 … --dcache`). Three interlocks refuse the switch instead of trusting it: the window must be one exactly-covered MPU region (a compile-time check ties ring + frame buffer to it), no other enabled region may be Normal-cacheable **and overlap** the window (`M7C_ERR_OVERLAP`), and no region anywhere may be cacheable (`M7C_ERR_STOCK_CACHEABLE`; `CCR.DC` is core-wide). `sdr/test_m7_cache.c` models an 8 KiB 4-way cache with a 16-region MPU: ten checks including the window's exact first and last byte (`0x73340000` / `0x733bffff`), the bytes either side, the ring arithmetic, and both interlocks; deliberate mutations each break it, and it is a model, not hardware evidence. New `sdr/quiet_window_probe.py` is the bench step that settles the assumption without the cache: it samples the window, stock's `HARQRAM0` as a positive control and the old ring bottom as a negative control through `CMD_READ_MEM`, and reports CONFIRMED / REFUTED / INCONCLUSIVE; its verdict logic is covered by a `--selftest` that `build.sh` and CI run. Expected gain 2.7–4× on `ap8` (`[inference]`); bench plan and corruption detectors in the memo.

- **Analog ecosystem survey and `gate_stats.py`.** [`findings/mods-and-ui/analog-ecosystem-and-borrowables.md`](findings/mods-and-ui/analog-ecosystem-and-borrowables.md) reads tinkerglass PR #84 (AGPL, ideas only), `tinkerglass-upstream`, AnalG3N (MIT fork) and the MacieGx fork docs, states the licence boundary, and ranks what to re-implement clean-room: a mod contract with cross-processor `build.images`, safety invariants + a recovery ladder, a single device contract, a compatibility matrix, a latency budget; and panel pacing, per-ms antenna pick, torn-line replacement, QUALITY/FAST modes, 10/20 MHz, H.264 recording and the USB transfer-size repoint. [`tools/gate_stats.py`](tools/gate_stats.py) turns a `gate-scan.txt` into period, strong-phase duty, chain lockstep and stall counts, with an offline `--selftest` (a synthetic `500 ms` cycle) now run in CI.

- **Clipping-aware antenna diversity (off by default).** A +30 dB overload that clips one RXDFE lane damages rows while the H-sync counter stays put, and normalising a clipped vector cannot recover its angle. `sdr/rx_diversity.c` adds an integer-only, freestanding, libgcc-free selector: per 256-sample block it counts samples at the rail (default 2040 for the 12-bit samples the dump engine delivers in int16), rejects a silent lane, requires a 4× clip advantage before moving, and uses two-block hysteresis. `set-diversity 0|1` / `--diversity 0|1` wires it into `host16`/`host16raw` with `mimo*`/`div*` only; `host8`/`ap8`/`raw` carry one lane and `combine*` keeps its sum. Disabled, the decode path is byte-identical. Host suites: `test_rx_diversity.c` (clean, one/both clipped, silent, threshold, hysteresis, odd counts, phase continuity) and `test_fm_cvbs --diversity`, which reruns the transient scenario through the real selector: at 2 ms the damaged rows go 31→0 NTSC and 31→0 PAL, PSNR back to the clean 25.08/24.83 dB, at the cost of ~1 block of residual clipping. The I/Q and overload are synthetic; the bench plan (rail verification, real lane delay/SNR, CPU) is in [`findings/sdr/clip-diversity.md`](findings/sdr/clip-diversity.md).
- **FM-CVBS decoder: capture-gap line placement, relative colour killer, interlace relock, VBI blanking, PAL colour, dropout repair.** A capture window starts mid-field, so lines decoded before its first V-sync have no known row; `fm_cvbs_reset_line()` stages them (352-line ring) and `place_staged()` addresses them backwards from that V-sync, discarding an overflow instead of guessing. The colour killer now compares burst power against the noise measured in the same burst window (`K · 4 · noise / n`) with hysteresis and a bounded chroma gain (`1.0–8.0`), and drops colour lock on H-sync loss. A V-sync that lands in the half-line band re-phases the next H-sync once, keeping 262.5-line interlace aligned; a vertical-interval half-line is drawn black. PAL rotates the swinging burst back to the unswung axis per line and un-inverts V. Short dropouts (≤ 4 rows) are rebuilt from their neighbours at field end; longer holes keep the previous field. Host suite grew to 16 tests (`ALL PASS`): `4 ms` gap `23.21 dB` vs `9.57 dB` unplaced, `35 %` chroma band `24.77 dB`, interlaced `25.02 dB`, PAL 625i `24.04 dB`, windowed+reset `24.93 dB` vs `25.01 dB` whole, dropout repair blend `170,85`/`85,170`. The standard can also be forced by hand: `set-standard 0/1/2` (`--std auto|ntsc|pal`) sets `force_std`, rebuilds the line geometry and chroma LO table immediately, and `auto` resumes detection at the next V-sync. Forced PAL decodes `23.86 dB`, forced NTSC `25.02 dB`; the analog-menu STANDARD row already sends the command. The daemon calls `fm_cvbs_reset_line()` once per capture window. See [`findings/sdr/analog-fm-cvbs-and-ui.md`](findings/sdr/analog-fm-cvbs-and-ui.md).
- **Receive-cycle measurement and capture-stall watchdog in the daemon — cycle reproduced live on G3.** `gate-scan [n]` samples the four RXDFE `+0x18` registers, the active chain's `+0x1c` and the `0x5002005c` DMA pointer once per capture window into `gate-scan.txt`. On our Goggles 3 (`e3t_zv902`, fw `01.00.1400`, build `32055`) the median cycle period is `511 ms` at `5785 MHz` and `519 ms` at `5866 MHz`, with `~0.33` strong-phase duty and all four chains in lockstep on `298/300` samples; no DMA stall in `32 s`. While capturing, the daemon reads the DMA pointer every ~`0.5 s`; three zero reads trigger one `RESTORE_DIGITAL` + re-tune, and an unrecovered stall publishes `stall=1` / `dma_ptr=0` in `analog.status` and writes `stall.flag`.
- **DVR/gallery screen-change hardening in the UI mods.** `mod_sdr_view` used to cache the 1920x1080 dmabuf set once and never re-scan while any surface was present; the DVR player and gallery map and unmap their own 1080p buffers, so the overlay could keep blitting through a pointer that had already been unmapped. It now re-scans `/proc/self/maps` every `2 s` and skips the tick where the set changed. `mod_display_hook` also refuses `odji_display_hook_repush()` when the last pushed buffer's page is no longer mapped (`mincore()`), instead of asking the display engine to re-present a freed frame. Host tests cover the surface-set comparison and the unmapped repush; a live DVR/gallery cycle on hardware is still pending.
- **Radio-side analog limits recorded as an external report.** [`findings/sdr/analog-receive-cycle.md`](findings/sdr/analog-receive-cycle.md) records a third-party `507 ms` receive cycle (dead/weak/strong third), the `0x5002005c` DMA-pointer capture stall, the `0x71216180` gain table and the dead-phase antenna behaviour. Single unit, fw `01.00.1600`, not reproduced here. [`findings/mods-and-ui/ecosystem-comparison.md`](findings/mods-and-ui/ecosystem-comparison.md) gains an analog-receiver fork table; no third-party code is included.
- **Application layer complete (heatmap, compass, motion, black box):** added `apps/ant-compass` (coarse AoA from two-chain phase, configurable baseline and `--invert`), `apps/rf-motion` (passive motion score from signal/H-sync/scan changes), `apps/blackbox-viewer` (host-side ring of raw I/Q snapshots) and shared `apps/odji_app_common.py` (adb transport, status/survey parsing, raw I/Q lane/pair statistics). All four apps are stdlib-only, read the `odji-sensor-v1` files, and ship 37 host tests. Live G3 checks on B8: compass `phase=-62.7°`, `bearing=-20.2°`, `coherence=0.725`; black-box snapshot `rms0=1571`, `rms1=699`; heatmap 4 chains + 6 pairs. The B8 VTX matrix is **115/115** (`findings/sdr/analog-matrix-g3-b8-full.csv`), with `host8` decoding 23/23 cells and `ap8` 23/17.
- **Sticky analog video — no more meter/video flashing:** once the FM-CVBS demod produces a field, `s2_sdr_daemon` keeps publishing the analog video canvas (last frame, `HOLD` in the HUD during a transient unlock) instead of falling back to the spectrum/meters canvas. Channel/search/digital changes reset the state, so a new tune scans until it locks again. The decision is isolated in `sdr/video_state.h` and covered by `sdr/test_video_state.c` (`video_state host test: ALL PASS`); the analog loop sleep drops from 30 ms to 5 ms while video is held. `mod_sdr_view` bumps to `0.2.0` and documents the sticky behaviour.
- **AP8 phase windows 256 KB → 1.5 MB:** small `CMD_IQ_DEMOD_S8` windows left ~150 ms of
  dead time per 8 ms of RF, so the demod lost flywheel lock and the canvas flapped between
  video and the scope view. The daemon now requests 1.5 MB contiguous phase windows (~102 ms
  of RF, inside the AP ring's ~122 ms buffer), so the stateful demod sees near-continuous
  signal. Live-verified on G3 with a B8 VTX at 3 m via ANT3: hsync pinned at 100 across reads.
- **`tools/keep_awake.sh`:** holds the typec `otg_state` so the `dji_sys` idle path cannot
  suspend USB/ADB during a field session; restores the captured state within the poll
  interval and never publishes to the `gui_user_status` bus.

- **Application layer + first app:** added the versioned [`docs/odji-sensor-api.md`](docs/odji-sensor-api.md) contract (`analog.status`, `analog.cmd`, `ant-survey.csv`, draft `ant-stream`/`ant-aoa`/`blackbox`/`motion`) and [`apps/ant-heatmap/`](apps/ant-heatmap/), a stdlib-only terminal heatmap for every RXDFE chain and two-chain pair on N3/G3. It reads the daemon files only (no USB/hook access), supports live adb, saved files, JSON and a watch mode, and ships 14 host tests. Verified live on N3: `ANT3` RMS `648`, pair `0x0c` `629/638`, correlation `+439`; device restored to stock afterwards.
- **Complete antenna path/combination map:** `analog_routes.c/.h` now enumerates all 23 capturable modes — AUTO, the four single chains (`ant2`/`ant3`/`rx0`/`rx1`) and all six two-chain pairs (`01`/`02`/`03`/`12`/`13`/`23`) each as `MIMO`/`DIV`/`COMBINE` — plus raw mask specs (`0xNN`, `mask:`, `div:`, `combine:`). The daemon selects DIV/COMBINE by role for every pair, `capture` honours the selected mask, and a new `ant-survey`/`s2_usb3_ctl antsurvey` probes every chain and pair with per-lane RMS, correlation and sign. Statistics use the last quarter of the capture and retry short captures three times to survive the RF duty cycle and stale single-lane data. Host test: `analog_routes host test: ALL PASS (23 modes, 6 G3 pairs)`. Live N3: `30/30` route x antenna cells across all five routes (including AP8) and `23/23` full-mode cells `match=yes`. Live G3 (`e3t_zv902` fw `1400`): `115/115` cells across all five routes and all 23 modes (`92/92` stable routes + `23/23` AP8), plus a live 4-chain/6-pair survey at `5785 MHz`. The G3 run also fixed `analog.cmd` startup replay (read to EOF), added a warm-up/discard pass to the antenna survey, and uses a smaller `0x000f0000` G3 snapshot to avoid lapping the DMA ring; `analog_matrix.sh` now waits for transient G3 USB re-enumeration. Raw lane mapping, surveys and the complete map are in `findings/sdr/antenna-paths-and-combos.md`.
- **Multi-route analog RX with antenna diversity and combine:** `analog_routes.c/.h` select route and antenna per band, scan candidates and match them against the measured signal; the daemon uses the same table for its 5.8 GHz analog path. `fm_s8_ap.h` adds the FM-S8 phase LUT (max error 1.07 codes). Host tests: `analog_routes` and `FM-S8 AP` both pass; `analog_matrix.sh` measures the route/antenna matrix on hardware and writes the CSVs under `findings/sdr/`.
- **`odji-mods` control plane:** `mods/host/odji_ctl.py` and `odji_tui.py` drive a 21-mod manifest (`mods/manifest.toml`) with risk level, device applicability, dependencies and host helpers; commands cover list/status/doctor/enable/disable/install/uninstall/start/stop/apply/logs/adapters plus persistence install. 19 offline tests run against a fake adb device.
- **Firmware census:** `findings/sdr/sparrow2-firmware-map.md` (core image census, memory map, per-core module inventory, L1C band table, TXDFE register interface, `pwr.bin` decoding, IPC queues) and `findings/sdr/sparrow2-g3-live-surface-scan.md` (live G3 census: on-unit images vs offline corpus, `SDRH` blobs, host SoC and partitions, efuse window behaviour, LK console/fastboot surface).

- **Offline analysis of Goggles 3 Sparrow2 radio firmware containers (TBIE family):**
  - Documented the full `IM*H` v2 scheme end-to-end: per-file `scramble_key_encrypted` unwrap, payload AES-128-CTR (zero nonce, big-endian counter, single cipher across chunks), self-verification via `plain_cksum` + SHA-256 `payload_digest` — G3 `1400` radio set passes 5/5 images / 7 chunks.
  - Key hierarchy as visible in the headers: fourcc family tag, product-generation tag, per-file content key. G3 and N3 builds carry different generation tags for checksum-identical plaintext (controlled comparison on the `scp` image).
  - Plaintext inventory of the G3 `1400` radio firmware (`ap`, `cp`+`CP2`, `dsp`, `l1c`+`L1C2`, `scp`) — including the first Sparrow2 SCP firmware image — enabling G3↔N3 radio diffs and offline analysis of future G3 releases (RX-side, static).
  - Release lineage inventory (`01.00.0029`–`1300`): 236 unique radio images across 7 releases, including per-release radio `bootloader` (LK stage); each vendor image retains up to ~10 radio-firmware generations.
- **Live over-the-air analog FPV video decode on DJI Goggles 3 (`5805 MHz` A4 NTSC):**
  - Integrated `sdr/fm_cvbs_demod.c` into freestanding static ARM64 `sdr/s2_sdr_daemon.c` (`105,768 B`, zero libc/libm), automatically rendering decoded 640×360 NTSC/PAL video into `sdr-canvas.bin` when H-sync locks (falling back to FFT/waterfall otherwise).
  - Calibrated `fm_cvbs_demod.c` for real over-the-air VTX signals (`hsync_locked`/`missed_hsync` PLL acquisition gate, `0.5*(sync_avg + blank_avg)` plateau midpoint slicing, burst color-killer window `0.014..0.16`); host suite passes (`25.02 dB` PSNR @ `242 fps`, `ALL PASS`).
  - Live-verified `CMD_IQ_STREAM_RAW` (`cmd=13`) at **`25.52 MB/s`** (`8 MiB` in `313.5 ms`), added 35 ms post-lock RFIC settle delay in `tune_5g_sync()`, documented G3 4-chain `RXDFE0..3` 5.8 GHz reception, `bw=4` 2-ant ZOH vs 1-ant packing, and O4 idle `~51 ms ON / 60 ms OFF` duty cycle.
- **Goggles 3 (`e3t_zv902`, fw `01.00.1400`, build `32055`) full live Sparrow2 SDR support:**
  - Added `-DTARGET_G3_1400` build (`s2_ap_hook_g3.bin`), G3 AP/L1C symbol & Band 4 (`5470.5–5969.5 MHz`) patches, auto-detection in `sdr/s2_ap_bringup.py` & `sdr/sparrow2_lk_dump.py`, and target-agnostic `CMD_RESTORE_DIGITAL` (`cmd=14`) in `s2_ap_hook.c` / `s2_sdr_daemon.c`.
  - Fixed Windows `libusb-win32` `MI_04` endpoint selection (`tools/root/adb_enable.py`, `tools/duml/duml/transport.py`) and cross-platform `LkConsole` in `sdr/sparrow2_lk_dump.py`.
  - Verified live on G3 from Windows + WSL2: `27.47 MB/s` USB 3.0 bench, `92–163 ms` R1/R4/R8 lock, `15.36`/`30.72 MSPS` `RXDFE2/3` I/Q capture, 47-ch scan, `OSDR` canvas, and `<100 ms` digital restore.
- **Repository cleanup & English standardization:**
  - Promoted the Sparrow2 SDR stack to top-level [`sdr/`](sdr/README.md).
  - Distilled ~225 research notes into 20 authoritative English documents under [`findings/`](findings/README.md).
  - Pruned unused/one-off scripts, precompiled binaries, internal handoff/agent files, and raw flight logs; kept only ADB root, `safe-restore`, `duml`, and the active UI/SDR mod stack.
- **Sparrow2 L1C / RXDFE & FM-CVBS demodulator:**
  - Decoded L1C `bw_code -> MSPS` table (`0x47670`), `RXDFE_DUMP_CTRL` (`0x71202e64`), and `g_link_ctx` (`0x20052a18`).
  - Added zero-copy `CMD_IQ_STREAM_RAW` (`cmd=13`) in `sdr/s2_ap_hook.c`.
  - Added freestanding NTSC/PAL FM-CVBS demodulator (`sdr/fm_cvbs_demod.c`, host-verified up to `24.96 dB` PSNR / `169.1 fps` @ `15.36 MSPS` and `411.0 fps` @ `7.68 MSPS`).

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
