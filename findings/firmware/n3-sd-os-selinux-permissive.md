# N3 SD-card OS: SELinux permissive (`enforce=0`) evaluation

**Date:** 2026-12-20

**Device:** Goggles N3 `e3t_zv300`, `ZV300 01.00.0900`, build `29024`, kernel
`5.4.123-rt59-g9f5c230d0af7-ab29024`

**Method:** LIVE device test on the SD-card OS build; read-only/volatile device
probes only. No flash, OTP, efuse, RPMB, TX/PA/TXDFE or TZASC-protected reads.

## 1. Question and result

Does a permissive SD-card OS (`androidboot.selinux=permissive`, no `enforcing=1`,
`/sys/fs/selinux/enforce=0`) help close the remaining N3 decompilation gaps?

**No.** Permissive mode removes the AP userspace SELinux restrictions that remained
on the SD OS (proc/sysfs/debugfs/pstore access, full `/data`/`/cache`/`/blackbox`
read access, and capability checks such as `sys_boot`/`sys_module`/`syslog`), but it
does not change the remaining blockers:

| Blocker | Permissive result |
|---|---|
| AP boot chain inner-layer encryption (`boot0/1`, `normal`, `tos`, AP `scp`) | No change; key/decryption remains in LK/TZOS/secure world. No new key/plaintext in newly readable AP files. `/dev/mem` System RAM is still `EPERM`; `/dev/fmem` remains read-only. |
| N3-generation TBIE key (`ss_dsp0/1.fw`, `djita.ta`, `teeta.ta`) | No change; fw_util TA/OP-TEE behavior is identical under permissive mode; `/data/tee` is empty; no keyrepo image or TBIE key exists in the newly readable paths; debugfs/tzlog/ccree expose no key material. |
| Sparrow2 BootROM/mask-ROM | No change; no SWD/JTAG capability is added. TRACE32 remains blocked by host-side login/licence. |
| CEVA-X DSP decoder (`.cells`) | No change; AP SELinux has no effect on the missing CEVA-X opcode/operand families or TRACE32 CEVA-X front-end. |
| Frida/dynamic (out of scope) | Permissive removes AP-side SELinux blocks for ptrace/execmem/capability-restricted tools; this helps AP-userland dynamic analysis only, not secure-world/DSP coverage. |

## 2. Boot verification

The permissive payload (`/tmp/opencode/n3-debug/permissive-bundle/out`) uses the
same Image (`499e8c61c4f39e73d4f3bad86fe5ef0fc029aee701cbaacf8066c0f69b951e62`),
rootfs and `sdsvc.x` as the enforcing SD OS, with only the bootargs/DTB changed
(`androidboot.selinux=permissive`; `enforcing=1` omitted). It was staged to SD
N3ROOT `.n3-boot` while on stock boot and booted via the one-shot manual `kexec`
flow.

Verified on the booted permissive OS (LIVE):

- `getenforce` -> `Permissive`
- `/sys/fs/selinux/enforce` -> `0`
- `getprop ro.boot.selinux` -> `permissive`
- `/proc/cmdline` contains `androidboot.selinux=permissive`, no `enforcing=1`
- shell context remains `u:r:su:s0`; boot ID
  `758ef014-e923-4ca7-b3de-e32118886112`
- kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`, build `29024`

The enforcing comparison was the same SD OS built with `enforcing=1` and
`androidboot.selinux=enforcing`; under enforcing, `getenforce` and
`/sys/fs/selinux/enforce` were denied to `u:r:su:s0`, as were `/proc/iomem`,
`/proc/modules`, `dmesg`, `/sys/kernel/debug`, `/sys/fs/pstore` and several
`/data`/`/cache` paths.

## 3. What permissive mode exposed (AP-side only)

Newly readable/allowed under permissive mode (all LIVE):

- **`/proc/iomem`** (2,762 B): System RAM `0x00000000..0x3b9fffff`; crash kernel
  `0x00200000..0x00dfffff`; kernel code `0x05080000..0x05eaffff`; kernel data
  `0x05f40000..0x06cf4fff`; reserved windows `0x1e400000..0x1edfffff`,
  `0x1eeff000..0x1fdfffff`, `0x1fee1000..0x3b9fffff`; peripheral MMIO ranges.
- **`/proc/modules`** (1,397 B, 25 modules): audio/Bluetooth/codec/`icc_chnl`/DSP
  modules including `ask_dsp_driver`.
- **`dmesg`/`/dev/kmsg`** and **`/sys/fs/pstore`**: pstore contains
  `console-ramoops-0` (20,837 B) and `dmesg-ramoops-0` (209,613 B) from an earlier
  probe2 panic, not key material. AVC denials are logged with `permissive=1`
  (counts by sender context in the sampled log, including duplicated
  `logd.auditd` lines: su 109, ueventd 27, vendor_init 15, kernel 6, init 2,
  dji_services 2), mostly label/relabel and proc/sysfs read denials.
- **`/sys/kernel/debug`** (debugfs already mounted): 51 top-level entries including
  `ccree/f811a000.dx_cc44p/{version,regs,coherent}`, `dynamic_debug/control`,
  `dma_buf/bufinfo`, `kprobes/{list,enabled,blacklist}`, `kmemleak`,
  `dji_breakpoint`, `dji_lcdc_debug`, `boot_reason`, `error_injection`, `ion`.
  There is no `tracing` directory and no `/sys/kernel/debug/optee` or `tee`;
  `mount -t tracefs` fails with `ENODEV`.
- **securityfs**: active LSMs are `capability,selinux` only; no lockdown state
  file. Bootargs mention other LSMs, but only these two are active.
- **Filesystem access**: full `/`, `/dev`, `/system`, `/vendor`, `/data`,
  `/cache`, `/blackbox`, `/cali`, `/factory_data`, `/data/tee`,
  `/blackbox/upgrade/*`, `/system/bin/*.sh`.
  - `/data/tee` is empty; `/blackbox/upgrade/{part_a,part_b,debugimgs}` are empty.
  - `/cache` contains only `upgrade_info` and `upgrade_info_temp` (128 B each);
    no trigger files.
  - `/data/upgrade` contains `device_info.json`, `unsignimgs/temp_0000.xml` and
    `zv300/zv300.cfg.sig` (signed-only config).
  - `/factory_data` contains `device.p12` (device identity bundle), camera and
    board IDs; `/cali` contains SDR/wireless calibration. No keyrepo or TBIE key
    material was found in `/system`, `/vendor`, `/data`, `/cache`, `/blackbox`,
    `/factory_data` or `/cali`.
  - `/vendor/ta` still contains only the encrypted `djita.ta` and `teeta.ta`;
    `/vendor/public_key/*` are public keys. `/system/bin/keyrepo_upgrade.sh`
    only accepts an external keyrepo image via `amt_util_factory keyrepo update_key`;
    no such image exists on the unit.
- **`/dev/tzlog`** (readable): 319 B OP-TEE 3.2.0 boot banner + anti-rollback
  line + `Switching off console`; a later read after a TA error returned EOF/0.
- **`/sys/kernel/debug/ccree/f811a000.dx_cc44p`**: host registers only
  (`SIGNATURE=0xdcc71200`, `VERSION=0xef840015`); the driver debugfs source
  (`cc_debugfs.c`) exposes no key registers.
- **Capabilities**: SELinux capability restrictions that excluded
  `sys_boot`/`sys_module`/`syslog` from `su` are no longer enforced. `dmesg` and
  `reboot`/`kexec` work. `modules_disabled=0`, and shipped `.ko` files are
  unsigned and loaded at boot, so an unsigned module is a possible AP
  normal-world instrumentation route (not tested with a custom module); it runs
  at EL1 normal world only and does not bypass TrustZone/TZASC.

## 4. What permissive mode did not change

- **`/dev/mem`**: opens O_RDONLY/O_RDWR but `pread`/`mmap` of System RAM returns
  `EPERM` in both enforcing and permissive mode. This is not SELinux: the
  embedded configs carry `CONFIG_DJI_STRICT_MEM=1` on both families and N3
  `0900` also sets `CONFIG_DEVMEM_ADDR_LIMIT=1`; `CONFIG_STRICT_DEVMEM` and
  `IO_STRICT_DEVMEM` are absent ([runtime permissive
  surface](../root-and-security/runtime-permissive-surface.md)). No
  physical-RAM write primitive.
- **`/dev/fmem`**: read works (already readable under enforcing `su`); write
  returns `EINVAL` (no write handler), `mmap` returns `ENODEV`. `/proc/kcore` and
  `/dev/kmem` are absent. `/proc/kallsyms` is 0 bytes (empty) even permissive;
  offline Image symbol decoding is unchanged.
- **Device access**: many device nodes were already reachable under enforcing
  because the SD OS labels them fallback `u:object_r:device:s0` and `su` has
  generic `device`/`kmem_device`/`kmsg_device` allows (`/dev/tee0`,
  `/dev/teepriv0`, `/dev/tzasc`, `/dev/tzlog`, `/dev/fmem`, `/dev/mem`,
  `/dev/kmsg`, `/dev/dsp_core0`, `/dev/dsp_core1`, `/dev/unrd`). Opening
  `/dev/watchdog` works when `watchdogd` is stopped (11 s timeout); this is not
  a permissive-specific gain.
- **SD OS environment difference (not SELinux)**: the SD OS loads
  `ask_dsp_driver`/`icc_chnl` and therefore creates `/dev/dsp_core0` and
  `/dev/dsp_core1`; the earlier stock live TA test reported no `/dev/dsp_core*`.
  These are AP-side eagle DSP devices, not a CEVA-X decoder or Sparrow2 SWD/JTAG
  path. Direct TA command 1 (`fw_util_load`) remains unsafe and was not repeated.
- **TZASC/secure memory**: `dmesg` shows `f5f00000.tzasc` configured with one
  filter and nine regions per port (ports 0–6), limit values `0x20000000`,
  `0x43e00000`, `0x00000000`, `0xffffffc0`. Protected regions (`sec_rsv@3ba00000`,
  `icc_rsv_mem@3bc00000`, `dsp@3be00000`, `atf@3ee00000`, `tzos@3f000000`) remain
  outside normal-world access; no protected reads were made.
- **OP-TEE/TBIE**: TA tests under permissive mode are unchanged from the earlier
  stock deep dive (`zv300-post-closeout-deep-dives.md` §3.3):
  - signed-only `zv300.cfg.sig` (`-n 0000 -c 0000`) verifies/decrypts to 2,752 B
    XML;
  - `djita.ta` without `-c` returns rc 0 with a 202,680-byte all-zero output
    (SHA-256 `f2059547b41723239b5c633a122ca6b074e6e7b4de9678ffef4ea75bb8e672cc`,
    equal to the hash of 202,680 zero bytes);
  - `djita.ta -c TZTA` and `teeta.ta -c TZTA` fail with rc 255 and
    `fw_util_verify_update failed` (TEEC `0xffff000a` NOT_SUPPORTED in the
    traced run).
  - No keyrepo image, keyrepo pack or TBIE key was found.

## 5. Device state and safety

- No flash/OTP/efuse/RPMB/TX/TZASC-protected read or write was performed.
- Permissive boot was reached by going back to stock (build 29024 verified) and
  booting the staged SD payload via one-shot `kexec`; a reboot returns to stock.
- Scratch helper binaries under `/data/dji/n3_*` and temporary securityfs/tracefs
  mount points were removed after testing. The unit was left booted in the
  permissive SD-card OS at the end of the test.
- No vendor binaries, keys or decrypted firmware were committed to the repository.

Evidence (scratch): `/home/lenny/.opendji-safe/zv300/permissive_eval_20261220/`
(`enforcing_baseline.txt`, `permissive_boot_verify.txt`,
`permissive_snapshot.txt`, `permissive_sec_debug.txt`,
`permissive_dev_debugfs.txt`, `permissive_fs_roots.txt`,
`permissive_fs_search.txt`, `permissive_scripts_tee.txt`,
`permissive_tee_tests.txt`, `permissive_mem_device_tests.txt`,
`permissive_tz_dmesg.txt`, `permissive_tzlog_tracefs.txt`,
`permissive_debugfs_labels.txt`, `permissive_misc_debug.txt`,
`permissive_su_avc_sample.txt`, `pstore_console-ramoops-0.txt`,
`pstore_dmesg-ramoops-0.txt`, `stage_permissive_eval.log`,
`manual_boot_permissive_eval.log`, `final_cleanup.txt`, `report.md`).
