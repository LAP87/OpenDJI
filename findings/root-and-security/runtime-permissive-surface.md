# Runtime SELinux permissive surface

Synthesis of what the N3 runtime permissive module does and does not expose, its
kernel-module ABI requirements, Goggles 3 applicability, storage alternatives,
safety limits and PR #92 review follow-ups. The tool and its live N3 scope are in
[SELinux runtime permissive](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module).

| Field | Value |
|---|---|
| Devices / builds | N3 `e3t_zv300`, fw `01.00.0900`, build `29024` (live tool target); N3 fw `01.00.1000`, build `32056`; G3 `e3t_zv902`, fw `01.00.1400`, build `32055` and fw `01.00.1600`, build `38460`; G3 `1500`/`35808` not verified |
| Date | 2026-12-22 |
| Method | Review of PR #92 (`971e737`) code and existing findings; static inspection of extracted firmware trees (`kheaders.ko` embedded headers/config, CIL policy, file contexts, init/build files); offline reading of saved logs from a separate N3 SD-OS permissive evaluation (2026-12-20). No new hardware runs. |
| Source | Repository at `docs/selinux-permissive-followup`; extracted firmware and saved logs are local research artifacts, not committed here. |
| Limitations | Live measurements are cited from the repository; saved SD-OS logs use a different boot configuration (`androidboot.selinux=permissive` in an SD-card OS) and are **REPLAY** evidence, not the PR #92 runtime toggle. G3 module loading and permissive operation are untested. |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence):
**LIVE**, **REPLAY**, **STATIC**, **EXTERNAL**, **HYPOTHESIS**, **DISPROVEN**,
**SUPERSEDED**.

## 1. What runtime permissive changes and what it does not

**LIVE** on N3 `0900`/`29024` (2026-12-21): a one-shot kernel module writes `0` or `1`
to `/sys/fs/selinux/enforce`, then returns `-ECANCELED` so it does not stay loaded.
The mode lives in RAM and a reboot restores Enforcing. See
[selinux-and-injection](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module).

| Layer | Effect of runtime permissive | Evidence |
|---|---|---|
| SELinux LSM hooks | SELinux denials no longer block; denials may still be logged (`permissive=1`) | **LIVE** N3 `0900` tool; **REPLAY** saved N3 SD-OS evaluation |
| Linux capabilities | Unchanged. Kernel capability checks still require the bit in `CapEff`/`CapPrm`/`CapBnd`; SELinux policy `allow ... capability` is a separate gate that permissive stops enforcing | **STATIC** CIL (`plat_sepolicy.cil:5540,10722`; `plat_pub_versioned.cil:4090,7892`); **REPLAY** saved SD-OS `CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`, `Seccomp=0`, `kptr_restrict=0`, `dmesg_restrict=0` |
| DAC / ownership / mount state | Unchanged. uid 0 operations still depend on effective capabilities and filesystem mode/mount flags; permissive does not make a read-only or noexec mount writable/executable | **STATIC** kernel semantics; saved **REPLAY** logs include SELinux-mediated denies on `/tmp` and `/data/local/tmp` that permissive lifts only at the SELinux layer; a non-SELinux `/data/local/tmp` permission denial also appears on the SD-OS boot |
| seccomp and other LSMs | Unchanged. `CONFIG_SECCOMP_FILTER=1`; permissive only alters the SELinux LSM. Other active LSMs/hooks, if any, still apply | **STATIC** embedded `autoconf.h` (N3 `0900`/`1000`, G3 `1400`/`1600`); **REPLAY** SD-OS `securityfs/lsm` lists only `capability,selinux` active (bootargs name more but not active) |
| Userspace checks | Unchanged. Components that make their own permission checks or rely on labels/vold/init state can still refuse; test each surface | **REPLAY** saved SD-OS permissive logs: `runcon` context change was still denied and `setprop sys.powerctl` failed even though kernel SELinux was permissive; vold/property/init paths must be tested individually |

On N3 the SELinux policy grants `dji_domain` the `sys_boot`, `sys_module`,
`sys_rawio`, `sys_ptrace`, `sys_admin` and related capability allows, while
`su` lacks `sys_boot`, `sys_module` and `syslog` in its policy allow rule.
`dji_services` already passed a load-only `kexec` gate under Enforcing
(**LIVE**, 2026-12-18, see [n3-sd-card-os](../firmware/n3-sd-card-os.md#port-delta-and-blockers)),
which shows the `dji_services` capability/policy path, not a `su` capability set.
Permissive can remove the SELinux half of a denial but cannot add a missing
process capability, change DAC, or change namespace/LSM rules.

**Saved SD-OS permissive evaluation (branch `research/zv300-decompilation-v2`,
2026-12-20; **REPLAY**, not the PR #92 stock toggle).** The separate N3 SD-card OS
was booted via the one-shot manual `kexec` flow with `androidboot.selinux=permissive`;
`getenforce` returned `Permissive`, `/sys/fs/selinux/enforce` was `0`, shell context
stayed `u:r:su:s0`, and `/proc/iomem`, `/proc/modules`, `dmesg`, debugfs and
`/sys/fs/pstore` became readable. Debugfs exposed `kprobes/{list,enabled,blacklist}`,
`dji_lcdc_debug`, `dma_buf`, `ion`, `ccree` host registers and `dynamic_debug`, but
no `tracing` directory; mounting `tracefs` failed with `ENODEV`. `/sys/fs/pstore`
held `console-ramoops-0` and `dmesg-ramoops-0` from an earlier panic.
`/proc/kallsyms` was still 0 bytes, `/dev/mem` System-RAM reads remained `EPERM`
(`CONFIG_STRICT_DEVMEM`), `/dev/fmem` stayed read-only, and `/proc/kcore` was absent.
`modules_disabled=0`; shipped `.ko` files are unsigned and loaded at boot, but a
custom module was not tested. Userspace checks still denied `runcon` and
`setprop sys.powerctl`. These observations refine the stock-runtime hypotheses
below; they are not a substitute for testing the PR #92 runtime toggle on stock
`0900`.

## 2. Surface audit: verified versus hypotheses

| Claim / surface | Status | Evidence and scope | Test that would settle it |
|---|---|---|---|
| `su:s0` gets `reboot`/`kexec` under permissive | **HYPOTHESIS** | `su` has no SELinux `sys_boot` allow; `dji_domain` does. The saved N3 SD-OS permissive evaluation (**REPLAY**, 2026-12-20) shows a `su`-spawned process with full effective capabilities (`CapEff=0x3fffffffff`), but its raw logs do not record a successful reboot/kexec in the permissive boot. In the PR #92 stock configuration, `su`'s effective capability set is unmeasured. | After `n3_selinux.py enable`, run `grep Cap /proc/self/status` as `su`; check `kexec_load_disabled`; on a bench unit with backup/rescue, test `kexec -c -l` then unload, and only then a controlled `kexec -e`/reboot. |
| `su:s0` gets `/dev/block` writes | **HYPOTHESIS** | Under Enforcing, N3 `su` is denied `block_device:blk_file write` (`avc: denied { write } on mmcblk0p2`, `-13`; [safe-restore README](../../tools/safe-restore/README.md#write-transport-selinux-su-cannot-open-block-devices), [rescue-matrix](rescue-matrix.md#0-standing-safety-procedure-before-any-rw-experiment)). That is a SELinux denial, so permissive removes that specific hook failure, but DAC/mount/other checks and the `su` capability set are not established. The recovery workflow uses `dji_services` for writes; keep the safety gates. | After `enable`, verify `CapEff`/`CapPrm`; write only to a backed-up non-critical target (for example the `panic` partition after `safe_restore.py backup`, never active slots) and record return code and `dmesg`/AVC. |
| `su:s0` gets `dmesg`, `/proc/kallsyms`, `/proc/iomem` | **HYPOTHESIS** (partially **DISPROVEN** in the saved SD-OS condition) | Under Enforcing, N3 `su` is denied `/proc/iomem`, `/proc/kallsyms`, `/proc/version`; G3 `su` is denied `dmesg`/`klogctl`, `/proc/iomem`, `/proc/kallsyms` and `getenforce` (**LIVE** [n3-sd-card-os](../firmware/n3-sd-card-os.md#what-the-n3-provides-live-build-29024), [sparrow2-g3-live-surface-scan](../sdr/sparrow2-g3-live-surface-scan.md#5-security-posture-production-unit-root-su-domain)). The saved N3 SD-OS permissive logs (**REPLAY**) show `dmesg`, `/proc/iomem` and `/proc/modules` readable and `kptr_restrict=0`, `dmesg_restrict=0`, but `/proc/kallsyms` remained 0 bytes; `/dev/mem` System-RAM reads still failed, `/dev/fmem` was read-only and `/proc/kcore` was absent. This is not the PR #92 stock runtime toggle. | After `enable`, read `/proc/sys/kernel/{kptr_restrict,dmesg_restrict}`, `dmesg`, `/proc/iomem`, `/proc/kallsyms`, `/proc/modules`; capture `wc -c` and `CapEff`; repeat in `dji_services` for comparison. Do not assume kallsyms is readable. |
| `su:s0` gets `ptrace` (`gdbserver`/`strace`) | **HYPOTHESIS** | Under Enforcing, `dji_services` ptrace is restricted to `crash_dump` ([selinux-and-injection](selinux-and-injection.md#3-injection-paths--closedscoped-leads)); the self-helper notes `su` is denied ptrace on N3 ([n3-duss-event-self-helper](n3-duss-event-self-helper.md)). Permissive removes the SELinux check only; `CAP_SYS_PTRACE`, dumpability, Yama/other LSM, and `/proc` visibility still matter. | After `enable`, run `strace`/`gdbserver` on a scratch same-uid process and on `dji_sys`; inspect `CapEff`, `TracerPid`, `/proc/sys/kernel/yama/ptrace_scope` (if present), and LSM list. |
| A loaded `.ko` can use `ioremap`/`memremap` and `kallsyms_lookup_name` to inspect `/dev/unrd`, OP-TEE/SCMI (`scmi_shmem@fffef200`) and hidden LSM hooks | **HYPOTHESIS** | No repository evidence of such a module or those reads. PR #92 proves one freestanding module can load on N3 `0900` through the labelled-ext4 image and resolve its six specific symbols (`prepare_kernel_cred`, `override_creds`, `revert_creds`, `filp_open`, `filp_close`, `kernel_write`); it does not establish `kallsyms_lookup_name` availability to an MIT-licensed module, other symbols, or access to encrypted driver internals. SCMI mailbox `scmi_shmem@fffef200` is recorded on G3 (**LIVE** [sparrow2-g3-live-surface-scan](../sdr/sparrow2-g3-live-surface-scan.md#3-host-soc-inventory-the-goggle-main-board-not-the-radio-die)); `/dev/unrd` and OP-TEE/TZASC remain as documented. Secure-world/EL3 boundaries are not changed by AP SELinux. | Verify symbol export type and `Module.symvers`/headers for the target build; build a GPL-compatible or otherwise valid test module with exact vermagic and struct layout; load it, confirm return values/dmesg, and compare `/dev/unrd`/SCMI/OP-TEE reads without touching secure devices. |
| `/dev/mem` is a permissive shortcut | **DISPROVEN** | N3 `/dev/mem` System-RAM reads return `EPERM` even as root; `/dev/fmem` is read-only (`EINVAL` on write); `/proc/kcore` and `/dev/kmem` are absent ([n3-sd-card-os](../firmware/n3-sd-card-os.md), [sparrow2-maskrom-and-bootrom](../sdr/sparrow2-maskrom-and-bootrom.md#what-is-readable)). Saved N3 SD-OS permissive logs (**REPLAY**) show `/dev/mem` RAM still `EPERM`. | Read-only confirmation under PR #92 after `enable`; no new write primitive is expected. |
| Privileged hardware limits are bypassed | **DISPROVEN** | Boot chain packages use `PRAK` RSA-3072/TBIE and an inner efuse-keyed layer; RPMB is write-once; `/system` is dm-verity `restart_on_corruption`; Secure world/TZASC/OP-TEE and radio-die BootROM/mask ROM are separate from AP SELinux. See [lk-boot-and-slot-fallback](lk-boot-and-slot-fallback.md), [crypto-and-containers](crypto-and-containers.md), [rescue-matrix](rescue-matrix.md). Saved SD-OS permissive logs (**REPLAY**) likewise report no key material and unchanged TA/TZASC behavior. | No AP software test is expected to change these boundaries. |

## 3. Kernel-module ABI and tooling

### 3.1 PR #92 module pattern

Source: [n3_selinux_mod.c](../../tools/root/n3_selinux_mod.c), [n3_selinux_build.sh](../../tools/root/n3_selinux_build.sh), [n3_selinux.py](../../tools/root/n3_selinux.py).

| Aspect | Implementation / limit | Evidence |
|---|---|---|
| Build | Freestanding object: no kernel headers, no libc, `-ffreestanding -fno-pic -mgeneral-regs-only -ffixed-x18`, etc.; requires a `--vermagic` string or `--stock-ko` | **STATIC** `n3_selinux_build.sh:47-64` |
| Module struct | Hardcodes N3 `struct module` layout: `MODULE_SIZE 0x380`, name `0x18`, init `0x188`, exit `0x330`; declares its own `__this_module` blob in `.gnu.linkonce.this_module`; includes required `.plt`, `.init.plt`, `.text.ftrace_trampoline` sections | **STATIC** `n3_selinux_mod.c:43-47,67-85,101-105` |
| Credential/file calls | Calls `prepare_kernel_cred(0)`, `override_creds`, `filp_open("/sys/fs/selinux/enforce")`, `kernel_write`, `filp_close`, `revert_creds`; returns `-ECANCELED` from init so `insmod` prints `Operation canceled` and nothing stays resident | **STATIC** `n3_selinux_mod.c:32-37,49-63`; **LIVE** N3 `0900` [selinux-and-injection](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module) |
| `selinux_state` claim | The module does **not** patch a hardcoded `selinux_state` address; it writes the selinuxfs `enforce` file through kernel credentials. It still depends on exported symbols, exact vermagic, kernel ABI/config and the hardcoded N3 struct-module offsets. | **STATIC** `n3_selinux_mod.c:55-59`; correction to "exported symbols only" |
| `.modinfo` | `license=MIT`, `name=n3_selinux_mod`, `depends=`, `import_ns=VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver`, `vermagic=...` | **STATIC** `n3_selinux_mod.c:93-99` |
| License / future symbols | The six symbols used here resolved on N3 `0900` with `license=MIT` (**LIVE**). Future modules cannot assume other symbols are non-GPL; a non-GPL module cannot normally resolve `EXPORT_SYMBOL_GPL` symbols, and symbol exports/CRCs must be checked per build. `kheaders.ko` does not ship `Module.symvers`. | **STATIC**; future-symbol use **HYPOTHESIS** |
| Persistent/resident modules | PR #92 is a one-shot toggle only. It returns an error and calls no exit cleanup; a resident module needs init returning success, a keep/load path, and a controlled unload/cleanup path. | **STATIC** `n3_selinux_mod.c:49-65` |
| Target scope | `n3_selinux.py` refuses any device other than `e3t_zv300` or version other than `01.00.09.00`; modules match one kernel build. | **STATIC** `n3_selinux.py:41-42,117-123` |

`n3_selinux_build.sh` packages both `.ko` files in a 4 MiB ext4 image labelled
`n3_selinux`, with each `.ko` carrying on-disk `security.selinux =
u:object_r:system_file:s0` so `dji_domain` may load it (`module_load` allow,
`plat_pub_versioned.cil:4207`). The test suite covers host geometry, slice
decisions, hashes and ext4 label round-trip; it does not execute a module or
touch hardware (`tools/root/tests/test_n3_selinux.py`).

### 3.2 `kheaders.ko` and full kallsyms

Offline read-only inspection of the extracted firmware trees found
`kheaders.ko` in every available N3 build (`0112`, `0200`, `0300`, `0400`,
`0500`, `0600`, `0900`, `1000`) and G3 build (`0029`, `0100`, `0200`, `0300`,
`0900`, `1000`, `1300`, `1400`, `1600`) (**STATIC**). No G3 `1500` artifact was
available. Each file's `.modinfo` has `name=kheaders`, `license=GPL v2`,
`depends=`, `intree=Y` and a build-specific vermagic:

| Target | Build | Vermagic from `kheaders.ko` |
|---|---:|---|
| N3 `0900` | 29024 | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64` |
| N3 `1000` | 32056 | `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64` |
| G3 `1400` | 32055 | `5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64` |
| G3 `1600` | 38460 | `5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64` |

Earlier builds also have distinct releases (for example N3 `0112` is
`...g596e4c04616a-ab16868` and G3 `1300` is `...g9f5c230d0af7-ab29020`). Build
number and kernel commit are per-release, not a single constant.

`kheaders.ko` embeds an XZ-compressed tar in `.rodata` (about 36 MB uncompressed,
8,878 entries on N3 `0900` and 8,879 on G3 `1400`/`1600`) containing kernel
headers, including `include/generated/autoconf.h`,
`include/generated/utsrelease.h`, `include/linux/module.h`, `cred.h` and `fs.h`.
It does **not** contain `Module.symvers`, kernel source, or `.config`/`auto.conf`
(**STATIC** offline extraction). Selected config findings from the embedded
`autoconf.h` (N3 `0900`/`1000` and G3 `1400`/`1600`):

- `CONFIG_MODULES=1`, `CONFIG_MODULE_UNLOAD=1`, `CONFIG_MODULE_FORCE_UNLOAD=1`,
  `CONFIG_KALLSYMS=1`, `CONFIG_KALLSYMS_ALL=1`, `CONFIG_KALLSYMS_BASE_RELATIVE=1`,
  `CONFIG_IKHEADERS_MODULE=1`, `CONFIG_DEVMEM=1`, `CONFIG_KEXEC=1`,
  `CONFIG_SECCOMP_FILTER=1`.
- `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` and `CONFIG_MODVERSIONS` are
  not defined in these four builds' embedded configs. Module signing is therefore
  not enforced by this config; live loadability still depends on the module-load
  policy/capability path and is untested on G3.
- `CONFIG_BLK_DEV_RAM`, `CONFIG_BLK_DEV_LOOP` and `CONFIG_ZRAM` are absent on N3
  `0900`/`1000`; `CONFIG_ZRAM=1` appears only on G3 `1400`/`1600`. `CONFIG_BLK_DEV_DM=1`
  and `CONFIG_DM_VERITY=1` are present on all four; dm-linear is part of DM core,
  not a separate config symbol.
- `include/linux/module.h` is byte-identical across the four inspected builds
  (SHA-256 `19c13f5f…`). `autoconf.h` is identical between N3 `0900` and `1000`
  (SHA-256 `67e1eb21…`) and between G3 `1400` and `1600` (`1f9b97ae…`); the two
  families differ in 18 lines, none in the listed module-layout fields. This
  makes shared `struct module` offsets plausible, but is not a substitute for a
  build/live ABI check (**HYPOTHESIS**).

Corrections to the "kheaders + kallsyms means no offset guessing" claim:

- The archive gives exact headers/config for **that build**, so offsets can be
  derived offline instead of guessed; it does not include `Module.symvers` or
  prove symbol availability/licensing. The struct layout must still be compiled
  and validated for the target kernel/compiler.
- `kheaders.ko` is itself a loadable module (`CONFIG_IKHEADERS_MODULE=1`), not a
  built-in. Its archive can be extracted offline from the `.ko`; loading it to
  expose `/sys/kernel/kheaders.tar.xz` requires the same module-load policy,
  `CAP_SYS_MODULE`, and vermagic path as any other module, and has not been live-tested.
- Full kallsyms exists in the kernel image (`CONFIG_KALLSYMS_ALL=1`; N3 `0900`
  image has 85,855 decoded symbols in [n3-sd-card-os](../firmware/n3-sd-card-os.md);
  G3 `1400`/`1600` crash-kernel kallsyms are documented in
  [zv902-firmware-matrix](../firmware/zv902-firmware-matrix.md)), but `/proc/kallsyms`
  is denied to `su` on N3/G3 and was still 0 bytes in the saved N3 SD-OS
  permissive evaluation (**REPLAY**). Access to symbols through a module is not
  established for arbitrary symbols; `kallsyms_lookup_name` must not be assumed
  usable by an MIT-licensed module.

Required conditions for a successful module load (all four must be checked):
1. `CAP_SYS_MODULE` in the loading process's effective set;
2. SELinux `module_load` permission on a `system_file`-labelled file (or
   permissive mode);
3. exact `vermagic` and compatible kernel struct/symbol ABI;
4. a load path and file access (execution not required for the module data itself,
   but the `insmod` helper and path must be usable by the domain).

### 3.3 N3 firmware `1000` and later

N3 `1000` (build `32056`) has the same SELinux policy as `0112`–`0900`:
`plat_sepolicy.cil`, `plat_pub_versioned.cil` and `vendor_sepolicy.cil` hashes
are byte-identical across the eight plaintext releases (`159cd277aa4d…`,
`33f381bc86db…`, `75e775b53323…`), consistent with the
[ZV300 firmware matrix](../firmware/zv300-firmware-matrix.md) statement that 41
init services and SELinux policy are unchanged. `sys_perf_monitor` is
byte-identical `0900`↔`1000` and `/data` + `/blackbox` survive OTA
([n3-next-rw-goals](n3-next-rw-goals.md)), so a pre-armed `sys_perf` perma-root is
expected to restore root ADB on `1000` (**HYPOTHESIS**; live rehearsal is still
listed as pending in that plan).

"Only a new vermagic is needed" is **not established** and is incomplete for
the current tool:

- The `1000` `kheaders.ko` vermagic is `...-ab32056`; its embedded config and
  `module.h` match `0900` (**STATIC**), so a rebuild with that vermagic is the
  first step, but no module load has been tested on `1000`.
- `n3_selinux.py` refuses any version other than `01.00.09.00` by
  `check_target()` and obtains its `dji_services` shell through the `dji_blackbox 19/31` RCE
  (`services_shell_start`, `vp.rce_cmd`). `19/31` is closed by the `1000`
  whitelist ([n3-root-and-persistence](n3-root-and-persistence.md)); `su` does
  not have the `module_load` or `vendor_file` write path under Enforcing. A
  `1000` variant therefore also needs a `dji_services` execution/bootstrap path
  (for example adapting the `sys_perf` hook payload or the unavailable
  `0x54/0x30` md-upgrade host trigger) and live validation.
- `1100` and `1300` are `UFIE`-encrypted packages and cannot be diffed offline;
  `1100` is a separate profile and issue #1 reports the handler alive with a
  changed id map ([crypto-and-containers](crypto-and-containers.md),
  [n3-root-and-persistence](n3-root-and-persistence.md)). The downgrade path to
  `0900` is documented; do not assume `1000` module compatibility extends to them.

## 4. Goggles 3 applicability

Offline CIL/config comparisons (**STATIC**) and repository live evidence:

| Target | Kernel / `kheaders.ko` | Policy and load path | `su` `/blackbox` write and pivot | Status |
|---|---|---|---|---|
| N3 `0900`/29024 | `...g9f5c230d0af7-ab29024`; present | `dji_domain` → `system_file_28_0` `module_load`; platform CIL identical to G3 1400, vendor CIL differs | N/A (tool runs as `dji_services` via `19/31`) | **LIVE** PR #92 |
| N3 `1000`/32056 | `...g9f5c230d0af7-ab32056`; present | policy byte-identical to `0900` | `sys_perf` hook survives; `19/31` closed | **STATIC/HYPOTHESIS**; no live module load |
| G3 `1400`/32055 | `...g9f5c230d0af7-ab32055`; present | `plat_sepolicy.cil` and `plat_pub_versioned.cil` byte-identical to N3; `dji_domain` includes `dji_services`; `module_load` allow same; `su` has no `module_load` | `/blackbox(/.*)?` is `system_data_file`; `su_28_0` has file/dir RW/create on `system_data_file_28_0`; `sys_perf_monitor` retains unquoted `busybox tar` sink (same binary as 1600, hash `c3a570eb…`) | **STATIC** for policy/sink; **untested live** on G3 |
| G3 `1500`/35808 | Not verified; no offline artifact | Not verified | Not verified | Need firmware/kheaders artifact or read-only live check |
| G3 `1600`/38460 | `...g4d0cc6697013-ab38460`; present | `plat_pub_versioned.cil` still identical (`33f381bc…`); `dji_domain` still includes `dji_services`; `vendor_sepolicy.cil` differs from 1400 but `module_load` allow unchanged; `su` still no `module_load` | `su` `system_data_file_28_0` write rule unchanged; `/data/local/odji` is `system_data_file`, `/data/local/tmp` is `shell_data_file`; CIL has no `su` allow on `proc_mounts`/`proc_kallsyms`/`proc_iomem`/`proc_version` | **STATIC**; **untested live** |

Offline checks completed:

- G3 `1400` and `1600`: `kheaders.ko` present; embedded `autoconf.h` has no
  `CONFIG_MODULE_SIG`/`FORCE`/`CONFIG_MODVERSIONS` and shows `CONFIG_BLK_DEV_DM=1`,
  `CONFIG_DM_VERITY=1`, `CONFIG_ZRAM=1`, no loop/brd; `module.h` identical to N3.
- G3 CIL: `plat_pub_versioned.cil:4207` allows `dji_domain system_file_28_0
  module_load`; `dji_services` is in `dji_domain` (`vendor_sepolicy.cil:2`).
  `su` is not in `dji_domain` and has no `module_load` rule. `su` can write
  `system_data_file` and `/blackbox` uses `u:object_r:system_data_file:s0`
  (`vendor_file_contexts`).
- G3 live surface evidence: root ADB is `uid=0 u:r:su:s0`; `getenforce`,
  `dmesg`/`klogctl`, `/proc/iomem`, `/proc/kallsyms` are denied to `su`;
  `/dev/mem` useful ranges return `Bad address`; `19/31` is closed on 1400/1600;
  G3 services are hidden from the adb context (`ps -A` shows none, shm
  `0xDA000000` returns `EACCES`, `@/duss/mb/*` connects fail)
  ([g3-root-and-comparison](g3-root-and-comparison.md),
  [sparrow2-g3-live-surface-scan](../sdr/sparrow2-g3-live-surface-scan.md),
  [rescue-matrix](rescue-matrix.md#1-entry-surfaces-what-is-reachable-per-state),
  [g3-mb-route-map](../protocol/g3-mb-route-map.md)).
- G3 `1400` mount table shows `/system` on `/dev/block/dm-0` (verity), `/vendor`
  on raw `/dev/block/mmcblk0p16` (read-only); a `dm-linear` slice or `/vendor`
  remount is not automatically implied by the presence of dm-verity.

Open G3 checks (live unless marked offline):

1. **Read-only capability/policy audit:** on G3 `1400`/`1600` root ADB, record
   `CapEff`/`CapPrm`/`CapBnd` for `su` and a DJI service if reachable;
   `modules_disabled`, `kexec_load_disabled`; exact `uname -r`; whether
   `/sys/fs/selinux/enforce` is readable; whether `/proc/mounts` is denied;
   `/data/local/odji` permissions. Offline: check raw `vendor`/`vendor_2` images
   for a free 4 MiB slice at 124 MiB and partition sizes.
2. **Bootstrap test on an owned/sacrificial G3 with backup:** write a harmless
   marker via `su` into `/blackbox/system/sys_perf/` and verify whether
   `sys_perf_monitor` executes it as `u:r:dji_services:s0` (the G3 sink is
   currently static-only, **HYPOTHESIS**). If it does, check whether
   `dji_services` can mount a `system_file`-labelled ext4 image and load a
   G3-built one-shot test module under Enforcing, or whether another
   `dji_services` command path is needed.
3. **G3 module build test:** compile the one-shot module with the G3 vermagic
   and derived struct offsets; test on a sacrificial unit with `restore`/
   `safe_restore` in place. G3 `1500` needs its own artifact/vermagic.
4. **LSM-wall test if permissive is reached on G3:** compare Enforcing vs
   Permissive for `ps -A`, `/proc` namespace visibility, `shmget(0xDA000000)`,
   `connect` to `@/duss/mb/*`, `reboot`, block write, `dmesg`/`/proc/kallsyms`/
   `/proc/iomem`, ptrace. The repository calls this an LSM wall but also notes
   a possible PID-namespace explanation; permissive disables SELinux only, so
   the claim that it "would likely break" the wall is **HYPOTHESIS** until this
   comparison isolates SELinux from namespace/DAC/other LSM behavior.

## 5. Storage and bootstrap alternatives

| Option | Evidence / status | Use and limits |
|---|---|---|
| Inactive vendor slot 4 MiB slice at 124 MiB + dm-linear + `dmslice` in active `/vendor` | **LIVE** N3 `0900` PR #92; **STATIC** code; image labelled `n3_selinux`, modules `system_file`; ext4 has `EXT4_FS_SECURITY=1`; loop absent, DM core present | Current default. Requires `su` remount `/vendor` plus `dji_services` flat write (two-domain push), `dji_services` block-device open and device-mapper ioctls. Writes inactive vendor slot (persistent until `restore`) and leaves `dmslice` in active `/vendor` (persistent until `restore`). LK is encrypted: whether a fallback boot checks the inactive vendor image is unknown; crash-counter slot fallback can swap active/inactive roles. Run `restore` before OTA/factory reset. |
| Dedicated Linux-FS-GPT ext4 partition on microSD (`mmcblk1p*` on stock N3) | Raw ext4 image writes to SD partitions via `dji_services` were **LIVE** in the N3 SD-OS deployment (`N3BOOT`/`N3ROOT`/`N3VENDOR`, read-back hashes matched; 2026-12-18 [n3-sd-card-os](../firmware/n3-sd-card-os.md#bench-status-and-next-checks)). N3 vold does not recognize Linux-FS GUIDs (hybrid-card vold behavior needs a spare-card bench). A dedicated 4 MiB module-carrier partition + direct mount is **HYPOTHESIS** | No eMMC writes for the carrier; card can be removed/swapped; card must be present and partition unmounted. Direct mount without dm-linear still needs a live SELinux label/mount check: ext4 stores `security.selinux`, but mount permission/context and vold interactions under Enforcing are unverified. Card naming can change in an eMMC-less SD-OS boot (`mmcblk0` in the saved evaluation). Needs `CAP_SYS_ADMIN`/policy mount permission in the loading domain. |
| `panic` partition (GPT p3, 16 MiB) | **STATIC** partition role: p3, 16 MiB (`ptn_panic=0x0002000000,0x0001000000` in stock cmdline; live restore record in [2026-12-12-to-15](../log/2026-12-12-to-15.md)); `REHEARSE_SAFE = {"panic"}` in [safe_restore.py](../../tools/safe-restore/safe_restore.py) line 93; kpanic/kexec crash-dump sink, not a boot-chain/A-B partition ([update-engine-repair](update-engine-repair.md#8-upgrade-panic-and-meta_raw-partitions-q6); [rescue-matrix](rescue-matrix.md) mode 10) | Card-less eMMC fallback if avoiding the vendor slots. Writing a 4 MiB image overwrites crash dumps (`Image_k2`/kpanic data) and may conflict with the active kpanic sink; back it up with `safe_restore.py` and keep gates. Not a boot-chain brick vector in the inspected evidence, but not preferred over the inactive vendor slice. |
| `/dev/ram0` (brd) | **DISPROVEN** as built-in on N3 `0900`/`1000` and G3 `1400`/`1600`: embedded `autoconf.h` has no `CONFIG_BLK_DEV_RAM`/`_MODULE` | Do not rely on `/dev/ram0`; no device evidence. |
| `/dev/zram0` | N3 `0900`/`1000`: **DISPROVEN** (no `CONFIG_ZRAM`). G3 `1400`/`1600`: **STATIC** `CONFIG_ZRAM=1` (built-in); actual `/dev/zram0` node, labeling, disksize setup and mount/use are **HYPOTHESIS** | Only a G3 possibility, not N3; needs live read-only/initialization test, SELinux label/mount checks and memory budget. |
| `tmpfs` or `/data/local/*` direct `insmod` after permissive | **HYPOTHESIS** (conditional) | Permissive removes the SELinux `module_load`/read checks, so a subsequent `.ko` need not be on a `system_file`-labelled ext4 image **if** `CAP_SYS_MODULE` is effective, vermagic/struct ABI matches, the helper/path is executable/readable with DAC and no `modules_disabled`, and the module file is accessible. Still no capability/DAC bypass; `/data/local/tmp` is `su`-executable on N3, `/data/local/odji` is the G3 `system_data_file` path, and mount `noexec` flags still apply to the `insmod` helper. Not tested with a second module; permissive still resets on reboot. |

Direct mounting an ext4 image without `dm-linear` needs a live SELinux
label/mount check; `dm-linear` over an already-mounted partition fails `EBUSY`
([selinux-and-injection](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module)).
The kernel has no loop driver on any inspected build.

## 6. Safety, persistence and security limits

| Item | Limit / action |
|---|---|
| SELinux mode volatility | Mode lives in RAM; reboot returns Enforcing. The module returns `-ECANCELED` and is not resident. Re-run `n3_selinux.py enable` after each boot (no new writes if artifacts remain). |
| Persistent artifacts | `dmslice` stays in active `/vendor/n3_selinux_dmslice` and the 4 MiB image stays in the inactive vendor slot at 124 MiB until `restore`. `disable` changes only the runtime mode. `restore` zeroes/removes only when it recognises its own slice; if `dmslice` is absent it returns early and leaves any image in place (`n3_selinux.py:350-368`). Run `restore` before OTA/factory reset and verify. |
| Slot fallback / crash counter | Repeated abnormal resets increment LK `crash_counter`; past the encrypted-LK threshold LK may switch slots. If the active/inactive vendor roles swap before `restore`, the old slice/dmslice may be missed and LK's fallback treatment of the vendor image is unreadable. Keep a current `safe_restore` kit and check `unrd` counters; avoid unnecessary resets. |
| Verified boot / boot chain | Never write `/system` (`dm-verity restart_on_corruption`), `mmcblk0rpmb` (write-once), or `boot0`/`boot1`/`env` outside `safe_restore` gates. AP bootloader/kernel packages are PRAK RSA-3072/TBIE and inner efuse-keyed; no AP BootROM recovery exists. |
| Secure world | AP SELinux permissive does not alter EL3/TrustZone/OP-TEE, TZASC, CryptoCell, efuse/OTP or RPMB. `/dev/mem` System-RAM reads remain blocked (`devmem limit`), `/dev/fmem` is read-only, `/proc/kcore` is absent. The saved SD-OS permissive evaluation (**REPLAY**) found no key material and unchanged TA behavior. |
| Root shell exposure | `n3_selinux.py` starts `busybox nc -ll -p 4444 -e /system/bin/sh &` in `dji_services`: an unauthenticated uid-0 shell bound to all interfaces, not just USB/RNDIS. It is stopped at command end, but a host crash/interruption can leave it running until reboot. Treat TCP 4444 as an open root listener; restrict/firewall it or stop it explicitly. |
| Tool scope / cleanup | Tool accepts only N3 `0900`; modules and `dmslice` are build/hardware-specific. Leaving `dmslice` in `/vendor` leaves a modified active vendor partition; `restore` should be verified, and the listener and `/vendor` `rw` state should be checked after any failed run. |

## 7. PR #92 code review follow-ups (static code check)

| Item | Status | Evidence | Proposed follow-up |
|---|---|---|---|
| `n3_selinux_mod.c` leaks a `struct cred` reference per switch | **Confirmed** (`STATIC`) | `prepare_kernel_cred(0)` returns a referenced cred; `override_creds`/`revert_creds` release the override reference, but no `put_cred(kc)` is called (`n3_selinux_mod.c:49-63`). Small one-shot leak per enable/disable. | Declare and call `put_cred(kc)` after `revert_creds`; check `kernel_write`/`filp_close` results; keep the error-return pattern. |
| `n3_selinux_dmslice.c` fails open if `/proc/mounts` cannot be opened | **Confirmed** (`STATIC`) | `mounted()` returns `0` on `fopen` failure (`n3_selinux_dmslice.c:48-51`), so the mounted-device guard is skipped. | Fail closed (return error) if the mount table cannot be read; use `/proc/self/mountinfo`/`stat` major:minor or `st_rdev` comparison instead of path strings. |
| `dmslice` compares `/proc/mounts` source strings instead of `st_rdev` | **Confirmed** (`STATIC`) | `strcmp(src, dev)` (`n3_selinux_dmslice.c:52-57`) misses symlink/canonical aliases and escaped paths. | Resolve device numbers via `stat` and compare `st_rdev` with mountinfo major:minor; still reject a mounted device. |
| `dmslice` buffer alignment | **Confirmed potential issue** (`STATIC`) | `static char buf[BUFSZ]` (`n3_selinux_dmslice.c:26-27`) is cast to `struct dm_ioctl *` and `struct dm_target_spec *`; C only guarantees char alignment. | Align to `_Alignof(struct dm_ioctl)` (or use an aligned union) and assert offsets/alignment. |
| `dmslice` `strtoull`/endptr/errno and range checks | **Confirmed** (`STATIC`) | `strtoull(argv[5], NULL, 0)` and `strtoull(argv[6], NULL, 0)` (`n3_selinux_dmslice.c:90`) ignore `endptr`/`errno`, accept negative/wrapped values and do not check `start + len` against device size. | Validate full numeric strings, reject negatives/overflow, query device size and reject out-of-range slices. |
| `n3_selinux.py` `vendor_slot_inactive()` is loose | **Proposed / confirmed current looseness** (`STATIC`) | `vendor_slot_inactive()` (`n3_selinux.py:144-158`) matches mount source string to `readlink` outputs; does not require the active source to equal one slot, distinct slot targets, or a block device; fails closed in some alias cases but can be ambiguous. | Resolve active device by major:minor or canonical target, require exactly two distinct slot devices and one active match, validate block nodes; handle denied `/proc/mounts` explicitly (G3 1600 denies `su` read of `/proc/mounts` in CIL). |
| `dmslice_is_installed()` should use `test -x` | **Proposed / confirmed current behavior** (`STATIC`) | Checks substring `n3_selinux_dmslice` in `ls /vendor/n3_selinux_dmslice` (`n3_selinux.py:180-182`), not executable regular file. | Test `-x` (and `-f`) on the exact path; use failure to trigger reinstall/restore. |
| `2>&1` over `nc -e` / remote stderr | **Confirmed** (`STATIC`) | `services_shell_start()` starts `nc ... -e /system/bin/sh` without putting the remote shell's stderr on the socket (`n3_selinux.py:61-82`); `services_shell_run()` returns only socket output, so command errors are not visible to the host. | Redirect remote stderr at the shell/command level (for example send `exec 2>&1` or wrap commands), not merely host-side; verify error output and timeouts. |
| Warning if `remount,ro /vendor` fails | **Confirmed** (`STATIC`) | `mount_vendor_ro()` ignores `vp.shell` return/check (`n3_selinux.py:170-172`); cleanup swallows exceptions (`:383-391`). `vendor_push.py:262-263` warns in its own path, but the SELinux tool does not. | Check return and mount options; print a clear warning if `/vendor` is not `ro`, and avoid reporting success with `/vendor` left `rw`. |
| Unauthenticated TCP 4444 root shell / `dmslice` in active `/vendor` | **Confirmed security/cleanup considerations** | `services_shell_start` binds all interfaces, uid 0, no auth (`n3_selinux.py:61-82`); `dmslice` is installed into active `/vendor` and persists until `restore` (`:50,185-188`). `restore` early-returns if `dmslice` is absent, leaving the image (`:350-368`). | Bind/restrict the helper to the USB network or use authenticated/short-lived execution; stop and verify the listener; make `restore` also clean its slice if the marker/dmslice is present/missing as appropriate; verify `/vendor` ro afterwards. |

No code or tests are changed by this documentation follow-up.

## 8. Prioritized validation plan

1. **STATIC (offline, no device):** For N3 `1000` and G3 `1400`/`1600`, extract
   `kheaders.ko` headers/config, build a one-shot test module with exact
   vermagic/struct offsets, record symbol/export checks and raw vendor slot free
   space (especially G3 124 MiB slice). Obtain G3 `1500`/`35808` artifacts for its
   vermagic/policy.
2. **LIVE N3 `0900` (owned/bench, backup + `safe_restore` + rescue armed):**
   reproduce PR #92 `enable`; audit `CapEff`/`CapPrm`/`CapBnd` for `su` and
   `dji_services`; test `dmesg`/`/proc/iomem`/`/proc/kallsyms`/sysctls; test
   ptrace on a scratch process; test one backed-up non-critical block write;
   test reboot/kexec only with recovery prepared. Capture AVC and `restore`.
3. **LIVE N3 `1000` (and later `1100`/`1300`):** after choosing a
   `dji_services` transport (sys_perf payload or `0x54/0x30`), build the
   `ab32056` module and test load on a sacrificial unit; keep `1100`/`1300` as
   separate `UFIE` profiles.
4. **LIVE G3 `1400`/`1600` (read-only first, then sacrificial):** capability
   audit; harmless `su` write + `sys_perf_monitor` execution test in
   `dji_services`; if the pivot works, test a G3-vermagic one-shot module under
   Enforcing and then the LSM-wall comparison (`ps`, shm `0xDA000000`,
   `@/duss/mb/*`, reboot/block/dmesg/ptrace) under permissive.
5. **Storage checks:** validate a dedicated SD Linux-FS ext4 partition direct
   mount under the target domain (spare card, backup, no eMMC write); validate
   the `panic` option only after a `safe_restore` backup and with kpanic
   awareness; test G3 zram only as a separate read-only/initialization experiment.
   Never touch `/system`, RPMB, or `boot0`/`boot1`/`env`.
6. **Review follow-ups:** add targeted host tests for the `dmslice` mount/parse
   failures and Python checks; keep the module credential cleanup and security
   cleanup changes in a separate code branch with review.

**Branch evidence to absorb separately:** `research/zv300-decompilation-v2` holds
the 2026-12-20 N3 SD-OS permissive evaluation (including the raw logs cited above);
`extract_crypto_keys_goggles` holds 2026-12-21/22 live N3 SD-OS display/backlight,
PWM, media-storage and hardware-H.264-encode telemetry. Neither branch is on
`main`; link them from the owning finding pages when they are merged.
