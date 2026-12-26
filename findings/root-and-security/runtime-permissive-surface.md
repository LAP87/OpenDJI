# Runtime SELinux permissive surface

Synthesis of what the N3 runtime permissive module does and does not expose, its
kernel-module ABI requirements, Goggles 3 applicability, storage alternatives,
safety limits and PR #92 review follow-ups. The tool and its live N3 scope are in
[SELinux runtime permissive](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module).

| Field | Value |
|---|---|
| Devices / builds | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`; fw `01.00.1000`, build `32056`; fw `01.00.1100`, build `35808` (live 2026-12-26); fw `01.00.1300`, build `38448` (live tool target); G3 `e3t_zv902`, fw `01.00.1400`, build `32055` and fw `01.00.1600`, build `38460`; G3 `1500`/`35808` no public artifact (metadata profile only) |
| Date | 2026-12-22 (initial synthesis); 2026-12-23/24 (N3 `1000` rehearsal/rollback, N3 `1300` live toggle, N3 `1100` offline prep); 2026-12-24 (G3 `1600`/`1400` live toggle/LSM updates) |
| Method | Review of PR #92 (`971e737`) code and existing findings; static inspection of extracted firmware trees (`kheaders.ko` embedded headers/config, CIL policy, file contexts, init/build files), N3 `0900` `production_kernel_Image.bin` symbol exports, the PR #93 capture record, the live N3 SD-OS permissive evaluation ([N3 SD-OS permissive evaluation](../firmware/n3-sd-os-selinux-permissive.md), 2026-12-20), the Phase 2.2 stock N3 Enforcing validation on 2026-12-22 ([n3_selinux hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)), the Phase 3 stock N3 capability/surface/injection audit on 2026-12-22 ([live audit](n3-runtime-permissive-live-audit.md)), the 2026-12-24 stock G3 `1600`/38460 runtime-permissive/LSM-wall session ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)), and the 2026-12-24 stock G3 `1400`/32055 slot-2 audit/toggle/LSM session with slot-1 return ([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). |
| Source | OpenDJI repository (`research/phase3-stock-live-audit`, based on `origin/main` including PR #92–#100); extracted firmware/symbol artifacts and saved logs are local research artifacts, not committed here. |
| Limitations | Live measurements are cited from the repository. The N3 SD-OS evaluation uses a different boot configuration (`androidboot.selinux=permissive` in an SD-card OS) and is **LIVE** evidence scoped to that SD-OS permissive boot, not the PR #92 runtime toggle. Phase 2.2 validated the hardened tool, dmslice, ext4 module loading and resident no-op; Phase 3 added stock capability/proc/debugfs/driver, kexec load/unload, backed-up panic write/restore, read-only ptrace and LD_PRELOAD evidence, but not `kexec -e`/reboot, `dji_sys` ptrace, UI `dji_glasses` preload relaunch, passive-kprobe module, BackgroundRecord live start, spare-microSD/panic carriers or vold/USB. G3 `1600` and G3 `1400` runtime toggles and LSM-wall comparisons were live-validated 2026-12-24 (Phase 6 §9/§10), still without actual `su` reboot, direct tmpfs/`system_data_file` `insmod` under G3 Permissive or a passive kprobe module. |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence):
**LIVE**, **REPLAY**, **STATIC**, **EXTERNAL**, **HYPOTHESIS**, **DISPROVEN**,
**SUPERSEDED**.

## 1. What runtime permissive changes and what it does not

**LIVE** on N3 `0900`/`29024` (2026-12-21): a one-shot kernel module writes `0` or `1`
to `/sys/fs/selinux/enforce`, then returns `-ECANCELED` so it does not stay loaded.
The mode lives in RAM and a reboot restores Enforcing. **LIVE** on stock G3
`1600`/38460 (2026-12-24): target-built `ab38460` modules loaded from the
labelled ext4/inactive-vendor-slice carrier via `n3_selinux.py` and `sys_perf`
toggled `Enforcing` -> `Permissive` -> `Enforcing`; see the G3 LSM-wall summary
below and [Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24).
**LIVE** on stock G3 `1400`/32055 slot 2 (2026-12-24): target-built `ab32055`
modules toggled the same modes and the slot-1 return restored the SD OS
([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
See
[selinux-and-injection](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module).

| Layer | Effect of runtime permissive | Evidence |
|---|---|---|
| SELinux LSM hooks | SELinux denials no longer block; denials may still be logged (`permissive=1`) | **LIVE** N3 `0900` tool; **LIVE** N3 `1000`/`1300` tools 2026-12-23/24 (Phase 6 §8/§11); **LIVE** G3 `1600`/`1400` tools 2026-12-24 (Phase 6 §9/§10); **LIVE** N3 SD-OS permissive boot (not stock PR #92) |
| Linux capabilities | Unchanged. Kernel capability checks still require the bit in `CapEff`/`CapPrm`/`CapBnd`; SELinux policy `allow ... capability` is a separate gate that permissive stops enforcing | **STATIC** CIL (`plat_sepolicy.cil:5540,10722`; `plat_pub_versioned.cil:4090,7892`); **LIVE** N3 SD-OS (not stock PR #92) `CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`, `Seccomp=0`, `kptr_restrict=0`, `dmesg_restrict=0` |
| DAC / ownership / mount state | Unchanged. uid 0 operations still depend on effective capabilities and filesystem mode/mount flags; permissive does not make a read-only or noexec mount writable/executable | **STATIC** kernel semantics; **LIVE** N3 SD-OS logs (not stock PR #92) include SELinux-mediated denies on `/tmp` and `/data/local/tmp` that permissive lifts only at the SELinux layer; a non-SELinux `/data/local/tmp` permission denial also appears on the SD-OS boot |
| seccomp and other LSMs | Unchanged. `CONFIG_SECCOMP_FILTER=1`; permissive only alters the SELinux LSM. Other active LSMs/hooks, if any, still apply | **STATIC** embedded `autoconf.h` (N3 `0900`/`1000`, G3 `1400`/`1600`; no `CONFIG_SECURITY_YAMA`); **LIVE** N3 SD-OS (not stock PR #92) `securityfs/lsm` lists only `capability,selinux` active (bootargs name more but not active) |
| Userspace checks | Unchanged. Components that make their own permission checks or rely on labels/vold/init state can still refuse; test each surface | **LIVE** N3 SD-OS permissive logs (not stock PR #92): `runcon` context change was still denied and `setprop sys.powerctl` failed even though kernel SELinux was permissive; vold/property/init paths must be tested individually |

On N3 the SELinux policy grants `dji_domain` the `sys_boot`, `sys_module`,
`sys_rawio`, `sys_ptrace`, `sys_admin` and related capability allows, while
`su` lacks `sys_boot`, `sys_module` and `syslog` in its policy allow rule.
`dji_services` already passed a load-only `kexec` gate under Enforcing
(**LIVE**, 2026-12-18, see [n3-sd-card-os](../firmware/n3-sd-card-os.md#port-delta-and-blockers)),
which shows the `dji_services` capability/policy path, not a `su` capability set.
Permissive can remove the SELinux half of a denial but cannot add a missing
process capability, change DAC, or change namespace/LSM rules.

**Embedded config scope (N3 `0900`/`1000`, G3 `1400`/`1600`; **STATIC**).** The
inspected embedded `autoconf.h` files have `CONFIG_SECURITY_SELINUX_DISABLE=1`,
`CONFIG_SECURITY_WRITABLE_HOOKS=1`, `CONFIG_DEBUG_FS=1` and `CONFIG_KPROBES=1`,
and lack `CONFIG_SECURITY_YAMA`, `CONFIG_RT_GROUP_SCHED` and
`CONFIG_DEBUG_CREDENTIALS`. `CONFIG_STRICT_DEVMEM` and
`CONFIG_IO_STRICT_DEVMEM` are absent; N3 `0900` has
`CONFIG_DEVMEM_ADDR_LIMIT=1` and `CONFIG_DJI_STRICT_MEM=1`, while G3 `1400`/`1600`
have `CONFIG_DJI_STRICT_MEM=1` without `CONFIG_DEVMEM_ADDR_LIMIT`. N3 `1000`
`autoconf.h` was previously found identical to N3 `0900`. Full config and symbol
findings are in §3.2.

**G3 `1600` runtime toggle and LSM wall (2026-12-24; **LIVE**, stock Enforcing
plus runtime Permissive; [Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)).**
The 16-hook `sys_perf` `dji_services` shell and target-built `ab38460`
permissive/enforcing modules toggled the stock G3 between `Enforcing` and
`Permissive` (taint `4096 -> 4097`; no resident module). Under Enforcing, `su`
held full capabilities (`0000003fffffffff`) but was denied selinuxfs, `dmesg`,
`/proc/uptime|version|kallsyms|iomem|modules|swaps`, debugfs/zram, `modules_disabled`/
`kptr_restrict`/`dmesg_restrict`, `ps -A` visibility of the 23 `dji_*`/`sys_perf`
processes, `/proc/<dji_pid>`, `shmget(0xDA000000)` (`EACCES`), `connect()` to
`@/duss/mb/*` (`EACCES`), read-only `ptrace` (`EACCES`) and rw opens of
`mmcblk0p3`/`p16`; its non-restart `reboot()` probe returned `EPERM` (policy
`su_28_0` lacks `capability sys_boot`, `dji_domain` has it). Under runtime
Permissive, `su` read all those proc/sysctl/dmesg/debugfs/zram surfaces,
listed the same `dji_*` PIDs as `dji_services` (318 vs 279 `ps` lines;
`/proc/2249` visible, shared pid/mnt/user namespaces), obtained the existing
SysV shm segment (`id 0`, 4,208,640 B, matching `/proc/sysvipc/shm`), connected
to 8/8 attempted `/duss/mb/*` abstracts (`rc=0`), completed read-only
`PTRACE_ATTACH`/getregset/peek/detach on `sys_perf_monitor` (target alive),
opened `p3`/`p16` rw (`rc=0`, backed-up `p3` zero write restored/verified) and
passed the `reboot()` capability check (`bad magic EINVAL`, `CAD_ON rc=0`; no
restart executed). `/proc/kallsyms` stayed 0 bytes; `/dev/mem`/`/dev/fmem`
4 KiB offset-0 reads returned `rc=0` under **both** modes (not a permissive-only
difference). The helper, slice image, hooks/listener/forward, probes and boot
marker were cleaned; p16 raw SHA matched its backup and the SD OS returned.

**G3 `1400` runtime toggle and LSM wall (2026-12-24; **LIVE**, stock slot-2
`1400`/32055 Enforcing plus runtime Permissive; [Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).**
After fresh env/boot0/boot1/p15/p16 backups and the documented `n3_rescue.py`
slot switch (env active + EXT_CSD), stock `1400` booted from slot 2 with root
ADB and the same `sys_perf` transport (`sys_perf_monitor` hash `c3a570eb…`).
The target `ab32055` permissive/enforcing modules toggled Enforcing ->
Permissive -> Enforcing (taint `4096 -> 4097`; no resident module). The same
LSM walls flipped: `su` `ps -A` 278 -> 316 lines with dji processes visible
and `/proc/2260` readable, shared pid/mnt/user namespaces unchanged, SysV shm
id 0/4,208,640 B (cpid 345, nattch 22), 0/8 -> 8/8 `/duss/mb/*` connects,
read-only ptrace attach/peek/detach on `sys_perf_monitor` pid 2260 succeeded,
non-restart `reboot()` probe `EPERM` -> `EINVAL`/`CAD_ON rc=0`, `p3`/`p16` rw
opens denied -> `rc=0` with a backed-up `p3` zero write/restore byte-exact
(`080acf35…`), and proc/sysctl/dmesg/debugfs/zram became readable while
`/proc/kallsyms` stayed 0 bytes and `/dev/mem`/`/dev/fmem` offset-0 reads
returned `rc=0` in both modes. `restore` zeroed the inactive p15 slice
(`bb9f8df6…`, raw SHA matched the fresh backup `dcca1d67…`), slot switch back
to 1 restored env/EXT_CSD and returned `G3SDADB` SD OS; `g3-1400` is
live-enabled.

**N3 SD-OS permissive evaluation (2026-12-20; **LIVE** physical measurement on N3
SD-OS with `androidboot.selinux=permissive`, not the stock PR #92 runtime toggle;
[N3 SD-OS permissive evaluation](../firmware/n3-sd-os-selinux-permissive.md)).** The
separate N3 SD-card OS was booted via the one-shot manual `kexec` flow with
`androidboot.selinux=permissive`; `getenforce` returned `Permissive`,
`/sys/fs/selinux/enforce` was `0`, shell context stayed `u:r:su:s0`, and
`/proc/iomem`, `/proc/modules`, `dmesg`, debugfs and `/sys/fs/pstore` became
readable. Debugfs exposed `kprobes/{list,enabled,blacklist}`, `dji_lcdc_debug`,
`dma_buf`, `ion`, `ccree` host registers and `dynamic_debug`, but no `tracing`
directory; mounting `tracefs` failed with `ENODEV`. `/sys/fs/pstore` held
`console-ramoops-0` and `dmesg-ramoops-0` from an earlier panic.
`/proc/kallsyms` was still 0 bytes, `/dev/mem` System-RAM reads remained `EPERM`
(consistent with `CONFIG_DJI_STRICT_MEM=1` and, on N3 `0900`,
`CONFIG_DEVMEM_ADDR_LIMIT=1`; `CONFIG_STRICT_DEVMEM` and
`CONFIG_IO_STRICT_DEVMEM` are absent in the inspected configs), `/dev/fmem` stayed
read-only, and `/proc/kcore` was absent. `modules_disabled=0`; shipped `.ko` files
are unsigned and loaded at boot, but a custom module was not tested. Userspace
checks still denied `runcon` and `setprop sys.powerctl`. These observations refine
the stock-runtime hypotheses below; they are not a substitute for testing the
PR #92 runtime toggle on stock `0900`.

## 2. Surface audit: verified versus hypotheses

| Claim / surface | Status | Evidence and scope | Test that would settle it |
|---|---|---|---|
| `su:s0` gets `reboot`/`kexec` under permissive | **LIVE** (`kexec -c -l/-u`; reboot/`-e` not executed) — stock N3 `0900`/29024, 2026-12-22; G3 `1600`/38460 and `1400`/32055 non-restart probes 2026-12-24 | Phase 3 live audit ([audit](n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)): stock `su` shell has `CapEff=CapPrm=CapBnd=0000003fffffffff`, no seccomp; under runtime Permissive `/system/bin/kexec -c -l` with `/data/dji/dbg-*` returned `rc=0` (`kexec_loaded` 0→1), `kexec -c -u` returned `rc=0` (1→0), crash slot stayed 1, no `-e`/reboot. On stock G3 `1600` 2026-12-24 a non-restart `reboot(2)` probe returned `EPERM` under Enforcing and `EINVAL`/`CAD_ON rc=0` under runtime Permissive (CIL `su_28_0` lacks `sys_boot`, `dji_domain` has it); no actual restart was issued ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)). | Remaining: controlled `kexec -e`/reboot only with recovery prepared. |
| `su:s0` gets `/dev/block` raw reads | **LIVE** (stock N3 `0900`/29024; 2026-12-22) | PR #93 root-ADB permissive read all 26 targets (~7.3 GiB) with matching SHA-256. Phase 3 read 512 B from `/dev/block/by-name/panic` and `vendor` under both Enforcing and runtime Permissive with root ADB `u:r:su:s0` (`service.adb.root=1`, `CapEff=0x3fffffffff`); the earlier claim that Enforcing denies `su` raw reads was not reproduced in this root-ADB context and remains context-dependent ([audit](n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)). Scope: N3 `0900`/29024; writes are separate. | Keep root-context qualification in future runs. |
| `su:s0` gets `/dev/block` writes | **LIVE** (Permissive; Enforcing write not tested) — stock N3 `0900`/29024, 2026-12-22; **LIVE** Enforcing denial + Permissive write on G3 `1600`/`1400`, 2026-12-24 | Phase 3 took a fresh 16 MiB backup of `panic` (SHA-256 `b12ae898...`), then as `su` under runtime Permissive wrote 512 zero bytes to `/dev/block/by-name/panic` (`rc=0`, readback matched zero-512 SHA-256 `076a27c7...`), restored from the backup (`rc=0`), and verified the 16,777,216-byte readback matched `b12ae898...`; no active/boot partition was written ([audit](n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)). On stock G3 `1600`/`1400` 2026-12-24, `su` rw opens of `mmcblk0p3`/`p16` were denied under Enforcing and `rc=0` under Permissive, where a backed-up `panic` p3 512-byte zero write returned `rc=0` and p3 was restored/verified byte-exact (`080acf35…`; first 512 B were already zero) ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). | Keep writes gated to backed-up non-critical partitions; recovery path uses `dji_services`. |
| `su:s0` gets `dmesg`, `/proc/kallsyms`, `/proc/iomem` | **LIVE** (stock N3 `0900`/29024, 2026-12-22; G3 `1600`/38460 and `1400`/32055, 2026-12-24) | Under Enforcing, `su` was denied `/sys/fs/selinux/enforce`, `dmesg` (`klogctl`), `/proc/iomem`, `/proc/kallsyms`, `/proc/modules`, `/sys/fs/pstore`, `/sys/kernel/debug` listing and `kptr_restrict`/`dmesg_restrict`/`modules_disabled`, while `dji_services` read `dmesg` (305,147 B), `/proc/iomem`, `/proc/modules` (19), `/sys/kernel/debug`, and saw `/proc/kallsyms` = 0 bytes. Under runtime Permissive, `su` read `dmesg` (315,137 B), `/proc/iomem`, `/proc/modules`, `/sys/fs/pstore` (empty), `/sys/kernel/debug` and the sysctls (`kptr_restrict=0`, `dmesg_restrict=0`, `modules_disabled=0`, `kexec_load_disabled=0`, `perf_event_paranoid=2`), but `/proc/kallsyms` remained **0 bytes** even with full caps; G3 `su` denials were recorded earlier ([G3 scan](../sdr/sparrow2-g3-live-surface-scan.md#5-security-posture-production-unit-root-su-domain)). On stock G3 `1600`/`1400` 2026-12-24 the same Enforcing denials flipped under runtime Permissive to readable `dmesg`/`uptime`/`version`/`iomem`/`modules`/`swaps`/debugfs/zram/sysctls (`modules_disabled=0`, `kptr_restrict=0`, `dmesg_restrict=0`), while `/proc/kallsyms` stayed 0 bytes ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). | `/proc/kallsyms` is not readable via procfs; use a kernel module/kprobe path if symbol lookup is required. |
| `su:s0` gets `ptrace` (`gdbserver`/`strace`) | **LIVE** (read-only attach/peek/detach; `dji_sys`/code injection untested) — stock N3 `0900`/29024, 2026-12-22; G3 `1600`/38460 and `1400`/32055, 2026-12-24 | Under runtime Permissive as `su` (`CapEff=CapPrm=CapBnd=0000003fffffffff`; `su` shell `PR_GET_DUMPABLE=1`; targets `coredump_filter=0x23`; no seccomp; all processes share mnt/net/pid/user namespaces), the static `ptrace_probe` performed `PTRACE_ATTACH`/`waitpid`/`PTRACE_PEEKDATA`/`PTRACE_DETACH` on a scratch `sleep` process and on `dji_glasses` (pid 898): `attach=ok`, `peek=...`, `detach=ok`, target alive after. No `dji_sys` pause or code/register modification; `CONFIG_SECURITY_YAMA` absent ([audit](n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)). On stock G3 `1600`/`1400` 2026-12-24, `su` attach to both scratch `sleep` and `sys_perf_monitor` (pid 2249 on 1600, pid 2260 on 1400) returned `EACCES` under Enforcing and `attach/wait/getregset/peek/detach rc=0` under runtime Permissive (target alive) ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). | Read-only probe validated; injection/patch and `dji_sys` remain untested/gated. |
| `dji_services` `module_load` under Enforcing | **LIVE** (N3 `0900`/29024, 2026-12-22; G3 `1600`/38460 probe 2026-12-23 and one-shot toggle 2026-12-24; G3 `1400`/32055 one-shot toggle 2026-12-24) | `dji_services` loaded the hardened one-shot permissive/enforcing modules and a resident GPL v2 no-op from a `system_file`-labelled ext4 image mapped via `dmslice` under stock Enforcing; `rmmod` unloaded the no-op cleanly. On stock G3 `1600`/`1400` 2026-12-24 the target `ab38460`/`ab32055` one-shot permissive/enforcing modules loaded from the labelled ext4 carrier via `n3_selinux.py` and toggled the mode (`SELinux: Permissive`/`Enforcing`) with no resident module ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). The same no-op failed `insmod` from `/tmp` (`u:object_r:dji_services_tmpfs:s0`) and `/data/local/odji` (`system_data_file`), each with `avc: denied { module_load }` and `permissive=0`. | Carrier confirmed for `dji_services`; direct non-ext4 loading after `enable` (permissive) and functional/GPL-kprobe modules remain untested. |
| A loaded `.ko` can use `ioremap`/`memremap` and `kallsyms_lookup_name` to inspect `/dev/unrd`, OP-TEE/SCMI (`scmi_shmem@fffef200`) and hidden LSM hooks | **HYPOTHESIS** | No repository evidence of such a module or those reads. PR #92 proves one freestanding module can load on N3 `0900` through the labelled-ext4 image and resolve its six specific symbols (`prepare_kernel_cred`, `override_creds`, `revert_creds`, `filp_open`, `filp_close`, `kernel_write`). Verified N3 `0900` `production_kernel_Image.bin` exports (**STATIC**): `__ksymtab` `0xffffffc010e2ecc8..0xffffffc010e4e7f8` (5,410 non-GPL exports) and `__ksymtab_gpl` `0xffffffc010e4e7f8..0xffffffc010e6a140` (4,707 GPL-only exports); non-GPL exports include `__ioremap`, `memremap`, `__put_cred`, `prepare_kernel_cred`, `override_creds`, `revert_creds`, `kernel_write`, `input_register_handler` and 18 `dji_display_*` symbols (`deinit`, `init`, `mode_duplicate`, `mode_equal`, `port_ctrl`, `set_crop`, `set_fcolor`, `set_frame_offset`, `set_input_src`, `set_peaking`, `set_proc_area`, `set_scale`, `set_timing`, `set_timing_gen`, `set_zebra`, `start`, `stop`, `wait_vsync`); GPL-only exports include `register_kprobe`, `usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams`, `usb_submit_urb` and `pwm_request`. `kallsyms_lookup_name` exists in kallsyms at `0xffffffc010147c68` but is not exported; with `CONFIG_KPROBES=1` and GPL-exported `register_kprobe`, a GPL-compatible module can resolve arbitrary kallsyms symbols via a kprobe (**HYPOTHESIS** until built/tested). `put_cred` is `static inline` in `include/linux/cred.h`; only `__put_cred` is exported. SCMI mailbox `scmi_shmem@fffef200` is recorded on G3 (**LIVE** [sparrow2-g3-live-surface-scan](../sdr/sparrow2-g3-live-surface-scan.md#3-host-soc-inventory-the-goggle-main-board-not-the-radio-die)); `/dev/unrd` and OP-TEE/TZASC remain as documented. Secure-world/EL3 boundaries are not changed by AP SELinux. | Verify symbol export type and `Module.symvers`/headers for the target build; build a GPL-compatible or otherwise valid test module with exact vermagic and struct layout; load it, register a passive kprobe if testing symbol resolution, confirm return values/dmesg, and compare `/dev/unrd`/SCMI/OP-TEE reads without touching secure devices. |
| `/dev/mem` is a permissive shortcut | **DISPROVEN** | N3 `/dev/mem` System-RAM reads return `EPERM` even as root; `/dev/fmem` is read-only (`EINVAL` on write); `/proc/kcore` and `/dev/kmem` are absent ([n3-sd-card-os](../firmware/n3-sd-card-os.md), [sparrow2-maskrom-and-bootrom](../sdr/sparrow2-maskrom-and-bootrom.md#what-is-readable)). The inspected embedded configs (N3 `0900`, G3 `1400`/`1600`) have no `CONFIG_STRICT_DEVMEM` or `CONFIG_IO_STRICT_DEVMEM`; N3 `0900` has `CONFIG_DEVMEM_ADDR_LIMIT=1` and `CONFIG_DJI_STRICT_MEM=1`, while G3 `1400`/`1600` have `CONFIG_DJI_STRICT_MEM=1` without `CONFIG_DEVMEM_ADDR_LIMIT` (N3 `1000` `autoconf.h` was previously found identical to `0900`). The N3 SD-OS permissive logs (**LIVE**, 2026-12-20, not stock PR #92) and the Phase 3 stock PR #92 permissive run (2026-12-22: `dd if=/dev/mem` -> `Operation not permitted`, `/dev/fmem` write -> `Invalid argument`) show no new memory primitive ([audit](n3-runtime-permissive-live-audit.md#2-procsysfsdebugfs-and-driver-surface)). On G3 `1600`/`1400` 2026-12-24, 4 KiB offset-0 reads of `/dev/mem` and `/dev/fmem` returned `rc=0` under **both** Enforcing and runtime Permissive (not a permissive-only difference; useful-range reads and writes were not tested) ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). | No new write primitive; keep `/dev/fmem` read-only. |
| Privileged hardware limits are bypassed | **DISPROVEN** | Boot chain packages use `PRAK` RSA-3072/TBIE and an inner efuse-keyed layer; RPMB is write-once; `/system` is dm-verity `restart_on_corruption`; Secure world/TZASC/OP-TEE and radio-die BootROM/mask ROM are separate from AP SELinux. See [lk-boot-and-slot-fallback](lk-boot-and-slot-fallback.md), [crypto-and-containers](crypto-and-containers.md), [rescue-matrix](rescue-matrix.md). N3 SD-OS permissive logs (**LIVE**, 2026-12-20, not stock PR #92) likewise report no key material and unchanged TA/TZASC behavior. | No AP software test is expected to change these boundaries. |

**Embedded config evidence for the surfaces above** (inspected N3 `0900` and G3
`1400`/`1600`; N3 `1000` `autoconf.h` was previously found identical to `0900`;
**STATIC**):

- Built-in (`=1`) on both families: `CONFIG_USB_VIDEO_CLASS`,
  `CONFIG_USB_VIDEO_CLASS_INPUT_EVDEV`, `CONFIG_USB_USBNET`,
  `CONFIG_USB_NET_CDCETHER`, `CONFIG_USB_NET_RNDIS_HOST`,
  `CONFIG_USB_NET_CDC_EEM`, `CONFIG_USB_NET_CDC_NCM`,
  `CONFIG_USB_NET_QMI_WWAN`, `CONFIG_USB_NET_CDC_SUBSET`, `CONFIG_USB_ACM`,
  `CONFIG_USB_SERIAL`, `CONFIG_USB_SERIAL_OPTION`, `CONFIG_USB_HID`,
  `CONFIG_INPUT_UINPUT`, `CONFIG_INPUT_EVDEV`, `CONFIG_PWM_SYSFS`,
  `CONFIG_GPIO_SYSFS`, `CONFIG_USB_CONFIGFS`, `CONFIG_USB_CONFIGFS_F_UVC`,
  `CONFIG_USB_CONFIGFS_F_UAC1`, `CONFIG_USB_CONFIGFS_F_FS`, `CONFIG_KPROBES`,
  `CONFIG_DEBUG_FS`, `CONFIG_SECURITY_SELINUX_DISABLE` and
  `CONFIG_SECURITY_WRITABLE_HOOKS`.
- N3 `0900` additionally has `CONFIG_INPUT_EVBUG`, `CONFIG_RT_MON`,
  `CONFIG_RT_THROTTLE_MON`, `CONFIG_OFFCPU_TRACE`, `CONFIG_LTCMON`,
  `CONFIG_DJI_KEE_ISR_MONITOR`, `CONFIG_DJI_REG_TRACER`,
  `CONFIG_DJI_POWER_MONITOR`, `CONFIG_DDR_TRACE`, `CONFIG_DJI_BPF`,
  `CONFIG_DRM_DJI`, `CONFIG_DRM_DJI_VOP_V4` and `CONFIG_VIDEO_DJI_VTX`.
  G3 `1400`/`1600` have `CONFIG_DJI_BPF` and `CONFIG_DRM_DJI` but not
  `CONFIG_RT_MON`; the other N3-only options are not claimed for G3.
- Absent: `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`, `CONFIG_FUNCTION_TRACER`,
  `CONFIG_TRACEPOINTS`, `CONFIG_TRACING`, `CONFIG_USB_MON`,
  `CONFIG_BLK_DEV_IO_TRACE`, `CONFIG_SECURITY_YAMA`, `CONFIG_RT_GROUP_SCHED`,
  `CONFIG_DEBUG_CREDENTIALS`, `CONFIG_BLK_DEV_RAM`, `CONFIG_BLK_DEV_LOOP`,
  `CONFIG_STRICT_DEVMEM` and `CONFIG_IO_STRICT_DEVMEM`. Tracefs, ftrace,
  tracepoints and usbmon are therefore not compiled in; passive module kprobes
  remain feasible with a GPL-compatible module via `register_kprobe` (§3.2).
  `CONFIG_ZRAM` is present only on G3 `1400`/`1600` (absent on N3 `0900`/`1000`).
- Specific USB serial/network drivers absent: `CONFIG_USB_SERIAL_FTDI_SIO`,
  `CONFIG_USB_SERIAL_CP210X`, `CONFIG_USB_SERIAL_PL2303`,
  `CONFIG_USB_SERIAL_CH341`, `CONFIG_USB_RTL8152`,
  `CONFIG_USB_NET_AX88179_178A`, `CONFIG_USB_CATC`, `CONFIG_USB_KAWETH` and
  `CONFIG_USB_PEGASUS`; out-of-tree `rtl88xxau` is also not present.
- Built-in config was **STATIC**; Phase 3 live audit (2026-12-22) confirmed the
  running stock kernel registers `cdc_acm`, `cdc_ether`, `rndis_host` and
  `uvcvideo` under `/sys/bus/usb/drivers`, has `/sys/class/pwm/pwmchip0`,
  `/dev/uinput` (`10:223`, `/proc/misc` 223), and `/sys/class/video4linux`
  `video1..20` (DJI VOP `vdev*` nodes, not a bound UVC camera); 19 modules were
  loaded in `/proc/modules` ([audit](n3-runtime-permissive-live-audit.md#2-procsysfsdebugfs-and-driver-surface)).
- Module signing (`CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE`,
  `CONFIG_MODVERSIONS`) is absent, so signing is not enforced by this config;
  `CAP_SYS_MODULE`, `module_load`/SELinux policy and matching vermagic/ABI are
  still required. `kheaders.ko` exists as a module but does not ship
  `Module.symvers` or `.config`.

**Credential cleanup:** `put_cred()` is `static inline` in
`include/linux/cred.h` and is not exported; only `__put_cred` is a non-GPL
export. Do not declare or call an extern `put_cred`. For the PR #92 credential
leak, either reproduce the inline refcount semantics using the target headers'
`struct cred`/`usage` layout (`CONFIG_DEBUG_CREDENTIALS` absent), or keep the
documented one-shot leak; calling `__put_cred` directly requires correct refcount
handling.

## 2.3 N3 `1300`/G3 state-dir and transport follow-up (STATIC/HOST, 2026-12-25)

The live `1300` final-state capture shows `ls: /data/local/tmp: Permission
denied` from root `su`; live SDR bring-up used `ODJI_STAGE_DIR=/data/local/odji`.
`mods/api.h` now implements `odji_state_dir()`/`odji_state_path()`/
`odji_state_file()` (`ODJI_STATE_DIR`, then `/data/local/odji` when present and
legacy absent/denied, else `/data/local/tmp/odji`), the loader and mods use
them, and host tools accept `--dev-state`/`ODJI_STATE_DIR`. `vendor_push.py`
now selects `19/31` or the stock `sys_perf` hook shell (`--transport auto|rce|
sys_perf`, base64 root-shell staging when `adb push` is denied, fixed mount
option parsing); `safe_restore.py --auto` remains `19/31`-only. These are
host-tested changes; live `/vendor` mod bring-up and permissive tests on `1300`
remain gated. `boot-adb.sh`/`mute-ui.sh`/`odji-ui.sh` honor the same state dir
and fall back to `/data/local/odji`; `n3_rescue.py` hook names and
`perma_root_fast.py` asset/kill-switch handling are covered by
`tools/root/tests/test_n3_persistence_static.py`.

## 3. Kernel-module ABI and tooling

### 3.1 PR #92 module pattern

Source: [n3_selinux_mod.c](../../tools/root/n3_selinux_mod.c), [n3_selinux_build.sh](../../tools/root/n3_selinux_build.sh), [n3_selinux.py](../../tools/root/n3_selinux.py).

| Aspect | Implementation / limit | Evidence |
|---|---|---|
| Build | Freestanding object: no kernel headers, no libc, `-ffreestanding -fno-pic -mgeneral-regs-only -ffixed-x18`, etc.; accepts `--target` (verified `kheaders.ko` vermagic table for N3 `0900`/`1000` and G3 `1400`/`1600`), `--vermagic` or `--stock-ko`; `--modules-only` skips dmslice/image; emitted vermagic checked when `readelf` is available | **STATIC/REPLAY** `n3_selinux_build.sh`; [Phase 6 offline targets](phase6-offline-targets.md) |
| Module struct | Hardcodes N3 `struct module` layout: `MODULE_SIZE 0x380`, name `0x18`, init `0x188`, exit `0x330`; declares its own `__this_module` blob in `.gnu.linkonce.this_module`; includes required `.plt`, `.init.plt`, `.text.ftrace_trampoline` sections | **STATIC** `n3_selinux_mod.c:43-47,67-85,101-105` |
| Real-header build chain | Extracting each `kheaders.ko` and compiling a minimal GPL v2 module against real `include/linux/module.h`/`struct module` reproduces `sizeof(struct module) 0x380`, `name` `0x18`, `init` `0x188`, `exit` `0x330`, the three arm64 placeholder sections and target vermagic for N3 `0900`/`1000` and G3 `1400`/`1600`; zero undefined symbols for a no-op fixture | **REPLAY/STATIC** host build [kernel module build chain](kernel-module-build-chain.md) |
| Credential/file calls | Calls `prepare_kernel_cred(0)`, `override_creds`, `filp_open("/sys/fs/selinux/enforce")`, `kernel_write`, `filp_close`, `revert_creds`; returns `-ECANCELED` from init so `insmod` prints `Operation canceled` and nothing stays resident | **STATIC** `n3_selinux_mod.c:32-37,49-63`; **LIVE** N3 `0900` [selinux-and-injection](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module) |
| `selinux_state` claim | The module does **not** patch a hardcoded `selinux_state` address; it writes the selinuxfs `enforce` file through kernel credentials. It still depends on exported symbols, exact vermagic, kernel ABI/config and the hardcoded N3 struct-module offsets. | **STATIC** `n3_selinux_mod.c:55-59`; correction to "exported symbols only" |
| `.modinfo` | `license=MIT`, `name=n3_selinux_mod`, `depends=`, `import_ns=VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver`, `vermagic=...` | **STATIC** `n3_selinux_mod.c:93-99` |
| License / future symbols | The six symbols used here resolved on N3 `0900` with `license=MIT` (**LIVE**). Future modules cannot assume other symbols are non-GPL; a non-GPL module cannot normally resolve `EXPORT_SYMBOL_GPL` symbols, and symbol exports/CRCs must be checked per build. N3 `0900` export tables are verified in §3.2: 5,410 non-GPL and 4,707 GPL-only exports; `kallsyms_lookup_name` is not exported, while `register_kprobe`, USB and `pwm_request` examples are GPL-only. `kheaders.ko` does not ship `Module.symvers` or `.config`. | **STATIC**; future-symbol use **HYPOTHESIS** |
| Credential cleanup | Phase 2.1 replaces the leak with inline usage decrement on verified offset 0 + `__put_cred()` only when usage reaches zero; `put_cred()` is `static inline`, only `__put_cred` is exported (non-GPL), and `__put_cred` is called only after correct refcount handling. `kernel_write`/`filp_close` errors are checked; success still returns `-ECANCELED`. | **STATIC/REPLAY** target headers + mock-kernel tests; **LIVE** load of the hardened one-shot modules on stock N3 Enforcing (`enable`/`disable`, no resident module, no crash) [hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22) |
| Persistent/resident modules | PR #92 is a one-shot toggle only. It returns an error and calls no exit cleanup; a resident module needs init returning success, a keep/load path, and a controlled unload/cleanup path. | **STATIC** `n3_selinux_mod.c:49-65`; **LIVE** resident GPL v2 no-op loaded from the labelled ext4 carrier under stock N3 Enforcing (`/proc/modules` `Live`, then clean `rmmod`) [hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22); **LIVE** G3 `1600` stock Enforcing probe module load/unload [Phase 6 §7](phase6-offline-targets.md) |
| Target scope | `target_profiles.py` defines N3 `0900`/`1000`/`1100`/`1300` and G3 `1400`/`1600` device/version/build/vermagic/transport profiles. `n3_selinux.py` auto-detects or accepts `--target`, validates immutable device + build identity and warns when mutable runtime `dji.prop.external_version` differs, checks both built module vermagics for `enable`/`disable` before transport and again before load, and uses the `19/31` RCE on N3 `0900` or the `sys_perf` hook transport on N3 `1000`/`1100`/`1300` and G3 `1400`/`1600`. N3 `1000` was live-validated on 2026-12-23 (Phase 6 §8), N3 `1300` on 2026-12-24 (Phase 6 §11), and G3 `1600`/`1400` on 2026-12-24 including runtime toggle/LSM comparison and live CLI `status` auto-detection; all are live-enabled. N3 `1100` is live-validated with `ab35808` modules/image (Phase 6 §12, 2026-12-26). G3 `1500` has no public artifact/profile (only an `ODJI-sd-builder` metadata profile, no firmware included). A G3 `1600` SD-OS (Permissive) read-only audit/pivot (§6), stock **Enforcing** carrier audit/probe module load (§7), G3 `1600` runtime toggle/LSM (§9), G3 `1400` slot-2 audit/toggle/LSM/return (§10), N3 `1000` rehearsal/rollback (§8) and N3 `1300` live validation (§11) succeeded live on 2026-12-23/24. | **STATIC/REPLAY** + **LIVE** N3 `1000`/`1300`, G3 `1600` SD-OS/stock Enforcing/runtime-permissive, G3 `1400` slot-2 runtime-permissive audits [Phase 6 offline targets](phase6-offline-targets.md) |

`n3_selinux_build.sh` packages both `.ko` files in a 4 MiB ext4 image labelled
`n3_selinux`, with each `.ko` carrying on-disk `security.selinux =
u:object_r:system_file:s0` so `dji_domain` may load it (`module_load` allow,
`plat_pub_versioned.cil:4207`). Phase 2.1 hardening and its host/module tests
are recorded in [n3_selinux hardening](n3-selinux-hardening.md); the tests cover
host geometry, slice decisions, hashes, ext4 label round-trip, dmslice C
helpers, module ELF/behavior and target cred-header layouts; no device module is
executed by the host suite (`tools/root/tests/test_n3_selinux*.py`).

### 3.2 `kheaders.ko` and full kallsyms

Offline read-only inspection of the extracted firmware trees found
`kheaders.ko` in every available N3 build (`0112`, `0200`, `0300`, `0400`,
`0500`, `0600`, `0900`, `1000`) and G3 build (`0029`, `0100`, `0200`, `0300`,
`0900`, `1000`, `1300`, `1400`, `1600`) (**STATIC**). No public G3 `1500`
artifact was available; local checks found only the `ODJI-sd-builder` metadata
profile (no firmware included). Each file's `.modinfo` has `name=kheaders`,
`license=GPL v2`, `depends=`, `intree=Y` and a build-specific vermagic:

| Target | Build | Vermagic from `kheaders.ko` |
|---|---:|---|
| N3 `0900` | 29024 | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64` |
| N3 `1000` | 32056 | `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64` |
| N3 `1100` | 35808 | `5.4.123-rt59-g9f5c230d0af7-ab35808 SMP preempt_rt mod_unload aarch64` |
| N3 `1300` | 38448 | `5.4.123-rt59-g4d0cc6697013-ab38448 SMP preempt_rt mod_unload aarch64` |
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
  `CONFIG_SECCOMP_FILTER=1`, `CONFIG_DEBUG_FS=1`, `CONFIG_KPROBES=1`,
  `CONFIG_SECURITY_SELINUX_DISABLE=1`, `CONFIG_SECURITY_WRITABLE_HOOKS=1`.
  The built-in USB/input/PWM/GPIO/configfs list is in §2. All four builds also
  set `CONFIG_DJI_KEE_ISR_MONITOR`, `CONFIG_DJI_REG_TRACER`,
  `CONFIG_DJI_POWER_MONITOR`, `CONFIG_DDR_TRACE`, `CONFIG_DJI_BPF`,
  `CONFIG_DRM_DJI`, `CONFIG_DRM_DJI_VOP_V4` and `CONFIG_VIDEO_DJI_VTX`.
  `CONFIG_INPUT_EVBUG`, `CONFIG_RT_MON`, `CONFIG_RT_THROTTLE_MON`,
  `CONFIG_OFFCPU_TRACE`, `CONFIG_LTCMON` and `CONFIG_DEVMEM_ADDR_LIMIT` are
  N3-only; the full per-build matrix is in
  [DJI kernel subsystems](dji-kernel-subsystems.md).
- `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` and `CONFIG_MODVERSIONS` are
  not defined in these four builds' embedded configs. Module signing is therefore
  not enforced by this config; module loading still requires `CAP_SYS_MODULE`,
  the SELinux `module_load`/path and matching vermagic/ABI. A G3 `1600` GPL v2
  probe module was loaded/unloaded from the labelled carrier on stock Enforcing
  on 2026-12-23 ([Phase 6 §7](phase6-offline-targets.md)); the G3 `1600`
  runtime-permissive one-shot toggle was live-validated on 2026-12-24
  ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)),
  and the G3 `1400` target `ab32055` one-shot toggle was live-validated on
  2026-12-24 in the slot-2 audit ([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
  `kheaders.ko` exists as a module
  but does not ship `Module.symvers` or `.config`.
- Absent on the inspected builds: `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`,
  `CONFIG_FUNCTION_TRACER`, `CONFIG_TRACEPOINTS`, `CONFIG_TRACING`,
  `CONFIG_USB_MON`, `CONFIG_BLK_DEV_IO_TRACE`, `CONFIG_SECURITY_YAMA`,
  `CONFIG_RT_GROUP_SCHED`, `CONFIG_DEBUG_CREDENTIALS`, `CONFIG_BLK_DEV_RAM`,
  `CONFIG_BLK_DEV_LOOP`, `CONFIG_STRICT_DEVMEM` and
  `CONFIG_IO_STRICT_DEVMEM`. Tracefs/ftrace/tracepoints/usbmon are therefore not
  compiled in. Specific USB serial/network drivers
  (`CONFIG_USB_SERIAL_FTDI_SIO`, `CONFIG_USB_SERIAL_CP210X`,
  `CONFIG_USB_SERIAL_PL2303`, `CONFIG_USB_SERIAL_CH341`,
  `CONFIG_USB_RTL8152`, `CONFIG_USB_NET_AX88179_178A`, `CONFIG_USB_CATC`,
  `CONFIG_USB_KAWETH`, `CONFIG_USB_PEGASUS`) and out-of-tree `rtl88xxau` are
  absent. Built-in config was static evidence; Phase 3 live audit (2026-12-22)
  confirmed driver registration (`/sys/bus/usb/drivers/{cdc_acm,cdc_ether,rndis_host,uvcvideo}`),
  `/sys/class/pwm/pwmchip0`, `/dev/uinput` and the 19 loaded modules; the
  `/sys/class/video4linux` nodes are DJI `vdev*` nodes, not a UVC device
  ([audit](n3-runtime-permissive-live-audit.md#2-procsysfsdebugfs-and-driver-surface)).
- `CONFIG_ZRAM` is absent on N3 `0900`/`1000` and `CONFIG_ZRAM=1` appears only on
  G3 `1400`/`1600`. `CONFIG_BLK_DEV_DM=1` and `CONFIG_DM_VERITY=1` are present on
  all four; dm-linear is part of DM core, not a separate config symbol. N3 `0900`
  has `CONFIG_DEVMEM_ADDR_LIMIT=1` and `CONFIG_DJI_STRICT_MEM=1`; G3 `1400`/`1600`
  have `CONFIG_DJI_STRICT_MEM=1` without `CONFIG_DEVMEM_ADDR_LIMIT` (with
  `CONFIG_STRICT_DEVMEM`/`CONFIG_IO_STRICT_DEVMEM` absent as above).
- `include/linux/module.h` is byte-identical across the four inspected builds
  (SHA-256 `19c13f5f…`). `autoconf.h` is identical between N3 `0900` and `1000`
  (SHA-256 `67e1eb21…`) and between G3 `1400` and `1600` (`1f9b97ae…`); the two
  families differ in 18 lines, none in the listed module-layout fields. This
  makes shared `struct module` offsets plausible, but is not a substitute for a
  build/live ABI check (**HYPOTHESIS**).
- N3 `0900` `production_kernel_Image.bin` export tables (**STATIC**):
  `__ksymtab` range `0xffffffc010e2ecc8..0xffffffc010e4e7f8` has 5,410 non-GPL
  exports; `__ksymtab_gpl` range `0xffffffc010e4e7f8..0xffffffc010e6a140` has
  4,707 GPL-only exports. Verified non-GPL exports include `__ioremap`,
  `memremap`, `__put_cred`, `prepare_kernel_cred`, `override_creds`,
  `revert_creds`, `kernel_write`, `input_register_handler` and 18
  `dji_display_*` symbols (`deinit`, `init`, `mode_duplicate`, `mode_equal`,
  `port_ctrl`, `set_crop`, `set_fcolor`, `set_frame_offset`, `set_input_src`,
  `set_peaking`, `set_proc_area`, `set_scale`, `set_timing`, `set_timing_gen`,
  `set_zebra`, `start`, `stop`, `wait_vsync`). Verified GPL-only exports include
  `register_kprobe`, `usb_register_driver`, `usb_alloc_coherent`,
  `usb_alloc_streams`, `usb_submit_urb` and `pwm_request`. `kallsyms_lookup_name`
  exists in kallsyms at `0xffffffc010147c68` but is not exported (no
  `__ksymtab` entry). Because `CONFIG_KPROBES=1` and `register_kprobe` is
  GPL-exported, a GPL-compatible module can resolve arbitrary kallsyms symbols
  through `register_kprobe` (**HYPOTHESIS** until built/tested); ftrace, tracefs
  and usbmon are not compiled in. `put_cred` is `static inline` in
  `include/linux/cred.h`; only `__put_cred` is exported (non-GPL).
- Phase 1 offline verification ([kernel export matrix](kernel-export-matrix.md))
  extends the export check: G3 `1600` production (`kernel_dump_full.img`) has
  5,418 non-GPL / 4,707 GPL-only exports (10,125 total); all 10,117 N3 names are
  retained with 8 G3 additions (`LZ4_*` compress/lossless helpers,
  `dji_iris_rd`, `dji_iris_send_cmd`) and no license changes. G3 `1400`/`1600`
  crash `Image_k2` kernels use PREL32 tables with identical 2,372 non-GPL /
  2,309 GPL-only exports and addresses; they omit `dji_display_*`,
  `register_kprobe` and USB/PWM exports. G3 `1400` production and N3 `1000`
  plaintext kernels were unavailable offline, so those export counts remain
  unverified (`kheaders.ko` only).
- All 18 `dji_display_*` exports have signatures/behavior mapped in
  [DJI kernel subsystems](dji-kernel-subsystems.md), including the static
  observation that `dji_display_wait_vsync` enqueues/dequeues a wait entry with
  no `schedule()` call. The module build chain is verified with real headers
  ([kernel module build chain](kernel-module-build-chain.md)); N3 `0900`
  one-shot and GPL v2 no-op loads/unloads from the labelled ext4 carrier were
  live-validated on stock Enforcing (2026-12-22), while G3, functional drivers
  and kprobe/API paths remain untested ([hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)).

Corrections to the "kheaders + kallsyms means no offset guessing" claim:

- The archive gives exact headers/config for **that build**, so offsets can be
  derived offline instead of guessed; it does not include `Module.symvers` or
  prove symbol availability/licensing. Compiling the real headers reproduces
  `struct module` `0x380` (name `0x18`, init `0x188`, exit `0x330`) across all
  four targets with clang 23 ([module build chain](kernel-module-build-chain.md));
  N3 `0900` GPL v2 no-op load/unload and one-shot module loads were
  live-validated on stock Enforcing (2026-12-22); G3 and non-trivial
  symbol/API paths still need separate validation.
- `kheaders.ko` is itself a loadable module (`CONFIG_IKHEADERS_MODULE=1`), not a
  built-in. Its archive can be extracted offline from the `.ko`; loading it to
  expose `/sys/kernel/kheaders.tar.xz` requires the same module-load policy,
  `CAP_SYS_MODULE`, and vermagic path as any other module, and has not been live-tested.
- Full kallsyms exists in the kernel image (`CONFIG_KALLSYMS_ALL=1`; N3 `0900`
  image has 85,855 decoded symbols in [n3-sd-card-os](../firmware/n3-sd-card-os.md);
  G3 `1400`/`1600` crash-kernel kallsyms are documented in
  [zv902-firmware-matrix](../firmware/zv902-firmware-matrix.md)), but `/proc/kallsyms`
  is denied to `su` on N3/G3 and was still 0 bytes in the N3 SD-OS
  permissive evaluation (**LIVE**, 2026-12-20, not stock PR #92).
  Access to symbols through a module is not established for arbitrary symbols:
  `kallsyms_lookup_name` is not exported, so a non-GPL module cannot resolve it
  directly, while `CONFIG_KPROBES=1` plus GPL-only `register_kprobe` makes a
  kprobe-based lookup feasible for a GPL-compatible module (**HYPOTHESIS**; not
  yet built/tested).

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
expected to restore root ADB on `1000`; the 2026-12-23 live rehearsal booted
`1000` slot 1 (root obtained via the DCS tar traversal, not a pre-armed boot
hook), validated the `sys_perf` hook transport, `dmslice`, module load and
restore, and rolled back cleanly to `0900` slot 2 (post-rollback `19/31` `e8` +
`boot-adb.sh` restored root ADB); a boot-time pre-armed perma-root test on
`1000` itself remains untested ([N3 SDR baseline §12](../sdr/n3-sdr-baseline.md#12-n3-1000--0900-rollback-and-sys_perf-hook-ordering-2026-12-23)).

"Only a new vermagic is needed" is **not established** and is incomplete for
the current tool:

- The `1000` `kheaders.ko` vermagic is `...-ab32056`; its embedded config and
  `module.h` match `0900` (**STATIC**), and live `ab32056` module loads were
  validated on stock `1000` Enforcing on 2026-12-23 (Phase 6 §8).
- `n3_selinux.py` now selects profiles by device/version/build and uses the
  `sys_perf` hook transport on N3 `1000` instead of the closed `dji_blackbox 19/31`
  RCE; the transport, dmslice install and `ab32056` module build are
  host/offline-verified ([Phase 6 offline targets](phase6-offline-targets.md)).
  `19/31` is closed by the `1000` whitelist
  ([n3-root-and-persistence](n3-root-and-persistence.md)); `su` does not have
  the `module_load` or `vendor_file` write path under Enforcing. The `1000`
  sys_perf transport, shell, slice carrier and module load were live-validated
  on 2026-12-23; the `0x54/0x30` md-upgrade route remains untested.
- `1100` and `1300` OTA packages are `UFIE`-encrypted offline, but the on-device
  `dji_fw_verify` oracle produced verified plaintext trees for both on
  2026-12-24 ([crypto-and-containers](crypto-and-containers.md),
  [ZV300 1100/1300 plaintext](../firmware/zv300-1100-1300-plaintext.md)). N3
  `1300`/38448 (`ab38448`) was live-validated for `status`/`enable`/`disable`/
  `restore` on 2026-12-24 (Phase 6 §11); N3 `1100`/35808 (`ab35808`) passed the
  full `status`/`enable`/`disable`/`restore` closure live on slot 1 on
  2026-12-26 (Phase 6 §12). Do not assume module compatibility without the profile and
  vermagic checks.

## 4. Goggles 3 applicability

Offline CIL/config comparisons (**STATIC**) and repository live evidence:

| Target | Kernel / `kheaders.ko` | Policy and load path | `su` `/blackbox` write and pivot | Status |
|---|---|---|---|---|
| N3 `0900`/29024 | `...g9f5c230d0af7-ab29024`; present | `dji_domain` → `system_file_28_0` `module_load`; platform CIL identical to G3 1400, vendor CIL differs | N/A (tool runs as `dji_services` via `19/31`) | **LIVE** PR #92 |
| N3 `1000`/32056 | `...g9f5c230d0af7-ab32056`; present | policy byte-identical to `0900` | `sys_perf` hook survives; `19/31` closed | **LIVE** 2026-12-23: `sys_perf` shell/`dmslice`/permissive+enforcing module load/restore and zeroed/verified slice ([Phase 6 §8](phase6-offline-targets.md#8-n3-1000-live-validation-2026-12-23)) |
| G3 `1400`/32055 | `...g9f5c230d0af7-ab32055`; present | `plat_sepolicy.cil` and `plat_pub_versioned.cil` byte-identical to N3; `dji_domain` includes `dji_services`; `module_load` allow same; `su` has no `module_load` | `/blackbox(/.*)?` is `system_data_file`; `su_28_0` has file/dir RW/create on `system_data_file_28_0`; `sys_perf_monitor` retains unquoted `busybox tar` sink (same binary as 1600, hash `c3a570eb…`) | **STATIC** for policy/sink + **LIVE** stock G3 `1400` slot-2 Enforcing audit, `status`/`enable`/`disable`/`restore` runtime toggle, Enforcing/Permissive LSM-wall comparison and live CLI `status` 2026-12-24 ([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)); `g3-1400` live-enabled (`live_selinux_tool=True`) |
| G3 `1500`/35808 | Not verified; no public firmware artifact known (local recheck 2026-12-24 found only the ODJI-sd-builder metadata profile, no firmware included) | Not verified | Not verified | No public release/profile; a public package or live `1500` unit would be needed |
| G3 `1600`/38460 | `...g4d0cc6697013-ab38460`; present | `plat_pub_versioned.cil` still identical (`33f381bc…`); raw `plat_sepolicy.cil` is absent from the extracted tree (report records it removed with the `159cd277…` hash); `dji_domain` still includes `dji_services`; `vendor_sepolicy.cil` differs from 1400 (`eb249763…`) but `module_load` allow unchanged; `su` still no `module_load` | `su` `system_data_file_28_0` write rule unchanged; `/data/local/odji` is `system_data_file`, `/data/local/tmp` is `shell_data_file`; CIL has no `su` allow on `proc_mounts`/`proc_kallsyms`/`proc_iomem`/`proc_version`, though live stock Enforcing `su` read `/proc/mounts`/`self/mountinfo` | **STATIC** policy + **LIVE** stock G3 `1600` Enforcing carrier audit/probe load 2026-12-23 ([Phase 6 §7](phase6-offline-targets.md)) and runtime `status`/`enable`/`disable`/`restore` toggle + LSM-wall comparison 2026-12-24 ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)); `g3-1600` live-enabled (`live_selinux_tool=True`) |

Offline checks completed:

- G3 `1400` and `1600`: `kheaders.ko` present; embedded `autoconf.h` has no
  `CONFIG_MODULE_SIG`/`FORCE`/`CONFIG_MODVERSIONS`, `CONFIG_STRICT_DEVMEM` or
  `CONFIG_IO_STRICT_DEVMEM`; it has `CONFIG_DJI_STRICT_MEM=1`,
  `CONFIG_BLK_DEV_DM=1`, `CONFIG_DM_VERITY=1`, `CONFIG_ZRAM=1`, `CONFIG_KPROBES=1`,
  `CONFIG_DEBUG_FS=1`, `CONFIG_DJI_BPF=1` and `CONFIG_DRM_DJI=1`, no loop/brd,
  no ftrace/tracepoints/tracing/usbmon/block-io-trace, no Yama and no
  `CONFIG_RT_MON`; `module.h` identical to N3. G3 `1600` production exports
  (5,418/4,707) and G3 `1400`/`1600` `Image_k2` exports (identical PREL32
  2,372/2,309) are verified in [kernel export matrix](kernel-export-matrix.md);
  G3 `1400` production kernel remains unavailable offline.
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
  On the 2026-12-23 stock G3 `1600` Enforcing boot, `su` held full capabilities
  (`0000003fffffffff`), was denied `/proc/uptime|version|kallsyms|iomem|
  modules|swaps`, `dmesg`, selinuxfs reads, debugfs and zram sysfs/device,
  but could read `/proc/cmdline`, `/proc/mounts`, `/proc/self/mountinfo` and
  `/proc/partitions` ([Phase 6 §7](phase6-offline-targets.md)). `ps -A` from
  `su` produced `avc: denied { getattr }` on `dji_services` `/proc/<pid>` entries
  (`permissive=0`) confirming the SELinux LSM wall rather than only a PID
  namespace; the `dji_services` `sys_perf` shell listed 23 matching `dji_*`/
  `sys_perf` processes.
- G3 `1400` mount table shows `/system` on `/dev/block/dm-0` (verity), `/vendor`
  on raw `/dev/block/mmcblk0p16` (read-only); a `dm-linear` slice or `/vendor`
  remount is not automatically implied by the presence of dm-verity.

Open G3 checks (live unless marked offline):

1. **Read-only capability/policy audit — DONE for G3 `1600` (LIVE 2026-12-23)
   and G3 `1400` (LIVE 2026-12-24, §10):** both builds showed `su` and
   `dji_services` `CapEff=CapPrm=CapBnd=0000003fffffffff`, no
   seccomp/NoNewPrivs; `su` was denied selinuxfs reads, `/proc/uptime`,
   `/proc/version`, `/proc/kallsyms`, `/proc/iomem`, `/proc/modules`,
   `/proc/swaps`, `dmesg`, debugfs and zram sysfs/device, while
   `/proc/mounts`/`/proc/self/mountinfo`, `/proc/cmdline`, `/proc/partitions`,
   `kexec_load_disabled=0`, `perf_event_paranoid=2` and `/data/local/odji`
   (0777) were readable; `dji_services` saw `modules_disabled=0`,
   `kexec_load_disabled=0`, `kptr_restrict=0`, `dmesg_restrict=0`,
   `permissive=0` denials for `su` and `/proc/kallsyms` 0 bytes. Live vendor
   slots were read (`38460` active p15 on the 2026-12-23 slot-1 boot, `32055`
   inactive p16; on the 2026-12-24 slot-2 boot active p16 `32055` / inactive
   p15 `38460`), both with a bitmap-free all-zero 124 MiB slice; stock zram was
   active swap on both builds ([Phase 6 §7](phase6-offline-targets.md),
   [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
   `dji.prop.external_version` was absent live on both (only a mismatch warning;
   identity uses device + build).
2. **Bootstrap test on an owned/sacrificial G3 with backup — DONE (LIVE stock
   G3 `1600` Enforcing, 2026-12-23; slot-2 `1400` confirmed 2026-12-24):** `su`
   armed the 16 `sys_perf` hooks and `sys_perf_monitor` executed them as
   `u:r:dji_services:s0`; the loopback TCP shell confirmed
   `Enforcing`/`enforce=1`, performed a two-domain `/vendor` flat-file
   create/read/delete (cleaned, `ro`), opened inactive vendor
   `mmcblk0p16`/`vendor_2` read-write, mapped the inactive slice with `dmslice`,
   mounted a `n3_selinux`-labelled ext4 image and loaded/unloaded the G3-built
   GPL v2 `opendji_probe.ko` (`insmod_rc=0`, `/proc/modules Live`, `rmmod_rc=0`);
   the same module from `/data/local/odji` (`system_data_file`) was denied
   `module_load` (`permissive=0`). Cleanup zeroed and verified the slice, matched
   the inactive-slot raw SHA to the pre-test backup, removed helper/mount/dm,
   listener/hooks/forward ([Phase 6 §7](phase6-offline-targets.md)). The
   2026-12-24 slot-2 `1400` boot reproduced DUML root ADB, the `sys_perf` shell
   (21.6 s), two-domain `/vendor` dmslice install, inactive p15 slice mapping
   and `ab32055` permissive/enforcing module toggle + restore (§10).
3. **G3 module build test — DONE for `1600` and `1400` (LIVE toggles
   2026-12-24):** the G3 `1600` GPL v2 `opendji_probe.ko` was built with
   `build_kernel_module.py` against the archived `ab38460` `kheaders.ko` and
   loaded/unloaded from the labelled carrier under stock Enforcing on
   2026-12-23; the target `ab38460` and `ab32055` `n3_selinux_mod` one-shot
   permissive/enforcing modules were loaded through `n3_selinux.py` on
   2026-12-24, toggling both stock `1600` and stock slot-2 `1400` units
   `Enforcing -> Permissive -> Enforcing` with no resident module ([Phase 6
   §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
   [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
   G3 `1500` has no public artifact/vermagic (metadata profile only).
4. **LSM-wall test if permissive is reached on G3 — DONE (LIVE stock G3 `1600`
   and slot-2 `1400`, 2026-12-24):** on both builds, Enforcing vs runtime
   Permissive comparison: `su` `ps -A` went from 279/278 lines and 0 `dji_*`
   matches (with `/proc/<dji_pid>` denied) to 318/316 lines including
   `dji_*`/`sys_perf` and `/proc/<dji_pid>` readable (`comm=sys_perf_monito`,
   attr `u:r:dji_services:s0`), with the same PIDs as `dji_services` and
   shared pid/mnt/user namespaces; `shmget(0xDA000000)` went from `EACCES` to
   the existing id 0 / 4,208,640 B segment matching `/proc/sysvipc/shm`;
   attempted `@/duss/mb/*` connects went from 0/8 to 8/8 `rc=0`; read-only
   `ptrace` attach/peek/detach on `sys_perf_monitor` went from `EACCES` to
   `rc=0` (target alive); non-restart `reboot()` probe went from `EPERM` to
   `EINVAL`/`CAD_ON rc=0` (CIL `su_28_0` lacks `sys_boot`; no restart issued);
   `su` rw opens of `mmcblk0p3`/`p16` went from denied to `rc=0` with a
   backed-up `panic` p3 zero write/restore verified (`080acf35…`); `dmesg`,
   `/proc/iomem|modules|swaps|uptime|version`, sysctls, debugfs and zram became
   readable while `/proc/kallsyms` stayed 0 bytes; `/dev/mem` and `/dev/fmem`
   4 KiB offset-0 reads returned `rc=0` in **both** modes. The PID namespace
   was not the barrier; it was the SELinux LSM wall ([Phase 6
   §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
   [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
   Unverified: G3 `1500`/`35808` has no public artifact (metadata profile only).

## 5. Storage and bootstrap alternatives

| Option | Evidence / status | Use and limits |
|---|---|---|
| Inactive vendor slot 4 MiB slice at 124 MiB + dm-linear + `dmslice` in active `/vendor` | **LIVE** N3 `0900` PR #92 and Phase 2.2 hardened full flow (2026-12-22, stock Enforcing `dji_services`, active `mmcblk0p16`/inactive `mmcblk0p15`, slice zeroed/verified by restore); **LIVE** G3 `1600` stock Enforcing carrier probe (2026-12-23, active `mmcblk0p15`/inactive `mmcblk0p16`, slice zeroed/verified and inactive raw SHA matched the backup; [Phase 6 §7](phase6-offline-targets.md)); **LIVE** G3 `1600` full `n3_selinux.py enable`/`disable`/`restore` runtime toggle (2026-12-24, inactive p16 slice mapped/written/zeroed, p16 raw SHA matched backup; [Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)); **LIVE** G3 `1400` slot-2 full `enable`/`disable`/`restore` toggle (2026-12-24, inactive p15 slice mapped/written/zeroed, p15 raw SHA matched fresh backup; [Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)); **STATIC** code; image labelled `n3_selinux`, modules `system_file`; ext4 has `EXT4_FS_SECURITY=1`; loop absent, DM core present | Current default. Requires `su` remount `/vendor` plus `dji_services` flat write (two-domain push), `dji_services` block-device open and device-mapper ioctls. Writes inactive vendor slot (persistent until `restore`) and leaves `dmslice` in active `/vendor` (persistent until `restore`; absent-dmslice restore temporarily reinstalls/removes it). LK is encrypted: whether a fallback boot checks the inactive vendor image is unknown; crash-counter slot fallback can swap active/inactive roles. Run `restore` before OTA/factory reset. |
| G3 vendor 4 MiB slice at 124 MiB | **LIVE read-only dumps** (2026-12-23, stock G3 `1600` slot 1 active): active `mmcblk0p15` 144 MiB ext4 SHA-256 `f561be42…` at that audit (`38460` vendor, free 21,715 blocks) and inactive `mmcblk0p16` SHA-256 `bc17ea35…` (`32055`/1400 vendor, free 22,552 blocks); both have a bitmap-free all-zero 4 MiB slice at 124 MiB (`bb9f8df6…`); `dmslice` mounted and loaded a G3 probe module from the inactive slice. **LIVE full runtime toggle** (2026-12-24): `enable` wrote the `n3_selinux` image into the inactive slice and `restore` returned it to zero `bb9f8df6…`, p16 raw `bc17ea35…`; active `/vendor` had pre-existing `/vendor/tinkerglass` (18 entries) and p15 raw changed to `ab609fa1…` from ext4 metadata/temporary helper. **LIVE full G3 `1400` slot-2 toggle** (2026-12-24): active p16 1400 vendor raw at boot `72378419…` (pre-switch slot-1 backup `bc17ea35…`, boot metadata drift) -> post-test `782b8336…` (helper metadata drift; `build.prop` `8ac06fe5…`, 17 entries unchanged); inactive p15 raw matched fresh backup `dcca1d67…`, slice zero `bb9f8df6…`; p14 system `49406225…` equaled offline 1400 `system.img`. **STATIC** G3 `1400` OTA `vendor.img` and older `vendor_fixed.img` images agree ([G3 storage/init offline](../firmware/g3-storage-init-offline.md)) | Same `dm-linear` geometry fits both live G3 `1600` slots; `g3-1600` and `g3-1400` are live-enabled after 2026-12-24 (`live_selinux_tool=True`). Inactive slot here is an older `1400` vendor image despite slot 1 running `1600`; on the slot-2 1400 boot the roles reverse (p16 active, p15 inactive). N3 `1000` OTA `vendor.img` also has a verified all-zero 124 MiB slice (`125bf541…`). |
| Dedicated Linux-FS-GPT ext4 partition on microSD (`mmcblk1p*` on stock N3) | Raw ext4 image writes to SD partitions via `dji_services` were **LIVE** in the N3 SD-OS deployment (`N3BOOT`/`N3ROOT`/`N3VENDOR`, read-back hashes matched; 2026-12-18 [n3-sd-card-os](../firmware/n3-sd-card-os.md#bench-status-and-next-checks)). N3 vold does not recognize Linux-FS GUIDs (hybrid-card vold behavior needs a spare-card bench). A dedicated 4 MiB module-carrier partition + direct mount is **HYPOTHESIS** | No eMMC writes for the carrier; card can be removed/swapped; card must be present and partition unmounted. Direct mount without dm-linear still needs a live SELinux label/mount check: ext4 stores `security.selinux`, but mount permission/context and vold interactions under Enforcing are unverified. Card naming can change in an eMMC-less SD-OS boot (`mmcblk0` in the saved evaluation). Needs `CAP_SYS_ADMIN`/policy mount permission in the loading domain. |
| `panic` partition (GPT p3, 16 MiB) | **STATIC** partition role: p3, 16 MiB (`ptn_panic=0x0002000000,0x0001000000` in stock cmdline; live restore record in [2026-12-12-to-15](../log/2026-12-12-to-15.md)); `REHEARSE_SAFE = {"panic"}` in [safe_restore.py](../../tools/safe-restore/safe_restore.py) line 93; kpanic/kexec crash-dump sink, not a boot-chain/A-B partition ([update-engine-repair](update-engine-repair.md#8-upgrade-panic-and-meta_raw-partitions-q6); [rescue-matrix](rescue-matrix.md) mode 10). Phase 3 (2026-12-22) live-tested `su` raw write under runtime Permissive and restored the partition byte-exact from a fresh 16 MiB backup ([audit](n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)). | Card-less eMMC fallback if avoiding the vendor slots. Writing a 4 MiB image overwrites crash dumps (`Image_k2`/kpanic data) and may conflict with the active kpanic sink; back it up with `safe_restore.py` and keep gates. Not a boot-chain brick vector in the inspected evidence, but not preferred over the inactive vendor slice. |
| `/dev/ram0` (brd) | **DISPROVEN** as built-in on N3 `0900`/`1000` and G3 `1400`/`1600`: embedded `autoconf.h` has no `CONFIG_BLK_DEV_RAM`/`_MODULE` | Do not rely on `/dev/ram0`; no device evidence. |
| `/dev/zram0` | N3 `0900`/`1000`: **DISPROVEN** (no `CONFIG_ZRAM`). G3 `1400`/`1600`: **STATIC** `CONFIG_ZRAM=1`; stock `product_config.sh` configures `/dev/block/zram0` as 150M lz4 swap (priority 100) and resets it on boot; **LIVE** stock G3 `1600`/`1400` Enforcing confirmed active swap (`/proc/swaps` `partition` size 153596 KiB, used 93696 KiB on 1600 and 83200 KiB on 1400, priority 100; `disksize=157286400`, `comp_algorithm=... [lz4]`, `size=307200`, `/dev/block/zram0` present; [Phase 6 §7](phase6-offline-targets.md), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). Live Enforcing `mkswap`/`swapon` and carrier reuse remain untested | Not a free carrier: stock init assigns it to swap and resets it each boot; any reuse needs a separate reversible test plan. |
| `tmpfs` or `/data/local/*` direct `insmod` after permissive | **HYPOTHESIS** (conditional); **LIVE** negative under Enforcing (N3 and G3) | Under stock N3 Enforcing (2026-12-22), `dji_services` `insmod` of the GPL v2 no-op from `/tmp` (`u:object_r:dji_services_tmpfs:s0`) and `/data/local/odji` (`system_data_file`) failed with `avc: denied { module_load }` (`permissive=0`); the same negative was confirmed on stock G3 `1600` Enforcing from `/data/local/odji` (2026-12-23; [Phase 6 §7](phase6-offline-targets.md)). Permissive may remove the SELinux `module_load`/read checks, so a subsequent `.ko` need not be on a `system_file`-labelled ext4 image **if** `CAP_SYS_MODULE` is effective, vermagic/struct ABI matches, the helper/path is executable/readable with DAC and no `modules_disabled`, and the module file is accessible. Still no capability/DAC bypass; `/data/local/tmp` is `su`-executable on N3, `/data/local/odji` is the G3 `system_data_file` path, and mount `noexec` flags still apply to the `insmod` helper. Not tested with a second module while Permissive; permissive still resets on reboot. |

Direct mounting an ext4 image without `dm-linear` needs a live SELinux
label/mount check; `dm-linear` over an already-mounted partition fails `EBUSY`
([selinux-and-injection](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module)).
`dmslice`'s fail-closed mounted-device refusal was live-tested as `dji_services`
under stock Enforcing on N3 `0900` (2026-12-22, `/dev/block/mmcblk0p16` and its
`vendor_2` alias) and on G3 `1600` (2026-12-23, `/dev/block/mmcblk0p15` and its
`vendor` alias). The inspected N3 `0900`/`1000` and G3 `1400`/`1600` embedded
configs have no `CONFIG_BLK_DEV_LOOP` or `CONFIG_BLK_DEV_RAM`; `CONFIG_ZRAM=1`
is present only on G3 `1400`/`1600`. Storage config checks are therefore
offline-resolved for those builds; live G3 `1600` raw reads confirm both slots
have a free all-zero 124 MiB slice and zram is active swap. The inactive
vendor-slot carrier is **LIVE** under stock Enforcing on N3 `0900` and G3
`1600`; spare-microSD direct mount, `panic` and carrier reuse of zram still need
live tests.

## 6. Safety, persistence and security limits

| Item | Limit / action |
|---|---|
| SELinux mode volatility | Mode lives in RAM; reboot returns Enforcing. The module returns `-ECANCELED` and is not resident. Re-run `n3_selinux.py enable` after each boot (no new writes if artifacts remain). |
| Persistent artifacts | `dmslice` stays in active `/vendor/n3_selinux_dmslice` and the 4 MiB image stays in the inactive vendor slot at 124 MiB until `restore`. `disable` changes only the runtime mode and verifies the slice SHA-256 against the host-built image. `restore` always inspects the inactive slice, zeroes/verifies only its own labelled image, refuses foreign data, and removes `dmslice` in a `finally` cleanup; when `dmslice` is absent it temporarily installs the host-built helper from `--build`, inspects the slice, and removes the helper again. The absent-dmslice path was live-validated on stock N3 Enforcing including a simulated partial-cleanup recovery ([hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)). Run `restore` before OTA/factory reset and verify. |
| Slot fallback / crash counter | Repeated abnormal resets increment LK `crash_counter`; past the encrypted-LK threshold LK may switch slots. If the active/inactive vendor roles swap before `restore`, the old slice/dmslice may be missed and LK's fallback treatment of the vendor image is unreadable. Keep a current `safe_restore` kit and check `unrd` counters; avoid unnecessary resets. |
| Verified boot / boot chain | Never write `/system` (`dm-verity restart_on_corruption`), `mmcblk0rpmb` (write-once), or `boot0`/`boot1`/`env` outside `safe_restore` gates. AP bootloader/kernel packages are PRAK RSA-3072/TBIE and inner efuse-keyed; no AP BootROM recovery exists. |
| Secure world | AP SELinux permissive does not alter EL3/TrustZone/OP-TEE, TZASC, CryptoCell, efuse/OTP or RPMB. N3 `/dev/mem` System-RAM reads remain blocked even under permissive, consistent with `CONFIG_DJI_STRICT_MEM=1` and N3 `0900` `CONFIG_DEVMEM_ADDR_LIMIT=1` (`CONFIG_STRICT_DEVMEM`/`CONFIG_IO_STRICT_DEVMEM` absent); `/dev/fmem` is read-only, `/proc/kcore` is absent. On G3 `1600`/`1400` a 4 KiB offset-0 read of `/dev/mem` and `/dev/fmem` returned success in both Enforcing and runtime Permissive (2026-12-24; useful-range reads/writes untested), so it is not a permissive-only primitive. The N3 SD-OS permissive evaluation (**LIVE**, 2026-12-20, not stock PR #92; [N3 SD-OS permissive evaluation](../firmware/n3-sd-os-selinux-permissive.md)) found no key material and unchanged TA behavior. |
| Root shell exposure | `n3_selinux.py` starts `busybox nc -ll -p 4444 -e /system/bin/sh &` in `dji_services`: an unauthenticated uid-0 shell bound to all interfaces, not just USB/RNDIS. The N3 `0900` busybox v1.26.2 `nc` has no `-s <bind-address>` option; Phase 2.1 documents this residual exposure and hardens stop (`pkill -9 -f 'nc -ll -p 4444'; exit` + RCE fallback on N3 `0900`). On the N3 `1000` sys_perf transport, arming uses 16 `/blackbox/system/sys_perf/{0..3}` hook filenames through root ADB, the host reaches the listener via a loopback `adb forward`, exact hook paths are removed after use/on failure and stop has no RCE fallback. A host crash/interruption can still leave the listener running until reboot; treat TCP 4444 as an open root listener and stop it explicitly. |
| Tool scope / cleanup | Tool profiles cover N3 `0900` (live RCE transport), N3 `1000` (live-validated `sys_perf` transport, 2026-12-23: full `status`/`enable`/`disable`/`restore`, dmslice, `ab32056` module loads, zeroed/verified slice, clean `/vendor` `ro`), N3 `1300` (live-validated `sys_perf` transport, 2026-12-24: full `status`/`enable`/`disable`/`restore`, dmslice, `ab38448` module loads, zeroed/verified slice, clean `/vendor` `ro`), N3 `1100` (live-validated `sys_perf` transport, 2026-12-26 slot-1 boot: full `status`/`enable`/`disable`/`restore`, dmslice, `ab35808` module loads, zeroed/verified slice, clean `/vendor` `ro`; Phase 6 §12), and G3 `1600`/`1400` (live-validated `sys_perf` transport, 2026-12-24: full `status`/`enable`/`disable`/`restore`, dmslice, target `ab38460`/`ab32055` one-shot modules, Enforcing/Permissive LSM-wall comparisons, zeroed/verified slice, clean `/vendor` `ro`, live CLI status auto-detection; 1400 via backed-up slot-2 switch/return). G3 `1500` has no public artifact/profile (metadata only). Target identity uses device + build incremental and warns when runtime `dji.prop.external_version` is stale/absent. Stock G3 `1600`/`1400` Enforcing carrier audits and probe/toggle module loads are **LIVE** (2026-12-23/24, [Phase 6 §7](phase6-offline-targets.md), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)); runtime toggle/LSM comparisons are **LIVE** (2026-12-24, [Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). Both built module `.modinfo` vermagics are checked against the selected profile for `enable`/`disable` before transport and again before load; modules and `dmslice` are build/hardware-specific. On sys_perf dmslice failure/MD5 mismatch the unverified helper is removed before the read-only remount; leaving a verified `dmslice` in `/vendor` still modifies the active partition until `restore`, and the listener, hook files and `/vendor` `rw` state should be checked after any failed run. |

## 7. PR #92 code review follow-ups (static code check)

This table records the pre-Phase 2.1 PR #92 review state. Phase 2.1 and the
Phase 2.2 live validation fixed the code items and confirmed the hardened flow
on stock N3 Enforcing; the "Proposed follow-up" column is historical, and the
current status is in [n3_selinux hardening](n3-selinux-hardening.md).

| Item | Status | Evidence | Proposed follow-up |
|---|---|---|---|
| `n3_selinux_mod.c` leaks a `struct cred` reference per switch | **Confirmed** (`STATIC`) | `prepare_kernel_cred(0)` returns a referenced cred; `override_creds`/`revert_creds` release the override reference, but no cleanup is called (`n3_selinux_mod.c:49-63`). Small one-shot leak per enable/disable. `put_cred()` is `static inline` in `include/linux/cred.h` and is not exported; only non-GPL `__put_cred` is exported. | Do not declare or call an extern `put_cred`. Either reproduce the inline refcount semantics using the target `struct cred`/`usage` layout (`CONFIG_DEBUG_CREDENTIALS` absent), or keep the documented one-shot leak; calling `__put_cred` directly requires correct refcount handling. Also check `kernel_write`/`filp_close` results and keep the error-return pattern. |
| `n3_selinux_dmslice.c` fails open if `/proc/mounts` cannot be opened | **Confirmed** (`STATIC`) | `mounted()` returns `0` on `fopen` failure (`n3_selinux_dmslice.c:48-51`), so the mounted-device guard is skipped. | Fail closed (return error) if the mount table cannot be read; use `/proc/self/mountinfo`/`stat` major:minor or `st_rdev` comparison instead of path strings. |
| `dmslice` compares `/proc/mounts` source strings instead of `st_rdev` | **Confirmed** (`STATIC`) | `strcmp(src, dev)` (`n3_selinux_dmslice.c:52-57`) misses symlink/canonical aliases and escaped paths. | Resolve device numbers via `stat` and compare `st_rdev` with mountinfo major:minor; still reject a mounted device. |
| `dmslice` buffer alignment | **Confirmed potential issue** (`STATIC`) | `static char buf[BUFSZ]` (`n3_selinux_dmslice.c:26-27`) is cast to `struct dm_ioctl *` and `struct dm_target_spec *`; C only guarantees char alignment. | Align to `_Alignof(struct dm_ioctl)` (or use an aligned union) and assert offsets/alignment. |
| `dmslice` `strtoull`/endptr/errno and range checks | **Confirmed** (`STATIC`) | `strtoull(argv[5], NULL, 0)` and `strtoull(argv[6], NULL, 0)` (`n3_selinux_dmslice.c:90`) ignore `endptr`/`errno`, accept negative/wrapped values and do not check `start + len` against device size. | Validate full numeric strings, reject negatives/overflow, query device size and reject out-of-range slices. |
| `n3_selinux.py` `vendor_slot_inactive()` is loose | **Proposed / confirmed current looseness** (`STATIC`) | `vendor_slot_inactive()` (`n3_selinux.py:144-158`) matches mount source string to `readlink` outputs; does not require the active source to equal one slot, distinct slot targets, or a block device; fails closed in some alias cases but can be ambiguous. | Resolve active device by major:minor or canonical target, require exactly two distinct slot devices and one active match, validate block nodes; handle `/proc/mounts` denial/readability explicitly (static CIL has no direct `su` `proc_mounts` allow, but live stock G3 `1600` `su` read `/proc/mounts`/`self/mountinfo`; see [Phase 6 §7](phase6-offline-targets.md)). |
| `dmslice_is_installed()` should use `test -x` | **Proposed / confirmed current behavior** (`STATIC`) | Checks substring `n3_selinux_dmslice` in `ls /vendor/n3_selinux_dmslice` (`n3_selinux.py:180-182`), not executable regular file. | Test `-x` (and `-f`) on the exact path; use failure to trigger reinstall/restore. |
| `2>&1` over `nc -e` / remote stderr | **Confirmed** (`STATIC`) | `services_shell_start()` starts `nc ... -e /system/bin/sh` without putting the remote shell's stderr on the socket (`n3_selinux.py:61-82`); `services_shell_run()` returns only socket output, so command errors are not visible to the host. | Redirect remote stderr at the shell/command level (for example send `exec 2>&1` or wrap commands), not merely host-side; verify error output and timeouts. |
| Warning if `remount,ro /vendor` fails | **Confirmed** (`STATIC`) | `mount_vendor_ro()` ignores `vp.shell` return/check (`n3_selinux.py:170-172`); cleanup swallows exceptions (`:383-391`). `vendor_push.py:262-263` warns in its own path, but the SELinux tool does not. | Check return and mount options; print a clear warning if `/vendor` is not `ro`, and avoid reporting success with `/vendor` left `rw`. |
| Unauthenticated TCP 4444 root shell / `dmslice` in active `/vendor` | **Confirmed security/cleanup considerations** | `services_shell_start` binds all interfaces, uid 0, no auth (`n3_selinux.py:61-82`); `dmslice` is installed into active `/vendor` and persists until `restore` (`:50,185-188`). `restore` early-returns if `dmslice` is absent, leaving the image (`:350-368`). | Bind/restrict the helper to the USB network or use authenticated/short-lived execution; stop and verify the listener; make `restore` also clean its slice if the marker/dmslice is present/missing as appropriate; verify `/vendor` ro afterwards. |

The PR #92 implementation itself is unchanged by this review. Phase 2.1 applied the hardening fixes for the code items above (module cred cleanup/write checks, dmslice fail-closed mountinfo/alignment/range checks, Python strict slot/install checks, remote stderr, remount warnings, disable SHA check, restore without dmslice, CI test wiring). Phase 2.2 fixed the live-discovered absent-dmslice restore bug (temporary helper install from `--build` with guaranteed removal) and the `vendor_push` RCE length guard, and validated the full flow, dmslice mountinfo/`BLKGETSIZE64`/mounted refusal, ext4 `module_load`, resident no-op and negative non-`system_file` paths on stock N3 Enforcing. TCP 4444 bind restriction remains limited by the stock busybox `nc` (no `-s`) and is documented; live runs verified the port closed after each command. See [n3_selinux hardening](n3-selinux-hardening.md). Separate tooling consistency fixes in earlier Phase 0 updated `install_mods.py`, `memfd_probe.c` and `tools/README.md`.

## 8. Prioritized validation plan

1. **STATIC (offline; mostly completed in Phase 1):** embedded
   `autoconf.h`/`module.h`/vermagic are checked for N3 `0900`/`1000` and G3
   `1400`/`1600`; module signing/MODVERSIONS absent, brd/loop absent, zram only
   G3 `1400`/`1600` (configured as stock swap), strict devmem absent with
   `DJI_STRICT_MEM=1` (plus N3 `0900` `DEVMEM_ADDR_LIMIT=1`), no
   ftrace/tracepoints/tracing/usbmon. Export tables, real-header build chain,
   DJI subsystem map and G3 storage/init checks are in
   [kernel export matrix](kernel-export-matrix.md),
   [kernel module build chain](kernel-module-build-chain.md),
   [DJI kernel subsystems](dji-kernel-subsystems.md) and
   [G3 storage/init offline](../firmware/g3-storage-init-offline.md) and
   [Phase 6 offline targets](phase6-offline-targets.md) (profiles, exact-vermagic
   module builds, CIL/sys_perf/config checks). The 2026-12-23 live stock G3
   `1600` follow-up read both `vendor`/`vendor_2` slots read-only (both zero
   124 MiB slices) and live-validated the G3 carrier/`module_load` path
   ([Phase 6 §7](phase6-offline-targets.md)); the 2026-12-24 live G3 `1600`
   session closed the runtime-permissive toggle and LSM-wall comparison
   ([Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)),
   and the 2026-12-24 G3 `1400` slot-2 audit/toggle/LSM session with slot-1
   return ([Phase 6 §10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
   Remaining gaps: G3 `1500`/`35808` has no public artifact (metadata
   profile only), and the N3 `1000` live plaintext export-table check is open.
2. **LIVE N3 `0900` (owned/bench, backup + `safe_restore` + rescue armed):**
   Phase 2.2 (2026-12-22) completed the hardened `status`/`enable`/`disable`/
   `restore` flow, `dmslice` mountinfo/`BLKGETSIZE64`/mounted refusal, ext4
   `module_load`, resident GPL v2 no-op load/unload, and negative `module_load`
   from tmpfs/`/data/local/odji` on stock Enforcing. Phase 3 (same day)
   completed the capability/namespace audit for `su`, `dji_services`,
   `dji_glasses`, `dji_sys`, `dji_media_server` and `dji_blackbox`;
   `dmesg`/`/proc/iomem`/`/proc/modules`/pstore/debugfs/sysctl access, read-only
   `ptrace` of `dji_glasses`, backed-up `panic` write/restore, `kexec -c -l/-u`
   load/unload and direct `LD_PRELOAD` of `resource-redirect` from
   `/data/local/tmp/odji` and tmpfs; `/proc/kallsyms` remained 0 bytes and
   `mount --bind` returned `EINVAL` even under Permissive
   ([audit](n3-runtime-permissive-live-audit.md)). Remaining: load a
   GPL-compatible passive kprobe test module to validate symbol resolution
   (**HYPOTHESIS** until built/tested); controlled `kexec -e`/reboot only with
   recovery prepared; BackgroundRecord live start/landing and UI `dji_glasses`
   preload relaunch; capture AVC and `restore`.
3. **LIVE N3 `1000`/`1300` (closed 2026-12-23/24; Phase 6 §8/§11):** Phase 6
   implemented the `sys_perf` transport, `ab32056`/`ab38448` target builds and
   profile/vermagic checks ([Phase 6 offline targets](phase6-offline-targets.md)).
   Stock `1000` Enforcing ran the full `status`/`enable`/`disable`/`restore`
   flow through the 16-hook shell, `dmslice` and `ab32056` modules and rolled
   back to `0900` slot 2 (§8; [N3 SDR baseline §12](../sdr/n3-sdr-baseline.md#12-n3-1000--0900-rollback-and-sys_perf-hook-ordering-2026-12-23)).
   Stock `1300` (`ab38448`) ran the same full flow and restored the vendor
   slice on 2026-12-24 (Phase 6 §11). N3 `1100` (`ab35808`) ran the same full
   `status`/`enable`/`disable`/`restore` flow live on slot 1 on 2026-12-26
   (Phase 6 §12).
   The on-device fw_verify oracle also produced verified plaintext `1100`/`1300`
   trees ([ZV300 1100/1300 plaintext](../firmware/zv300-1100-1300-plaintext.md)).
4. **LIVE G3 `1600` and `1400` (closed 2026-12-23/24; §7, §9 and §10):**
   Phase 6 prepared offline G3 build profiles (`ab32055`/`ab38460`) and the
   `sys_perf` transport scaffold ([Phase 6 offline targets](phase6-offline-targets.md)).
   On 2026-12-23 the G3 `1600`/38460 SD-OS (Permissive) audit/pivot (§6) was
   followed by a stock **Enforcing** audit (§7): root ADB via DUML
   `0x1b/0x07/0x64`, `su` read/write denials, `dji_services` shell with
   `Enforcing`/`enforce=1`, harmless 16-hook pivot, two-domain `/vendor`
   flat-file write, live raw vendor-slot reads (active p15 `38460`, inactive p16
   `32055`; both zero 124 MiB slices), `dmslice` mapping, G3-built GPL v2
   `opendji_probe.ko` load/unload from the labelled ext4 image (negative
   `system_data_file` load denied), stock zram active swap, and clean return to
   `G3SDADB` SD OS. On 2026-12-24 the stock G3 `1600` session (§9) ran the
   target `ab38460` one-shot toggle through `n3_selinux.py`
   (`status`/`enable`/`disable`/`restore`) and closed the Enforcing vs
   Permissive LSM-wall comparison (ps/`/proc`, namespaces, SysV shm, DUSS
   abstract sockets, reboot/CAP_SYS_BOOT probe, proc/sysctl/dmesg/debugfs/zram,
   ptrace, backed-up `panic` write/restore), with live CLI `status`
   auto-detection. On 2026-12-24 the G3 `1400` session (§10) took fresh
   env/boot0/boot1/p15/p16 backups, switched env/EXT_CSD to slot 2, booted
   stock `1400`/32055, ran the read-only audit + target `ab32055` one-shot
   toggle + same LSM-wall comparison + live CLI `status`, then switched back to
   slot 1, removed the marker and returned to `G3SDADB` SD OS. Both `g3-1600`
   and `g3-1400` are live-enabled; G3 `1500`/`35808` has no public
   artifact/profile (metadata only).
5. **Storage checks (config resolved offline; runtime live tests remain):**
   the N3 inactive vendor-slot carrier is **LIVE** under stock Enforcing
   (2026-12-22). Validate a dedicated SD Linux-FS ext4 partition direct mount
   under the target domain (spare card, backup, no eMMC write); validate the
   `panic` option only after a `safe_restore` backup and with kpanic awareness;
   test G3 zram only as a separate read-only/initialization experiment. Never
   touch `/system`, RPMB, or `boot0`/`boot1`/`env`.
6. **Review follow-ups (Phase 2.1/2.2):** host/C/Python tests, inline-equivalent
   credential cleanup (`__put_cred` only on zero refcount; no extern `put_cred`),
   checked `kernel_write`/`filp_close`, hardened dmslice and stricter Python
   checks are implemented in [n3_selinux hardening](n3-selinux-hardening.md);
   Phase 2.2 live-validated them on stock N3 Enforcing and fixed the
   absent-dmslice restore path (temporary helper install/removal) and the
   `vendor_push` 254-byte RCE guard.

**Phase 2.2 live validation (2026-12-22):** after removing the persistent SD-OS
autoboot carrier from the N3 and booting stock `0900`/29024 Enforcing, the
hardened `n3_selinux.py` completed `status`/`enable`/`disable`/`restore` with
the 4 MiB inactive-vendor-slot image and static dmslice. `dmslice` mapped /
removed a read-only 4 MiB slice as `dji_services`, refused the mounted active
vendor device and its by-name alias, and `restore` zeroed/verified the slice;
the absent-dmslice restore path was fixed live (temporary helper install from
`--build`, guaranteed removal, simulated partial-cleanup recovery). A resident
GPL v2 no-op module loaded/unloaded cleanly from the `system_file`-labelled ext4
carrier under Enforcing, while the same module was denied `module_load`
(`permissive=0`) from tmpfs and `/data/local/odji`. Earlier partial smoke in the
SD-card OS permissive `su:s0` context also loaded/unloaded the no-op from tmpfs
and mapped a read-only slice. G3 `1600` stock Enforcing carrier audit and GPL v2
probe module load/unload were completed live on 2026-12-23 ([Phase 6
§7](phase6-offline-targets.md)), and the G3 `1600`/`1400` runtime-permissive
toggles, live CLI `status` and wider capability/kallsyms/ptrace/block-write
comparisons were completed live on 2026-12-24 ([Phase 6
§9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
Spare-microSD dedicated partition, `panic` carrier and vold/USB tests remain
pending; G3 `1500`/`35808` has no public artifact (only the `ODJI-sd-builder`
metadata profile) ([n3_selinux
hardening](n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)).

**Phase 3 stock full-surface audit (2026-12-22):** [N3 runtime-permissive live
audit](n3-runtime-permissive-live-audit.md) recorded full capabilities
(`0000003fffffffff`), no seccomp/NoNewPrivs, shared namespaces and capability
state for `su`, `dji_services`, `dji_glasses`, `dji_sys`, `dji_media_server` and
`dji_blackbox`; Enforcing vs Permissive proc/dmesg/iomem/kallsyms/modules/pstore/
debugfs/sysctl access; built-in driver registration (`cdc_acm`/`cdc_ether`/
`rndis_host`/`uvcvideo`, `/dev/uinput`, PWM); `kexec -c -l/-u`; a backed-up
512-byte `su` block write to `panic` and byte-exact restore; read-only
`ptrace` attach/peek/detach of `dji_glasses`; and real `LD_PRELOAD`
`resource-redirect` (`RTLD_NEXT`) from `/data/local/tmp/odji` and tmpfs.
`mount --bind` returned `EINVAL` even under Permissive for both `su` and
`dji_services` on this kernel; BackgroundRecord live start/landing, UI
`dji_glasses` preload relaunch, passive kprobe module and spare-SD/panic carriers
remain pending.

**Absorbed N3 SD-OS evidence:** [N3 SD-OS permissive evaluation](../firmware/n3-sd-os-selinux-permissive.md)
(2026-12-20; scoped **LIVE** evidence from the SD-OS permissive boot, not the stock
PR #92 toggle, including the raw logs cited above) and 2026-12-21/22 live N3 SD-OS
display/backlight, PWM, media-storage and hardware-H.264-encode telemetry
([display & compositor](../mods-and-ui/display-compositor-and-ui.md#4-live-n3-display-backlight--interrupt-profile-2026-12-21-sd-os-090029024),
[analog DVR design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles)).
