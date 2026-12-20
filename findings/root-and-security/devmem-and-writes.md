# `/dev/mem` and write primitives on DJI Goggles (N3 / G3 / O4 / G2)

**Date:** 2026-12-17, updated 2026-12-18 · **Scope:** OpenDJI measurements and static analysis
of `/dev/mem` access, kernel-memory writes and file/block writes on Goggles N3 (`zv300`),
Goggles 3 (`zv902`), plus adjacent platforms (O4 `za530`, Goggles 2 `zv900`/Pigeon).

**Evidence labels:** ✅ LIVE (hardware-verified) · ⚠️ STATIC / partial / inferred · ❌ DISPROVEN
under the stated conditions. The 2026-12-17 synthesis and the 2026-12-18 live updates below are
marked separately. References are listed at the end.

---

## 0. N3 status summary: `selinux_state`, ADB enable, scan ids and boot hook

| Item | What we know on N3 (`zv300`, fw `01.00.0900`, build `29024`) |
|---|---|
| `selinux_state` address | **None known.** Do not put G3 addresses `0x17b6648` / `0x17e6888` in an N3 row. The 0900 kernel returns `EPERM` on every System-RAM `/dev/mem` access we tested, from both `su:s0` and `dji_services`; there is **no runtime permissive toggle** (a later audit confirmed the same three walls on 0900). ⚠️ earlier one-off note vs later live audit: see §1.2. |
| `selinux_enforce_offset` | `1` is the G3/O4-style offset, **unverified on N3**; irrelevant until a matching N3 address and `/dev/mem` write path exist. |
| ADB-enable `cmd_id` | **There is no N3 analogue of G3's `0x1b` / set `0x07` / id `0x64`.** N3 fw 0900: `dji_blackbox` DUML `0x19/0x31` RCE → run `boot-adb.sh` (or inline `service.adb.root=1` + USB config) → root ADB `u:r:su:s0`. fw 1000+ closes the RCE; 1100/1300 are unmapped (UFIE). |
| `scan_cmd_ids` | **Leave empty on N3.** Ids `0x60..0x65` (96–101) hit DJI's `wms` factory-test event on N3; static body runs `system("setenforce 0")` + `dji_engpc`, and first sets `sys.usb.config none` (gadget drops). Never sent live; do not scan it. |
| Boot hook | `/cache/upgrade_test/` saved-command mechanism is **the same stock chain on N3 0900 and G3 1400** (identical `upgrade_test.rc` + `start_upgrade_test.sh` + `upgrade_test` loader logic). **SUPERSEDED in part by the 2026-12-18 LIVE update below:** the 2026-12-17 status was arming not yet live-executed and `ctl.loadrc` unverified; both were subsequently measured live on N3 0900/29024. `cache_file` is denied to `su:s0`, so arming must go through `dji_services` (fw 0900: `19/31` RCE). |
| USB mode / ADB transport | N3 `adbd` can be started by the `dji_services` shell via `setprop service.adb.root 1; setprop service.adb.tcp.port 5555; setprop sys.usb.config none; sleep 1; setprop sys.usb.config rndis,mass_storage,bulk,acm,adb` (live-verified on 0900; ADB `uid=0`, `u:r:su:s0`). Also, `service.adb.tcp.port=5555` is set unconditionally at `init_usb2`, so ADB over RNDIS `192.168.60.2:5555` works whenever `adbd` runs. G3's `acm,adb` trigger is not the N3 route. |
| Writes to `/vendor/tinkerglass/**` | On N3 under Enforcing, `su` can remount `/vendor` rw but cannot write `vendor_file`; `dji_services` can create/overwrite **flat `/vendor/*.so` files** but **cannot `mkdir` in `/vendor`** or write `/vendor/etc`. So the G3 `/vendor/tinkerglass/<version>/...` directory tree does not work unchanged on N3; only flat files in `/vendor` root (or already-existing dirs) are writable. |

**2026-12-18 LIVE update (N3 `e3t_zv300`, fw `01.00.0900`, build `29024`):**
- The stock `upgrade_test` saved command ran at ~9 s uptime in `u:r:start_dji_system:s0`
  (`id` inside the payload reported `uid=0(root)` / `u:r:start_dji_system:s0`). Arming was done
  through `dji_services` over the fw-0900 `19/31` RCE; `su:s0` remained unable to read
  `/cache/upgrade_test` files. The boot script re-planted the trigger for the next boot.
- `setprop ctl.loadrc /vendor/raven_boot.rc; setprop dji.raven.ping 1` was parsed by init on N3
  0900: `getprop dji.raven.pong` returned `raven`. Setting the `dji.raven.boot=1` property started
  the init service defined in the flat rc; it ran the stock `dji_services_exec` binary
  `/system/bin/dji_glasses` with `LD_PRELOAD=/vendor/raven_bootstrap.so`, and the bootstrap handed
  the process to the N3 boot script in `u:r:dji_services:s0`.
- A permanent Enforcing N3 layout was verified with flat `/vendor` files written by
  `dji_services` (e.g. `/vendor/raven_*`, `/vendor/raven_boot.rc`,
  `/vendor/raven_bootstrap.so` in the Raven test; `/vendor/tgv_*`, `/vendor/tg_boot.rc`,
  `/vendor/tg_bootstrap.so` in the Tinkerglass N3 build), versioned or current trees under
  `/data`, and `/vendor` left read-only. No directory creation or relabeling in `/vendor` was
  needed.
- **`sys_perf` cold-boot caveat:** in the 2026-12-17/18 N3 0900 tests, `emmc_index` rotated
  `mod 4` and the active `/blackbox/system/sys_perf/N` directory was cleared before scanning;
  hooks pre-planted in the other directories did not execute on that boot. The `upgrade_test`
  saved command re-armed all four directories after boot, after which the compressor executed
  the hook. This differs from the earlier 2026-12-08 all-four-dir cold-boot observation recorded
  in §3.5; treat `sys_perf`-only cold boot as condition-dependent and re-test before relying on
  it. The `upgrade_test` + `ctl.loadrc` chain above was reliable in the N3 0900 test.
- **External report (2026-12-18, not re-tested here):** another N3 developer reported that
  `dji_services` can also remount `/vendor` itself, so a service-lane-only two-domain flow may be
  possible; this note's live procedure still uses `su` for the remount.

---

## 1. `/dev/mem`

### 1.1 Goggles 3 (`zv902`) — the SELinux enforce-byte flip works

**Mechanism (Tinkerglass already has this; restated with the exact guard and limits):**

- Kernel struct `selinux_state` is found at physical address `A`; the 32-bit little-endian
  word at `A` is:
  - `0x01000100` — initialized + enforcing (`selinux_enforce_offset = 1` byte is `1`)
  - `0x01000000` — initialized + permissive (`+1` byte is `0`)
- Known G3 addresses: `0x017b6648` and `0x017e6888` (one list for G3 kernel builds; OpenG3 /
  toolya / OpenGoggles use the same pair; G3 fw `01.00.1600` hardware-validated by Tinkerglass).
- Write is **one byte**: read the 32-bit word, only if it equals a signature, write
  `0x00` to the byte at `A + 1`. Reading back the word should show `0x01000000`.
- **Host (ADB root):**
  ```sh
  V=$(busybox devmem 0x17b6648 32 2>/dev/null) || continue
  case "$V" in 0x01000100|0x01000000)
    busybox devmem 0x17b6649 8 0x00 ;;
  esac
  ```
- **Device (`dji_services`, at boot):** `open("/dev/mem", O_RDWR|O_SYNC|O_CLOEXEC)`,
  `mmap` the page containing `A` (`base = A & ~(pagesize-1)`), read volatile `uint32_t`,
  write volatile `uint8_t` at offset `(A-base)+1`, `munmap`, close. `/dev/mem` is labelled
  `device` and `dji_domain` may map it. Tinkerglass's `tgd` `selinux.c` is this pattern.
- **Session-scoped (RAM only).** Reboot restores Enforcing. This is not persistence.
- **Guard is essential.** The address is per kernel build. Wrong address must write nothing
  (only write on exact signature match). Still read back the word and/or check
  `getenforce`; while enforcing, `getenforce` and `/sys/fs/selinux/enforce` can return
  `Permission denied` from `su`, and a denial itself means enforcing. Right after the write,
  the ADB shell can lose answers for a few seconds (Tinkerglass's `settled()` retry loop
  handles this; Raven also polls the 32-bit word for `0x01000000`).
- **One kernel-memory write per boot** is Tinkerglass safety invariant I8; our notes agree
  nothing else on G3 AP needs `/dev/mem` writes.

**Firmware caveat (important):**

- Tinkerglass validated the host `busybox devmem` switch and the `tgd` boot switch on G3
  **fw `01.00.1600` (build 38460)**.
- Our only G3 was **fw `01.00.1400` (build 32055)**, kernel
  `5.4.123-rt59-g9f5c230d0af7-ab32055`. There, from the root shell, `/dev/mem` reads came
  back as a constant `0x67` fill / `STRICT_DEVMEM` `Bad address` for useful ranges; we never
  got a working G3 devmem flip on 1400. Treat the flip as **validated on 1600 only** and
  let the signature read decide: if `busybox devmem` returns something other than
  `0x01000100`/`0x01000000` (or fails), write nothing and stay enforcing.
- `/dev/mem` **reads** are also what Tinkerglass's `tg dev snap` uses for display plane
  memory (`dd if=/dev/mem bs=4096 skip=...`), read-only; that is independent of the
  enforce-byte write.
- G3 root shell `u:r:su:s0` has other LSM walls we measured on 1400: `getenforce`, `dmesg`,
  `/proc/iomem`, `/proc/kallsyms`, `/proc/version`, `/sys/fs/selinux` are denied;
  `setenforce` is denied; `ps`/`/proc` hides DJI services; `/tmp` writes are denied; MB shm
  / abstract sockets are denied. `reboot` from ADB context is denied on G3; OpenG3's
  workaround after permissive is `runcon u:r:dji_services:s0 setprop sys.powerctl reboot`
  (otherwise physical power-cycle).
- Note Tinkerglass's own caveat: the permissive switch changes the kernel's checks only;
  init's property service still enforces (so protected properties like USB mode still
  can't be set from the shell solely because of the switch).

### 1.2 Goggles N3 (`zv300`, fw `01.00.0900`) — no devmem SELinux flip

- **Live audit result (2026-12-13/14, N3 0900):**
  - `setenforce 0` is denied to `u:r:su:s0` and even to `u:r:dji_services:s0`.
  - The N3 0900 kernel returns **`EPERM` on every System-RAM `/dev/mem` access** from every
    domain tested (`su:s0`, `dji_services`). Therefore the G3 signature-guarded devmem
    "permissive" step has **no N3 0900 equivalent**. There is no runtime permissive toggle.
  - This was independently confirmed by the Raven flasher audit (2026-12-13/14).
- **⚠️ One earlier data point conflicts and is unresolved:** on 2026-12-11 an N3 0900 AP
  DRAM dump was recorded as working via a root shell over RNDIS using
  `dd if=/dev/mem bs=1M iflag=skip_bytes,count_bytes skip=<off> count=<len>`; `/proc/iomem`
  then exposed only `00000000-3b9fffff : System RAM` (954 MiB), `count=1` at offset 0 gave
  md5 `717243246011906980020486a7ab4185`, and `/proc/kcore` was absent. The later live audit
  saw EPERM on every System-RAM access. Possible causes: a transient permissive state in the
  earlier session (an earlier partition write also only worked in a transient permissive
  window), a different domain/path, or a firmware/policy mismatch. **Do not rely on N3
  `/dev/mem` reads or writes until re-tested with domain + SELinux context recorded.**
- **N3 `selinux_state` physical address is unknown.** No N3 kernel image is available
  offline for symbol lookup (fw 0900/1000 kernel is in encrypted `normal.img` TBIE; 1100/1300
  are `UFIE` with no public key). The G3 addresses must never be tried on N3.
- **WMS factory-test event (`0x1b` / set `0x07`, ids `0x60..0x65`):** statically, on N3 it
  reaches `v1_proc_cert_factory_test_server_run` in `dji_network`: `echo 1 >
  /data/misc/wifi/start_engpc` → `system("setenforce 0")` → `setprop sys.usb.config none` →
  `setprop sys.usb.config acm,adb` (no-op on N3) → `dji_engpc &`. It was **never sent live**
  on N3. The USB half drops the gadget until the ac103 state machine re-asserts a
  configuration (looks like a brick on a marginal unit). Treat it as a rescue trap, not a
  permissive route. It is also why Tinkerglass must not scan `0x60..0x65` on N3.
- **What N3 does have** (all in §3): fw 0900 `dji_blackbox 0x19/0x31` RCE (root
  `dji_services`), `sys_perf` filename boot hooks on `/blackbox`, the stock `upgrade_test`
  saved-command boot trigger on `/cache/upgrade_test`, the `0x54/0x30` md-upgrade sink
  (registered but unreachable from host today), and the two-domain Enforcing write path.

### 1.3 O4 Lite / Air Unit (`za530`) — third-party `/dev/mem` flip

From `He-no3opbc9l/dji-o4-root` (2026-12-03; **not run on our bench**; handler and wire
format match our N3 findings):

- Physical address `0x011c5998` on kernel `5.4.123-rt59` (shared by fw `0300`/`0400`);
  one-byte write switches to permissive. Session-scoped, reboot restores enforcing.
- Firmware matrix from that source: `0100`/`0200` root+ADB, `0300` adds permissive,
  `0400` adds `antirollback:1` (one-way door). Address is build-specific; other builds
  untested. Do not write without confirming the symbol/word on a snapshotted unit; an O4
  has no recovery console (Brick recovery = die BootROM + Assistant 2).
- `dji_blackbox` `0x19/0x31` on O4 uses DUML destination `0x1D` instead of goggles `0x5D`
  (other frames/CRC params same; use OpenDJI's CRC, not the published table's CRC-8).
  Root shell is `uid 0`, `u:r:dji_services:s0`.

### 1.4 Goggles 2 (`zv900`, Pigeon) — `/dev/mem` is a radio-die tool, not the AP flip

Goggles 2's main AP runs `u:r:su:s0` root with the same LSM walls (SELinux enforcing;
`getenforce`/`setenforce` denied; root via SSID shell injection marker `/data/enable_uvc`
on fw V01.05 only, reboot re-enumerates `2ca3:0021` with ADB). The radio die is **Pigeon**
(`2ca3:5002`, Linux `4.9.130-rt125` ARMv7, SELinux enforcing), separate from N3/G3's
Sparrow2:

- Freestanding ARMv7 tools open `/dev/mem` O_RDWR/O_SYNC and `mmap2` by `phys >> 12`:
  - RTA7 mailbox `0x0F800000` (map `0x00030000`), magic `0x50494732` at `mb[1]`;
    commands written to `mb[2]`; ring at `0x0F000000` (120 MiB modem DDR window
    `0x08000000..0x0F7F0000`).
  - Shared CP status block `0xFFFC1000` (base) / `0xFFFC1100` (legacy): `dbg_cp_ready`
    `0xFFFC1117` (`0x55`), `cp_state` `0xFFFC111C` (0 idle … 6 AMT, 7 search), etc.;
    `modem_info.sh` uses `busybox devmem` on these.
- `pigeon_peek`/`pigeon_amt_rx`/`pigeon_iq_tx` are receive-only tools; `pigeon_ddr_scan`
  explicitly O_RDONLY. `pigeon_amt_rx` can write RTA7 mailbox fields / mmap CP status to
  request receive-only AMT mode; a CP L1 table remap experiment crashed/reset the CP — do
  not repeat without an offline page-table dump. Writing the RX-context gain fields from
  the RTA7 hook also crashed the CP (single write crashed immediately); keep pin-off.
- `dji_hdvt_gnd` exposes core-agnostic `SDR_AP_CMD_SDR_DEBUG_READ` (set `3`, id `0x06`;
  payload `u32 address; u8 processor_source; u8 data_type`, 6 B) and
  `SDR_AP_CMD_SDR_DEBUG_WRITE` (set `3`, id `0x07`; payload `u32 address; u32 value;
  u8 processor_source; u8 data_type`, 10 B) over the Pigeon DUSS/remote_cmd path. It also
  has `/dev/mem` mmap + `hdvt_sdrs_ctrl_section_write` + `sync_state create file` +
  `/dev/block/mmcblk0p10..13` raw-flash writes in its code. `dji_amt` on Pigeon has a
  root `popen(cmdstr)` surface gated behind ENG/factory or `secure_debug=1` + one-time auth.
- Pigeon SELinux can be made permissive in the volatile boot (`setenforce 0` works there),
  unlike N3's main AP; not a persistence path by itself.

---

## 2. Other kernel / process memory write surfaces

- **ptrace / `/proc/<pid>/mem`:**
  - N3: `dji_services` cannot `PTRACE_ATTACH` a sibling service (`dji_sys`); Yama is absent,
    this is SELinux. `process_vm_writev` / `/proc/<pid>/mem` use the same check. `dji_network`
    `/proc/<pid>/mem` is `EACCES` from both `dji_services` and `su`.
  - G2/Pigeon: with SELinux permissive (`setenforce 0` in volatile boot), `/proc/<pid>/mem`
    read works (used to dump `dji_hdvt_gnd` runtime layout).
- **`/dev/unrd` / raw flash:**
  - Writing env via `unrd` from Adb root does **not** reach flash: `unrd odji_test 1` →
    `unrd_flush failed`; readback from driver RAM shows `1` but raw partition is unchanged.
    Errno probe: flush with valid handle returns `EACCES` from the driver itself (not SELinux
    ioctl denial). Always verify raw partition with `dd`.
  - N3 enforcing: `su:s0` is denied `block_device:blk_file write`; `dji_services` is allowed
    and is the proven transport (`19/31` RCE running `busybox dd` as
    `u:r:dji_services:s0`, staged through `/data/dji` or `/data/local/tmp` chunks, then
    read-back SHA-256). Verified live on N3 0900: 16 MiB `panic`, 144 MiB inactive `vendor`,
    624 MiB inactive `system` restored and verified.
  - `dji_services` `/dev/unrd` ioctl allowlist is limited to `0x7581`, `0x7584..0x7587`;
    `0x7582` (`unrd_delete`) denied. `su` has unrestricted ioctl but no block write.
  - Never write `mmcblk0rpmb` (write-once, TEE/RPMB anti-rollback). `boot0`/`boot1` and `env`
    are brick vectors; only gated backup/restore (`safe_restore.py` G1–G9) should ever touch
    them. `/system` is dm-verity `restart_on_corruption` — never write.
- **SDR die memory writes** are not `/dev/mem`: the AP talks to Sparrow2 over its own
  command bus (`s2_ap_hook`: `CMD_R32/W32`, `CMD_READ_MEM`, etc.). Our hook hard-blocks
  writes to `TXDFE` (`0x52080000..0x5209ffff`) and `CP/TX-release`
  (`0x50013150..0x5001315f`) returning `0xe0000001`; keep TX hardware disabled unless
  deliberately doing TX research. CP/RFIC register writes via the stock command surface can
  reset/hang the die (see gain-pin and LQ table experiments).
- **No AP hardware-register write surface via `/dev/mem`** was found on G3/N3 beyond the
  SELinux enforce byte; SDR/display/audio control goes through DJI ioctls/HALs or the die's
  command channel.

---

## 3. File-system, property and boot writes

### 3.1 Write matrix (N3 Enforcing unless noted)

| Path / target | `u:r:su:s0` (ADB root) | `u:r:dji_services:s0` (RCE/boot hook/UI) | Notes |
|---|---|---|---|
| `/system` | read only | read only | dm-verity mode 2 `restart_on_corruption` — **never write** |
| `/vendor` mount | can `mount -o remount,rw /vendor` | (one N3 test: rw remount from `dji_services` context succeeded; policy table says only `su` owns remount) | always remount `ro` after; `/vendor` is **not** dm-verity, but corrupting its `/vendor/etc/selinux` or boot-critical files can bootloop; OTA rewrites `vendor`/`vendor_2` |
| `/vendor/<flat file>` | **denied** `vendor_file` write (`neverallow`; `lsetxattr` denied) | **allowed**: create/overwrite flat `/vendor/*.so` / flat files; temp → `sync` → `rename` → `chmod 755` → `sync` | **cannot `mkdir` in `/vendor`** from either domain; cannot write `/vendor/etc`; only flat `/vendor` root or pre-existing dirs |
| `/data/tinkerglass/**` (`system_data_file`) | full RW + create/exec | read/write existing files, map/read; **cannot map/execute `.so` or execute binaries from `/data`/tmpfs** | Tinkerglass labels `data_root` `system_data_file` and G3 1600 validation under Enforcing worked; **2026-12-18 LIVE observation:** an N3 0900 Tinkerglass tree is present under `/data/tinkerglass/versions/` with a `/data/tinkerglass/current` pointer, while executable payloads run from flat `/vendor/tgv_*` files |
| `/data/local/tmp` (`shell_data_file`) | `adbd` pushes here; N3 `su` executes staged binaries here; on G3 1600 policy extract `su`/`dji_services` had zero rules on `shell_data_file` (use `/data/local/odji` = `system_data_file` on G3) | **no access / no exec** (`dji_services` cannot read shell_data_file; `/data/local/tmp` not usable as dji_services staging) | stage for `dji_services` in `/data/dji` (or another `system_data_file` dir it can read), not `/data/local/tmp` |
| `/data/dji/**` | RW | RW; scripts run via `/system/bin/sh` by boot hooks (`dji_services` cannot execute/mmap binaries from `/data`) | `core_data_file_type` (label of DJI's `/data/dji`); survives OTA; kill-switch `/data/dji/perma_off` |
| `/blackbox/**` | read/write? (write path in practice via dji_services) | RW; **cannot execute binaries** from `/blackbox` | survives OTA; `sys_perf` hook dirs and `md_upgrade.zip` live here; compressor churns `/blackbox/system/sys_perf/{0..3}` |
| `/cache/upgrade_test/**` (`cache_file`) | **denied** even `getattr`/`ls` under Enforcing | expected allowed (stock upgrade flow / factory `save_cmd_for_reboot` writes these); **2026-12-18 LIVE:** armed and executed on N3 0900 via `19/31` and re-armed from the boot script | survives reboot; wiped by OTA/factory reset; exact 3-file trigger in §3.4 |
| block devices (`/dev/block/*`) | **denied** `blk_file:write` | **allowed** (verified live via `19/31` `dd` on inactive partitions) | RPMB never; boot0/boot1/env only through gated tool |
| `/dev/unrd` | ioctl allowed, but flush to flash fails `EACCES` from driver | ioctl only allowlisted `0x7581`, `0x7584..0x7587` | readback from driver RAM can lie; verify raw partition |
| `/sys/class/typec_usb_0/typec_usb/otg_state` | writable? (used by `keep_awake.sh` from su root) | `dji_sys` writes via `system("echo ...")` | USB idle suspend writes this; `keep_awake.sh` restores it every 2s; `/data/sysmode/ac103_disable_shutdown` marker opts out of auto power-off (persists in /data) |

### 3.2 Two-domain `/vendor` write procedure (N3 Enforcing)

Because `su` owns remount and `dji_services` owns `vendor_file` writes:

1. `su`: `mount -o remount,rw /vendor` (verify `(rw` in `/proc/mounts`).
2. Stage bytes where `dji_services` can read them: `/data/dji/.vendor_push_stage`
   (NOT `/data/local/tmp`). 
3. `dji_services` (fw 0900: blackbox `19/31` RCE): `cp stage /vendor/.name.tmp && sync &&
   mv /vendor/.name.tmp /vendor/name && chmod 755 /vendor/name && sync && md5sum
   /vendor/name && rm -f stage`. Never `mkdir`; never replace stock files; never `/vendor/etc`.
4. `su`: verify `md5sum` on device; `mount -o remount,ro /vendor`; verify `ro`.

Live-proven on N3 fw 0900: flat `/vendor/odji_patch_bl` executed as `dji_services`
(`vendor_file:execute`); raven-webflasher uses the same lane for flat
`/vendor/n3_hide_gui.so`. `dji_services` cannot run binaries from `/data/local/tmp` or
`/blackbox`; `su` can exec staged binaries from `/data/local/tmp` on N3. `su` is denied
`execute_no_trans` on `/vendor` binaries, but `dji_services` can execute them.

Original caveat (2026-12-17, **SUPERSEDED by the 2026-12-18 LIVE update below**):
Tinkerglass's `/vendor/tinkerglass/` version tree uses subdirectories and
`/vendor/tinkerglass/boot.rc`; under N3 Enforcing, directory creation in `/vendor` is
denied. A future N3 port would need flat `/vendor/*.so` files in `/vendor` root (or a
different carrier), and init's `ctl.loadrc <path>` support on N3 was unverified.

**2026-12-18 LIVE update:** the directory restriction stands, and the flat N3 port is now
verified. The tested Tinkerglass N3 layout mirrors `/data/tinkerglass/versions/v<ver>-<id>/`
trees as flat `/vendor/tgv_<version>_<rel with ~>` files plus fixed `/vendor/tg_boot.rc` and
`/vendor/tg_bootstrap.so`, with `/data/tinkerglass/current` as a regular pointer file. The
parallel Raven N3 layout uses `/data/raven/current` (tree), flat `/vendor/raven_*` files and
fixed `/vendor/raven_boot.rc` + `/vendor/raven_bootstrap.so`. Both keep `/vendor` read-only
after installation; N3 init parses the flat rc through `ctl.loadrc` (see §0 and §3.4).

### 3.3 OTA / persistence survival (N3)

- **Survives OTA:** `/data` (unless wipe_data) and `/blackbox` (contents untouched; OTA only
  adds). `/blackbox/system/sys_perf` hooks and `/data/dji/boot-adb.sh` survive.
- **Survives reboot, wiped by OTA/factory reset:** `/cache` and `/cache/upgrade_test` trigger
  files.
- **Overwritten by OTA:** both `system`/`vendor` slots, `normal`/`tos`/`scp`, and both
  `boot0`/`boot1` (updater writes inactive `vendor_2` etc. and `mmc_utils bootarea update`
  rewrites the inactive hw boot partition; last 512 B of both boot partitions scrubbed by
  OTA / `boot_control -e`).
- **Never survives:** `env` keys are rewritten per slot/status; RPMB anti-rollback never
  touched. `/system` never writable.

### 3.4 `upgrade_test` saved-command boot trigger (same on N3 0900 and G3 1400)

Stock chain (chain live-evidenced on N3 0900 in `kmsg.log`; decompiled both):

```
init
└─ start_dji_system (root, /system/bin/start_dji_system.sh)
   ├─ source dji_e3t_platform_config.sh; source product_config.sh
   └─ boot_config debug → product_debug_config()
      └─ start_upgrade_test.sh -r &          (product_config.sh:239)
         └─ upgrade_test load_cmd            (uid 0, ~9.16 s uptime)
            ├─ reads /cache/upgrade_test/upgrade_info (tag client_saved_cmd_size)
            ├─ reads /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD
            ├─ deletes tag + block (one-shot)
            ├─ requires strstr(cmd, "upgrade_test")
            └─ system("<cmd> &")             (shell exec as root)
```

Exactly three files, all in `/cache/upgrade_test/`:

1. `persist.sh` (payload; `chmod 755`; never needs to be directly executable)
2. `upgrade_info`:
   ```
   upgrade_tag:client_saved_cmd_size
   value:0x<len>
   ```
3. `UP_INFO_BLK_UP_TEST_SAVED_CMD` — the armed command, e.g.
   `/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test`

Details:
- `sh` prefix is required: SELinux blocks EXEC of `cache_file`; `/system/bin/sh` on verity
  `/system` may read+interpret it.
- `strstr(cmd, "upgrade_test")` guard is satisfied by the `# upgrade_test` comment; it does
  not constrain the shell command.
- Loader deletes tag+block after `system()`; self-rearm from an orphaned background subshell
  (`sleep 8; rewrite files; sync`) is required (OpenGoggles pattern; Tinkerglass re-plants
  from `tgd boot` instead). Proof log to `/cache/upgrade_test/persist.log`.
- On G3, Tinkerglass's payload is `/system/bin/setprop ctl.loadrc
  /vendor/tinkerglass/boot.rc; /system/bin/setprop dji.tinkerglass.boot 1; : upgrade_test`
  and runs as `u:r:start_dji_system:s0`; init parses `boot.rc` in RAM on `ctl.loadrc`.
  On N3, the same stock `upgrade_test` loader (`fw 0900` decompiled at `0x10d1a0`) has the
  same tag/block/delete/`strstr` logic. **2026-12-18 LIVE:** measured on N3 0900/29024 in
  `u:r:start_dji_system:s0`; `ctl.loadrc` parsed a flat `/vendor` rc and a property trigger
  started an init service running stock `dji_glasses` with `LD_PRELOAD` in `dji_services`.
- Arming transport on N3: `su:s0` is denied even `getattr` on `cache_file`; use
  `dji_services` (fw 0900 `19/31` RCE) to write the three files and `sync`. **2026-12-18 LIVE:**
  arming and execution were verified on N3 0900/29024; the boot script re-plants the trigger for
  the next boot. `upgrade_test` deletes the tag/block before running the command, so a boot-time
  re-plant is required for persistence.
- Other root subcommands in the `upgrade_test` binary: `uptools setflags -f <flag> -v
  <value>`, `functest external_upgrade -f <package path> -b <base path>` (flashes package
  from arbitrary path), `functest compatible_upgrade`, `ab_both_upgrade`,
  `force_up_all_upgrade`, `config <domain> <role> <upcenter id>`.

### 3.5 N3 root / persistence routes (fw 0900 vs 1000+)

- **DUML `dji_blackbox` RCE — fw 0900 only:**
  - Frame: sender `0x0a` → dst `0x5d`, `cmd_set 0x19`, `cmd_id 0x31`, type `0x40`,
    payload `01 02 00 <len> <client string> 00`. Handler `bb_event_cb_log_export_ext` →
    `bb_exp_ext_log_export_start` runs `system("busybox df | grep <string>")` unquoted as
    uid 0 `u:r:dji_services:s0`.
  - Use `foo;` prefix: `foo;<command>`; reply `0xe8` or `0x00` = processed, `0xd7` =
    exporter busy, `0xe0` = handler moved/absent.
  - fw 1000 adds `bb_misc_path_char_whitelist_check` at all three export gates: accepts
    `[A-Za-z0-9._/-]`, rejects `..` and all shell metacharacters → injection closed.
  - fw 1100/1300: UFIE/encrypted, not offline-mapped; 1100 reported still answering `e8`
    (`0x19/0x31` handler present) but paths differ (`/data/dji/boot-adb.sh` absent, id map
    differs); treat 1100 as separate profile until mapped; reported practical route is
    downgrade to 0900 (`antirollback=0`, `enforce=0` in cfg XML).
- **`sys_perf_monitor` filename hook — live cold-boot perma-root on N3 0900/1000:**
  - `sys_perf_monitor` runs unquoted `busybox tar ...` with filenames under
    `/blackbox/system/sys_perf/{0..3}`; filenames matching `ktop.log.*` execute shell
    metacharacters as `u:r:dji_services:s0`.
  - Arm **all four dirs** with 4 hook filenames each (`ktop.log.9999901..04;x=${PATH:0:1};sh
    ${x}data${x}dji${x}boot-adb.sh`): compressor requires ≥4 files in the band and rotates
    the active dir `mod 4` every boot, clearing the new active dir. Re-arm before guards in
    `boot-adb.sh`; keep exactly 4 real hooks/dir (clear stray tarballs).
  - `boot-adb.sh` runs `/data/dji/usb_adb.sh` (UDC cycle `sys.usb.config none` → `rndis,
    mass_storage,bulk,acm,adb`, `service.adb.root=1`, `service.adb.tcp.port=5555`), writes
    `/data/dji/perma.log`, `perma_bootid`, `perma_ok`; kill switch `/data/dji/perma_off`.
  - Live-verified N3 0900 cold boot: hooks fire, ADB root comes up with no host action. OTA
    0900→1000: `sys_perf_monitor` byte-identical 0900↔1000, `/blackbox`+`/data` survive OTA,
    so hook expected to survive (rehearse on slot_1 planned).
  - **2026-12-18 condition note:** in the 2026-12-17/18 N3 0900 tests, pre-planted hooks alone
    did not fire after a cold boot on the tested unit: the active `emmc_index mod 4` directory
    was cleared before scanning. The `upgrade_test` trigger re-armed all four directories after
    boot, after which the compressor executed the hook. The earlier 2026-12-08 cold-boot result
    above remains recorded; the difference (directory/file count, boot timing or unit state)
    needs a controlled re-test.
- **`0x54/0x30` md-upgrade sink — registered on all N3 builds, trigger unreachable today:**
  - `dji_sys` `swarm_md_upgrade_task`: `system("busybox unzip -o
    /blackbox/system/md_upgrade.zip -d /blackbox/upgrade/")`, chmod 755
    `/blackbox/upgrade/md_upgrade/upgrade_script.sh`, `system(script)` — no signature, no
    `dji_fw_verify`, no whitelist. Same body hash across fw 0112→1000 and present on G3 1400.
  - Trigger event `0x54/0x30` action `0x01` is registered on `dji_sys` host `0x1c01`
    (self-host, not in MB route table): `duss_event_shell msg_send` → `-1007`;
    `target_machine=0x0` → `e0`; raw DUML → `e0`. Patch of `duss_event_send`→
    `duss_event_send_self` in `libduml_frwk.so` needed `PTRACE_ATTACH` to `dji_sys`, denied
    by SELinux even from `dji_services`. So dormant persistence insurance only.
  - `dji_agent` has a second script sink: `/data/upgrade/temp.zip` → `busybox tar -xvf` →
    runs `upgrade.sh` as root; DUSS file-transport framing unreconstructed.
- **N3 ADB activation:** after `dji_services` shell, run `/data/dji/boot-adb.sh` (or inline
  setprops above). `service.adb.tcp.port=5555` is set unconditionally at `init_usb2`; once
  `adbd` runs it listens on TCP 5555 over RNDIS (`192.168.60.2:5555`; host route
  `192.168.60.1/32`). On stock production N3 no adbd path exists before code exec
  (`/data/wifi_factory` branch in `setup_usb.sh` is dead code on N3 due to mksh `[-f`
  typo; no `acm,adb` trigger; `persist.sys.usb.config=adb` has no consumer).
  `reboot` from ADB context is denied on N3 (prints Success, LSM blocks); physical
  power-cycle required (unless `runcon` after permissive, which N3 lacks).
- **N3 `sys_perf`/`upgrade_test` vs G3:** G3 fw 1400/1600 has no `19/31` RCE (whitelist
  present); G3 root is DUML `0x1b` / set `0x07` / id `0x64` payload `01` (scan `0x60..0x6f`,
  success = USB disconnect on `0x65`, re-enumerates ~5s later as ADB root `su:s0`), then
  devmem flip. G3 `upgrade_test` trigger works as Tinkerglass implements; G3
  `/vendor/tinkerglass/**` tree installs under permissive. N3 lacks the permissive step and
  the vendor-directory write, so Tinkerglass's current G3 install model cannot be dropped
  in unchanged.

---

## 4. Practical recommendations for Tinkerglass N3 work

1. **Keep the N3 firmware contract empty for SELinux addresses/ADB/scan** until an N3
   address is actually derived and `/dev/mem` write works. The model-gated refusal in
   #216/#217 is the right safety property; do not reuse G3 addresses because "wrong
   address is a no-op" — on N3 the access itself is EPERM today, and a future kernel might
   make `/dev/mem` writable with a wrong-address collision risk.
2. **Do not scan `0x60..0x65` on N3.** It is DJI's factory-test event, not an ADB enable.
   The N3 ADB route is the `19/31` RCE on 0900 + shell setprops (already implemented in
   Raven's flasher; reply codes/`foo;` prefix).
3. **No permissive toggle on N3 means the whole Enforcing policy matters.** For a Tinkerglass
   port, either:
   - stay non-persistent / RAM-only like Raven (stage on `/data`, run from `su:s0`, never
     `/vendor`, no boot start), or
   - use the two-domain Enforcing route: `su` remounts `/vendor`, `dji_services` writes
     **flat** `/vendor` files, and execute from `/vendor` in `dji_services`; state/read-write
     files can live under `/data/tinkerglass` (`system_data_file`) but binaries/libs cannot
     execute/map from `/data` in `dji_services`. **2026-12-18 LIVE update:** the flat
     two-domain permanent install and `upgrade_test`/`ctl.loadrc` boot start are live-verified
     on N3 0900/29024 (see §0 and §3.2).
4. **The `/cache/upgrade_test` boot trigger is the common boot carrier** on both units and
   is already understood on N3 0900. **2026-12-18 LIVE update:** arming via `dji_services`,
   execution in `u:r:start_dji_system:s0` at ~9 s and N3 `ctl.loadrc` parsing are now verified
   (see §0). The trigger is consumed; re-plant it from the boot script (or `tgd`), and remember
   `/cache` is wiped by OTA.
5. **On G3, harden the devmem guard** with a readback check of the 32-bit word (expect
   `0x01000000`) and keep the signature guard; treat any non-matching read (including the
   0x67-fill/Bad-address behavior we saw on fw 1400) as "stay enforcing / refuse" rather
   than writing.
6. **For write paths on N3, always check the domain:** `su` can execute `/data/local/tmp`
   tools and remount `/vendor`, but cannot write `vendor_file`/block devices/`cache_file`;
   `dji_services` can write flat `/vendor`/`/blackbox`/`/data/dji` and block devices and
   `/cache` per stock flow, but cannot execute from `/data` or `/blackbox` and cannot create
   directories in `/vendor`. Verify with `md5sum`/readback and remount `/vendor` ro.

---

## 5. Where this comes from (OpenDJI findings)

- `community-methods-comparison.md` (pre-reorganization note, not carried into the reorganized
  tree) — G3 devmem addresses, OpenGoggles/OpenG3/OpenDJI comparison, `upgrade_test` trigger,
  root/carrier details.
- `findings/root-and-security/n3-root-and-persistence.md` — N3 `dji_blackbox 19/31` RCE,
  `boot-adb.sh`, fw 1000 whitelist, `sys_perf` hook, idle suspend/power-off, `otg_state`.
- `findings/root-and-security/n3-permaroot-hunt.md` — `0x54/0x30` md-upgrade sink,
  `dji_agent` temp.zip sink, `/blackbox` survival, live trigger negative.
- `n3-upgrade-test-trigger.md` (pre-reorganization note, not carried into the reorganized
  tree) — full N3 `upgrade_test` saved-command chain, three-file format, write path/AVC walls,
  bench plan, other subcommands; its live results are consolidated here.
- `findings/root-and-security/n3-duss-event-self-helper.md` — ptrace SELinux denial,
  `duss_event_send_self` patch details, `/vendor` executability.
- `findings/root-and-security/selinux-and-injection.md` — N3 `su` vs `dji_services`
  matrix, two-domain `/vendor_push.py` procedure, block/unrd.
- `findings/root-and-security/ap-entry-surfaces.md` — N3 adbd paths, wms factory-test
  `setenforce 0` trap, mass-storage LUN, all 30+ DUML surfaces.
- `findings/root-and-security/rescue-matrix.md`, `n3-next-rw-goals.md`,
  `lk-boot-and-slot-fallback.md`, `update-engine-repair.md` — rescue rules, OTA survival,
  partition write transport.
- `findings/root-and-security/o4-airunit-attack-plan.md` and the pre-reorganization O4 notes —
  O4 `0x011c5998` devmem flip, O4 DUML/RCE, warnings.
- `findings/root-and-security/g3-root-and-comparison.md`,
  `findings/firmware/g3-build-support-requirements.md`,
  `findings/sdr/sparrow2-g3-live-surface-scan.md`,
  `findings/sdr/sparrow2-g3-1600-variants-and-selinux.md` — G3 root, devmem/read caveats
  1400, `/mnt` labels, policy matrix.
- `findings/sdr/sparrow2-maskrom-and-bootrom.md` — N3 AP DRAM `/dev/mem` read note and
  BootROM/LK facts.
- `findings/sdr/pigeon-sdr-command-map.md`, `findings/sdr/pigeon-zv900-architecture.md`,
  `docs/guides/g2-analog.md`, `findings/root-and-security/zv900-goggles2-recon.md` — G2/Pigeon
  `/dev/mem` addresses, radio debug read/write, root vector, permissive boot.
- `findings/FINDINGS_LOG.md` — dated live evidence for N3 recovery/transport and G3
  policy/devmem notes.
- Raven project N3 port notes (`docs/N3-PORT.md`) and web flasher sources (`src/lib/` in the
  Raven project) — N3 0900 live audit: `/dev/mem` EPERM, no permissive toggle,
  two-domain/ADB enable, RAM-only route and the 2026-12-18 flat permanent-install checks.
