# SELinux Domains, `/vendor` Exec Surface, `unrd` Gating & Injection Paths

Covers the exact SELinux boundaries on N3 (`e3t_zv300`, Android 9 API 28, enforcing) verified against binary `precompiled_sepolicy` v30, the exact CIL triple (`plat_sepolicy.cil` + `mapping/28.0.cil` + `vendor_sepolicy.cil`), and live `kmsg` AVC denials.

---

## 1. Domain Comparison: `su:s0` vs `dji_services` vs `init`

| Capability | `u:r:su:s0` (ADB root) | `u:r:dji_services:s0` (`dji_blackbox`, `dji_sys`, `dji_glasses`, `sys_perf_monitor`) |
|---|---|---|
| Execute `/data/local/tmp/*` (`shell_data_file` in G3 CIL; **N3 live 2026-12-22 observed `u:object_r:system_data_file:s0`** for `/data/local/tmp` and adb/`su`-created files; G3 CIL has no `su` allow on `shell_data_file`) | **Allowed** (N3, scoped; `su` shell has full `CapEff=0000003fffffffff`) | **Denied** under Enforcing (`no execute/execmod` on data/tmpfs; verified `module_load`/execute denials on `system_data_file`/`dji_services_tmpfs`); **allowed** for direct `LD_PRELOAD` from `/data/local/tmp/odji` and `/tmp` under runtime Permissive (Phase 3) |
| `mmap` / `LD_PRELOAD` `.so` from `/data` | **Allowed** | **Denied** under Enforcing (`CANNOT LINK EXECUTABLE ... Permission denied`); **allowed** under runtime Permissive for `resource-redirect` + `RTLD_NEXT` from `/data/local/tmp/odji` (`system_data_file`) and `/tmp` (`dji_services_tmpfs`) in `dji_services` (Phase 3 live) |
| `LD_PRELOAD` `.so` from `/vendor` (`vendor_file`) | **Allowed** (`rx`) | **Allowed** (`vendor_file: execute`) |
| Create/overwrite flat `/vendor/*.so` files | **Denied** (`neverallow` on `vendor_file` write) | **Allowed** (cannot `mkdir /vendor/odji/` or write `/vendor/etc`) |
| `mount -o remount,rw /vendor` | **Allowed** | Denied |
| `block_device` `blk_file:write` (`unrd_flush` on `env`) | **Denied** (`avc: denied { write } on mmcblk0p2`, `-13`) | **Allowed** (`dji_domain` attribute includes `(dev_type sdcard_type)` → 80 types) |
| `/dev/unrd` ioctls (`device:chr_file`) | Unrestricted `ioctl` | `allowx` limited to `0x7581`, `0x7584..0x7587` (`0x7582` `unrd_delete` **denied**) |
| `dji_glasses` UI networking / DCS (`@/duss/mb/*`) | **Broken** ("Connection failed", 0 accessibility nodes) | **Stock behavior** (33 accessibility nodes, full DCS/MB connectivity) |
| `process:execmem` (`mprotect(PROT_EXEC)` on anon mem) | Allowed | Allowed (`vendor_sepolicy.cil:1397`) |

---

## 2. Two-Domain `/vendor` Push Procedure (`tools/root/vendor_push.py`)

Because `su` owns `remount` and `dji_services` owns `vendor_file` writes, installing mods into `/vendor/` (required if `dji_glasses` runs in `dji_services`) uses a strict 3-step two-domain procedure:
1. `su`: `mount -o remount,rw /vendor`
2. `dji_services` (via blackbox RCE `19/31`): write flat `/vendor/<file>.tmp` → `sync` → `rename` → `chmod 755`
3. `su`: verify `md5sum` against host, then `mount -o remount,ro /vendor` (never leave `/vendor` `rw` over reboot).

> **Note for `odji_analog_start.sh`:** For rapid SDR + UI development without touching `/vendor`, `/data/local/tmp/odji/` is used directly in `su` / root shell contexts (`mods/host/install_mods.py --dev-root /data/local/tmp/odji`).

---

## 3. Injection Paths & Closed/Scoped Leads

- **Boot-persistent `LD_PRELOAD` in `boot-adb.sh` (M2, disproven 2026-12-02):** Using `setprop dji.glasses_service 0` + launching `/system/bin/dji_glasses` from `/data` failed because `boot-adb.sh` runs in `dji_services` (cannot map `/data/*.so`), while stopping `init`'s `dji_glasses` killed the stock UI. Host-side `field_daemon.py` or RCE launch is used instead.
- **`dji_sys` stop/start (`setprop dji.system_service 0`) (negative 2026-12-06):** Stopping `dji_sys` tears down the USB gadget (`2ca3:0020` drops off the host bus), requiring a physical power-cycle to recover.
- **DCS (`dji_config_store`) path (live root entry on stock N3 `1000`, 2026-12-23):**
  - `dji_config_store` subcmd `8` (`import_exist`, `0x50/0x10`) runs `tar -xf` with `./../../../` traversal, and `/init.rc` shadows `djiconfigstore.rc` so `dcs_server` **does** run live. The file server is reachable through the `0x8e` `duss_event_shell` `msg_send` path (`host_id=0x1704`): `00/2a` op1/op2/op3 into `/data/export/exported/` (512-byte aligned blocks; op1 extension enables append ack and op2 payload is limited to 471 controlled data bytes with a zero-filled 41-byte tail per block), `0x50/0x10` subcmd `2` `import_file` copies `/data/export/exported/<name>` to `/data/export/exist/<name>`, and subcmd `8` extracts it into `/data/export/imported/`. Live on stock N3 `1000` Enforcing this placed `/data/dji/b.sh` and 16 `sys_perf` hooks via traversal and yielded root ADB (`u:r:su:s0`); the same chain was repeated live on stock N3 `1300`/38448 Enforcing on 2026-12-24 after the A/B flash. Details and caveats: [n3-permaroot-hunt §9](n3-permaroot-hunt.md#9-live-dcs-tar-traversal-root-entry-n3-1000-2026-12-23). `dji_config_store` itself is labeled `system_file`; the tar child runs as `u:r:dji_services:s0`.
- **Domain-preserving injection blockers (2026-12-03):** `ptrace` on `dji_services` is restricted to `crash_dump`; `wrap.*` properties, `mount --bind`, and `SWARM` (`0x54`) are blocked or dead code on retail N3.
- **Reflective ELF64 loader (`elf_loader.c`):** Proven offline on x86-64 + `qemu-aarch64` against N3's real `linker64` + `libc.so` for **16/17** mods (`PROT_READ` file mapping → anonymous `mprotect(RX)` via `process:execmem`, no file-backed `PROT_EXEC`). Only `resource-redirect` requires `LD_PRELOAD` for `dlsym(RTLD_NEXT)`. Live `dji_services` kernel `execmem` test remains pending. The historical `elf_loader.c`/`.h` sources are not present in the current checkout; `mods/mods/memfd-probe/memfd_probe.c` now compiles the T3(2) ELF-loader probe only when `ODJI_HAVE_ELF_LOADER` is defined, so it builds without that header.

---

## 4. Runtime Permissive via a Labelled Module

✅ Live on one N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`), 2026-12-21. Tool:
[`tools/root/n3_selinux.py`](../../tools/root/n3_selinux.py) `status|enable|disable|restore`.

The N3 has no `/dev/mem` permissive toggle (System-RAM reads return `EPERM`, see
[n3-sd-card-os](../firmware/n3-sd-card-os.md)). A kernel module is used instead.

Prerequisites, starting from a stock unit. Run all commands from the repository root.

1. Firmware `01.00.0900`. The `19/31` RCE is closed from `1000` on, see
   [N3 root entry](n3-root-and-persistence.md).
2. Host tools: `adb`, Python 3 with PyUSB and libusb, see the
   [duml host requirements](../../tools/duml/README.md#host-requirements). (Tested on
   macOS: adb 1.0.41, Python 3.15, PyUSB 1.3.1, libusb 1.0.30.)
3. USB network: the goggles are `192.168.60.2` and the host side must be
   `192.168.60.1`. The tool runs its privileged commands over this link. Check with
   `ping 192.168.60.2`. On Linux, `rndis_route` in
   [`n3_auto_root.sh`](../../tools/root/n3_auto_root.sh) shows the `ip` commands. On macOS the
   address was set automatically.
4. Root ADB for this boot. A stock unit has no `/data/dji/boot-adb.sh`, so set the props
   directly:
   `python3 tools/duml/exp_blackbox_rce.py --send --yes --cmd 'foo;setprop service.adb.root 1;setprop sys.usb.config none;sleep 1;setprop sys.usb.config rndis,mass_storage,bulk,acm,adb'`.
   It ends with `bulk IN 0x85: [Errno 5]`. That is expected, USB re-enumerates. Then
   `adb wait-for-device && adb shell id` shows `u:r:su:s0`. To re-root after each boot
   automatically, see [rescue `rearm`](../../tools/rescue/README.md).
5. Build into `tools/root/build/`: `tools/root/n3_selinux_build.sh --help`. Use
   `--target n3-0900` (or `--stock-ko`/`--vermagic`) for the archived target vermagic;
   `--target n3-1000` builds the `ab32056` modules and `--modules-only` skips dmslice/image
   for offline ABI checks. It needs
   LLVM `clang` and `llvm-readelf`, e2fsprogs (`mke2fs`, `debugfs`) and the
   [Android NDK](https://developer.android.com/ndk/downloads) for
   `aarch64-linux-android28-clang` (`CC_DEVICE`). (Tested on macOS: LLVM 23, e2fsprogs
   1.47.4, NDK r30.) Reading the vermagic from a live stock module needs the root ADB
   from step 4; the archived `kheaders.ko` vermagics are in
   [Phase 6 offline targets](phase6-offline-targets.md).

Run (`python3 tools/root/n3_selinux.py`):

| Command | Expected output |
|---|---|
| `status` | `dji_services: Enforcing`. The `adb su` line reads `Enforcing (su read denied)`, because `su` may not read the mode while enforcing. |
| `enable` | Asks once before the first writes (`--yes` skips it), then `SELinux: Permissive` |
| `disable` | `SELinux: Enforcing` |
| `restore` | `restored: vendor slice zeroed and verified, dmslice removed` (or `dmslice is not installed` when already absent; temporarily installs/removes the host helper from `--build` to inspect the slice) |

After a reboot the mode is Enforcing again. Run `enable` again (no new writes).

- **Policy:** `dji_domain` may `module_load` files labelled `system_file`
  (`plat_pub_versioned.cil:4207`). No writable path has that label. ext4 keeps the
  label on disk, and the kernel trusts it at mount. So a host-built ext4 image with
  `.ko` files labelled `u:object_r:system_file:s0` passes the check.
- **Block device:** the kernel has no loop driver, and `dm-linear` over a mounted
  partition fails `EBUSY`. The image goes into a 4 MiB slice at 124 MiB of the
  **inactive** vendor slot. This is the end of ext4 block group 0, free and all-zero on
  both slots (checked on raw images of `vendor` and `vendor_2`). `dji_domain` may open
  the block device and the device-mapper ioctls, so a `dm-linear` device maps the slice
  and is mounted read-only.
- **Module:** init runs `prepare_kernel_cred(NULL)`, `override_creds`, writes `0` or
  `1` to `/sys/fs/selinux/enforce`, then `revert_creds`. It returns `-ECANCELED`, so
  nothing stays loaded (`insmod` prints `Operation canceled`). Seen in `kmsg`:
  `enforcing=0 old_enforcing=1 ... res=1`, and `getenforce` returns Permissive in both
  `su` and `dji_services`. The kernel 5.4 module ABI needs
  `import_ns=VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver` for
  `kernel_write`.
- **Transport:** commands run as `dji_services` through a `busybox nc` shell started
  with one blackbox `19/31` call. Running the RCE per command next to `adb` lost USB
  frames.
- **Safety and limits:** `enable` writes two things, and both stay until `restore`.
  The dm-linear slice tool `n3_selinux_dmslice` (dmslice) goes into the active `/vendor` with the two-domain push
  (section 2), and `/vendor` is remounted read-only. The image goes into the inactive
  slot, only if the slice is all zero or already holds an image of this tool (ext4 label
  `n3_selinux`). `restore` zeroes only such a slice, checks the zeros, and deletes
  dmslice. Any other content is left alone. Permissive lasts until reboot. The tool never writes to `/system`. The
  tool opens a root shell with no password on TCP port 4444 for its own commands and
  stops it when the command ends. It is not bound to the USB link because the N3
  `0900` busybox `nc` lacks `-s`; Phase 2.1 documents this residual exposure and
  hardens cleanup ([hardening](n3-selinux-hardening.md)). `restore` inspects the
  slice even when dmslice is absent, and `disable` checks the host-built image
  SHA-256. Target profiles pin `ro.product.device`, `ro.build.version.incremental`,
  vermagic and transport; the mutable runtime `dji.prop.external_version` is
  only a mismatch warning (N3 `1000` live reports stale `01.00.09.00`, G3 live
  may lack it). `n3_selinux.py` verifies both built module vermagics for
  `enable`/`disable` before transport and again before load. N3 `0900` (RCE
  transport), N3 `1000` (`sys_perf` transport, 2026-12-23), N3 `1300`
  (`sys_perf` transport, 2026-12-24; `ab38448` modules), G3 `1600`
  (`sys_perf` transport, target `ab38460` modules, 2026-12-24) and G3 `1400`
  (`sys_perf` transport, target `ab32055` modules, slot-2 boot, 2026-12-24)
  are live-validated; N3 `1100` (`ab35808`) is prepared and pending live
  validation. A G3 `1600` SD-OS (Permissive) read-only
  audit and harmless `su`→`sys_perf` pivot succeeded live on 2026-12-23 (§6),
  the follow-up stock G3 `1600` **Enforcing** carrier audit (§7) live-verified
  the access matrix, `sys_perf` shell, two-domain `/vendor` flat write,
  inactive-vendor `dmslice` map and a G3-built GPL v2 `system_file` probe module
  load/unload (negative `system_data_file` load denied), and the 2026-12-24
  stock G3 `1600` runtime-permissive/LSM-wall session (§9) ran
  `status`/`enable`/`disable`/`restore` live and closed the Enforcing vs
  Permissive comparison; the 2026-12-24 G3 `1400` slot-2 audit/live
  `status`/`enable`/`disable`/`restore`/LSM-wall session (§10) closed the G3
  `1400` gap and returned to slot 1 ([Phase 6 offline targets](phase6-offline-targets.md)).
  The bootloader is encrypted, so it is not known whether a fallback boot to the
  inactive slot checks the vendor image. Run `restore` before a firmware update or
  factory reset.

## 5. Runtime surface, limits and follow-ups

See [Runtime SELinux permissive surface](runtime-permissive-surface.md) for the
evidence review, module ABI/tooling, G3 applicability, storage options and
validation plan. Key caveats:

- **Scope of permissive:** runtime permissive disables kernel SELinux enforcement
  only. It does not grant Linux capabilities, change DAC/ownership, seccomp or
  other active LSMs, or bypass userspace checks. SELinux policy allows and
  process capability sets are separate: the Phase 3 live audit measured
  `CapEff=CapPrm=CapBnd=0000003fffffffff`, no seccomp and shared namespaces for
  `su`, `dji_services`, `dji_glasses`, `dji_sys`, `dji_media_server` and
  `dji_blackbox` on stock N3 `0900`; under Permissive `su` gained `dmesg`,
  `/proc/iomem`, `/proc/modules`, `ptrace` read-only attach to `dji_glasses`,
  `kexec -c -l/-u` load/unload and a backed-up `panic` block write/restore, while
  `/proc/kallsyms` stayed 0 bytes and `/dev/mem` stayed `EPERM`/`/dev/fmem`
  `EINVAL` ([audit](n3-runtime-permissive-live-audit.md)). `mount --bind`
  returned `EINVAL` even under Permissive.
- **Raw block reads (PR #93/PR #92):** raw block **reads** are **LIVE** under PR
  #92 permissive on N3 `0900`/29024 (2026-12-22). During a PR #92 permissive
  session, the root ADB shell read all 26 dump targets and produced a complete
  ~7.3 GiB dump with matching host and device SHA-256 sums, recorded in the PR #93
  [n3_dump.sh](../../tools/root/n3_dump.sh) description (merged 2026-12-22 before
  PR #94). Phase 3 also read 512 B from `panic`/`vendor` under both Enforcing and
  Permissive in the `service.adb.root=1` root-ADB context (earlier reports of
  Enforcing denial may reflect a different root-entry/context and were not
  reproduced), and performed a backed-up 512-byte `su` block write/restore under
  Permissive ([audit](n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)).
  `n3_dump.sh` is read-only/dry-run by default and does not change SELinux state.
  Caveat: the final script was validated with mock adb after device disconnect
  before a final live rerun, while the capture method and dump were live.
- **N3 SD-OS evaluation:** the N3 SD-OS permissive evaluation
  (**LIVE**, SD-OS permissive boot with `androidboot.selinux=permissive`,
  2026-12-20, [N3 SD-OS permissive evaluation](../firmware/n3-sd-os-selinux-permissive.md),
  not the stock PR #92 runtime toggle) showed `dmesg`/`/proc/iomem` readable and a
  `su`-spawned process with full effective capabilities, but `/proc/kallsyms`
  still read 0 bytes, `/dev/mem` RAM reads still returned `EPERM` and no
  successful permissive reboot/kexec was recorded.
- **Module ABI:** PR #92 uses exported symbols (`prepare_kernel_cred`,
  `override_creds`, `revert_creds`, `filp_open`/`filp_close`/`kernel_write`) rather than a
  hardcoded `selinux_state` address, but the module is freestanding with
  hardcoded N3 `struct module` offsets, build-specific `vermagic`, a `license=MIT`
  `.modinfo`, and returns `-ECANCELED` so it never stays resident. Verified N3
  `0900` export tables (**STATIC**): `__ksymtab` has 5,410 non-GPL exports and
  `__ksymtab_gpl` has 4,707 GPL-only exports; `kallsyms_lookup_name` is present
  at `0xffffffc010147c68` in kallsyms but not exported, while `CONFIG_KPROBES=1`
  and GPL-only `register_kprobe` make kprobe-based symbol lookup feasible for a
  GPL-compatible module (**HYPOTHESIS** until built/tested); ftrace, tracefs,
  tracepoints and usbmon are not compiled in. `put_cred` is `static inline` in
  `include/linux/cred.h`; only non-GPL `__put_cred` is exported. Do not declare
  or call an extern `put_cred`; Phase 2.1 now reproduces the inline refcount
  semantics against the verified four-build `struct cred`/`usage` layout
  (`CONFIG_DEBUG_CREDENTIALS`/RANDSTRUCT absent) and calls `__put_cred` only on
  zero, with checked `kernel_write`/`filp_close` errors
  ([hardening](n3-selinux-hardening.md)). Future modules still need a matching
  build ABI, `CAP_SYS_MODULE` and the `module_load` path; GPL-only symbol exports
  cannot be assumed for a non-GPL module. G3 `1600` production exports (5,418/4,707) and G3 `1400`/`1600`
  `Image_k2` exports (identical PREL32 2,372/2,309) are now verified
  ([kernel export matrix](kernel-export-matrix.md)).
- **SELinux disable and writable hooks:** `CONFIG_SECURITY_SELINUX_DISABLE=1`
  and `CONFIG_SECURITY_WRITABLE_HOOKS=1` are set on all four builds, but
  post-policy `selinux_disable` returns `-EINVAL` because `security_load_policy`
  marks `selinux_state[3]=1`; `selinux_hooks` sits outside `.ro_after_init`.
  Details and symbol addresses are in
  [DJI kernel subsystems](dji-kernel-subsystems.md).
- **`kheaders.ko`:** present in the archived N3 `0112`–`1000` and G3
  `0029`–`1600` trees, with a build-specific vermagic (G3 `1600` uses commit
  `g4d0cc6697013-ab38460`, not the `0900`/`1400` commit). Its embedded archive
  provides that build's headers, `autoconf.h` and `utsrelease.h` (including
  `include/linux/module.h`) but no `Module.symvers`; it is itself a loadable
  module. A real-header build chain from each `kheaders.ko` reproduces
  `struct module` `0x380`/`init` `0x188`/`exit` `0x330` and target vermagic
  ([kernel module build chain](kernel-module-build-chain.md)). The archived builds' embedded configs show no
  `CONFIG_MODULE_SIG_FORCE`/`CONFIG_MODULE_SIG`/`CONFIG_MODVERSIONS`; module
  loading still requires `CAP_SYS_MODULE`, the SELinux `module_load`/path and
  matching vermagic/ABI. G3 `1600` loader/`module_load` behavior was
  live-validated with a GPL v2 probe module from a labelled ext4 slice on
  2026-12-23 ([Phase 6 §7](phase6-offline-targets.md)), and the G3 `1600`
  runtime-permissive one-shot toggle was live-validated on 2026-12-24
  ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)),
  and the G3 `1400` target `ab32055` one-shot toggle was live-validated on
  2026-12-24 ([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
  The inspected
  embedded configs also have `CONFIG_KPROBES=1` and `CONFIG_DEBUG_FS=1`, no
  `CONFIG_SECURITY_YAMA`, and no `CONFIG_STRICT_DEVMEM`/`CONFIG_IO_STRICT_DEVMEM`
  (N3 `0900` has `CONFIG_DJI_STRICT_MEM=1` and `CONFIG_DEVMEM_ADDR_LIMIT=1`;
  G3 `1400`/`1600` have `CONFIG_DJI_STRICT_MEM=1` without
  `CONFIG_DEVMEM_ADDR_LIMIT`). See the new page for the per-build table.
- **G3 applicability:** G3 `1400`/`1600` share the `5.4.123-rt59` line and the
  platform `dji_domain` → `system_file_28_0` `module_load` allow, and `su` can
  write `/blackbox` (`system_data_file`) at the CIL level; `sys_perf_monitor`
  still contains the static tar sink. On 2026-12-23 the `su`→`sys_perf`→
  `dji_services` pivot was live-validated on G3 `1600` SD-OS (Permissive) and
  stock **Enforcing**, including the two-domain `/vendor` write, `dmslice` map
  and a G3-built GPL v2 `system_file` probe module load/unload (§7 of
  [Phase 6 offline targets](phase6-offline-targets.md)). Live `su` read
  `/proc/mounts`/`/proc/self/mountinfo` in that stock Enforcing boot (despite no
  direct `proc_mounts` allow in the inspected CIL) but was denied
  `/proc/kallsyms`/`/proc/iomem`/`/proc/version`/`/proc/uptime`/`/proc/modules`/
  `/proc/swaps`, `dmesg` and selinuxfs. `19/31` is closed on G3; live
  `n3_selinux.py` now enables both `g3-1600` and `g3-1400` after the 2026-12-24
  runtime toggle/LSM-wall validations (Phase 6 §9/§10); runtime
  `dji.prop.external_version` is absent on live G3 `1400`/`1600` and is only a
  warning. The G3 `1600` and slot-2 `1400` LSM walls were **LIVE**-separated
  from PID namespaces on 2026-12-24: under runtime Permissive `su` saw
  `dji_services` PIDs/`/proc`, got `shmget(0xDA000000)`, connected to 8/8
  `@/duss/mb/*` sockets, completed read-only ptrace, passed the non-restart
  `CAP_SYS_BOOT` probe and opened `p3`/`p16` rw, while capabilities/namespaces
  stayed unchanged and `/proc/kallsyms` stayed 0 bytes ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
  [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
- **Persistence and security:** the mode is volatile until reboot, but `dmslice`
  in active `/vendor` and the 4 MiB image in the inactive vendor slot remain on
  disk until `restore`; slot fallback/crash-counter behavior is unknown. Phase
  2.1/2.2 hardening makes `restore` always inspect and zero only its own
  labelled slice, clean the staged image and remove dmslice in a `finally`
  cleanup; when dmslice is already absent it temporarily installs the
  host-built helper from `--build` to inspect the slice, removes it again and
  reports `dmslice is not installed`. That path was live-validated on stock N3
  Enforcing, including simulated partial-cleanup recovery ([n3_selinux
  hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)).
  Run `restore` before OTA/factory reset; never write `/system`; PRAK/TBIE/efuse/RPMB and
  TrustZone/OP-TEE boundaries are unchanged. The unauthenticated TCP 4444 root
  shell is bound to all interfaces and can outlive a crashed host run; live runs
  verified the port closed after each command.
- **PR #92 review follow-ups:** the module credential reference leak,
  `dmslice` mount-check fail-open/path-string comparison, buffer alignment and
  unvalidated numeric arguments, looser Python slot detection and `ls`-substring
  install check, remote stderr not captured over `nc -e`, and silent
  `remount,ro` failure were confirmed in static review and are addressed in
  Phase 2.1 ([n3_selinux hardening](n3-selinux-hardening.md)); TCP 4444 remains
  an all-interface root listener because busybox `nc` lacks `-s`. Phase 2.2
  live-validated the hardened flow on stock N3 `0900` Enforcing: full
  `status`/`enable`/`disable`/`restore`, `dmslice` mountinfo/`BLKGETSIZE64` and
  mounted-device refusal as `dji_services`, ext4-image `module_load`, a
  resident GPL v2 no-op load/unload, and negative non-`system_file` loads
  (`permissive=0` AVCs). Spare-microSD, `panic` and vold/USB validation remain
  pending; G3 `1600` stock Enforcing carrier and probe module loading were
  live-validated on 2026-12-23, the G3 `1600` runtime-permissive toggle/LSM-wall
  comparison on 2026-12-24, and the G3 `1400` slot-2 audit/toggle/LSM-wall
  comparison + slot-1 return on 2026-12-24 ([Phase 6 offline targets §7](phase6-offline-targets.md),
  [§9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
  [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).

**Phase 2.2 stock validation (LIVE, N3 `0900`/29024 Enforcing, 2026-12-22):**
after removing the persistent SD-OS autoboot carrier, the full hardened flow
ran from `dji_services`: `status` returned `dji_services: Enforcing`, `adb su:
Enforcing (su read denied)`, `dmslice: absent`; `enable` installed dmslice and
the 4 MiB image in the inactive `vendor_2`-pair slice (`mmcblk0p15`), loaded the
permissive module and returned `SELinux: Permissive`; `disable` returned
`SELinux: Enforcing`; `restore` zeroed/verified the slice, removed dmslice and
left `/vendor` `ro` (the absent-dmslice path was found broken live and fixed to
temporarily install/remove the host helper from `--build`). A resident GPL v2
no-op module loaded/unloaded cleanly from the `system_file`-labelled ext4
carrier under Enforcing, while the same module was denied `module_load` from
tmpfs (`dji_services_tmpfs`) and `/data/local/odji` (`system_data_file`). See
[n3_selinux hardening §6.2](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22).

**Phase 6 stock validation (LIVE, N3 `1000`/32056 Enforcing, 2026-12-23):**
`n3_selinux.py --target n3-1000 status/enable/disable/restore` ran end to end
through the `sys_perf_monitor` 16-hook transport and loopback `adb forward`
without `19/31`: shell `uid=0 u:r:dji_services:s0` with
`CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`, `Seccomp=0`;
`status` reported `Enforcing`/`dmslice: absent`; `enable` installed dmslice
(md5 `a912df79…`) and the 4 MiB `n3_selinux` image in inactive `mmcblk0p16`
at 124 MiB (SHA-256 `e5514f76…`) and returned `SELinux: Permissive`; `disable`
returned `SELinux: Enforcing`; `restore` zeroed/verified the slice
(`bb9f8df6…`) and removed dmslice, returning p16 to its pre-run raw SHA-256
`0bf9703e…` and `/vendor` to `ro` (14 entries). Cleanup removed all hooks,
listener, host forward and staging; no `/system` writes. Live identity was
device `e3t_zv300`/build `32056` with stale `dji.prop.external_version=01.00.09.00`,
which drove the immutable device/build target-selection fix
([Phase 6 §8](phase6-offline-targets.md#8-n3-1000-live-validation-2026-12-23)).

## 6. Runtime Permissive via an init Policy Load

**LIVE** on one N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`, stock Enforcing), 2026-12-28. Tool:
[`tools/root/n3_selinux_policy.py`](../../tools/root/n3_selinux_policy.py) `status|enable|disable`.

An alternative to [section 4](#4-runtime-permissive-via-a-labelled-module) that works from the root
ADB shell alone. It needs no kernel module, `dji_services` shell, USB network or TCP listener, and
writes no partition image or `/vendor` file.

Prerequisites: root ADB for this boot (section 4, step 4), and `cc` with libsepol on the host
(Debian: `gcc`, `libsepol-dev`). Tested from Linux only.

- **Policy (STATIC, `plat_sepolicy.cil`):** `su` may set `ctl_default_prop` (line 10832), and
  `ctl.loadrc` has no context of its own, so it falls under `ctl.` → `ctl_default_prop`. `init` may
  write selinuxfs (line 8912) and `load_policy` (line 8929).
- **Extended policy:** the host pulls the unit's own `/vendor/etc/selinux/precompiled_sepolicy` and
  adds three rules with libsepol: `su kernel:security setenforce`, `su selinuxfs:file { open read
  write getattr }` and `su selinuxfs:dir { search read open getattr }`. Nothing is removed.
- **Load:** the policy and a small rc are staged in `/data/local/tmp/odji_selinux`, mode `600`,
  because init skips rc files that group or others may write. `ctl.loadrc` makes init parse the rc,
  and its property action runs `copy <policy> /sys/fs/selinux/load`. The staged directory is then deleted
  (an empty `/data/local/tmp` can remain).
- **Switch:** `setenforce 0` as `su`. The kernel log shows `policyload notice` and then
  `setenforce notice (enforcing=0)`.
- **`disable`:** `setenforce 1`, then the same load with the unmodified stock policy. After it `su` is
  denied `/sys/fs/selinux/enforce` and `/proc/modules` again.

| Command | Expected output |
|---|---|
| `status` | `SELinux: Enforcing (su read denied)` on a stock boot |
| `enable` | `SELinux: Permissive` |
| `disable` | `SELinux: Enforcing (su read denied)` |

Run from a fresh boot: `su` was refused `setenforce 0`, then `enable`, `disable` and `enable` gave the
output above. Policy and mode live in RAM: after a reboot from permissive the unit was Enforcing
again, with the `su` denials back. The parsed rc action also stays in init until
the reboot; without the staged file it does nothing.

Limits: one unit, with unrelated mod files in `/vendor` and the stock policy files. The tool refuses
every build except `29024`. N3 `1000` ships a byte-identical policy
([target profiles](../../tools/root/target_profiles.py)), so the method should apply there
(**HYPOTHESIS**, not run). N3 `1100`/`1300` and G3 were not checked. The
[limits of permissive](#5-runtime-surface-limits-and-follow-ups) are the same as for the module.
