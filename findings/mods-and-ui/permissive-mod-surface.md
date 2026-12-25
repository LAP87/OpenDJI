# Permissive-Mode Injection Surface and Kernel-Module Opportunities

**Scope:** Validation of a third-party summary about the runtime SELinux-permissive
surface added with PR #92, and assessment of proposed kernel-module work for display,
input, buzzer and DVR on the Goggles N3.

**Device/build and method:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`,
Android 9 (API 28), kernel `5.4.123-rt59`; repository review on 2026-12-22 based on
`research/phase3-stock-live-audit` (`origin/main` including PR #92 `971e737`,
PR #93, PR #94, Phase 2.2 live validation and the Phase 3 stock live audit).
Kernel configuration facts come from embedded `autoconf.h` in `kheaders.ko`
(N3 `0900`, G3 `1400`/`1600`) and export facts from the N3 `0900` production
kernel `__ksymtab`/`__ksymtab_gpl` (**STATIC**). Phase 3 live results on stock
N3 Enforcing/Permissive (2026-12-22) are in the
[N3 runtime-permissive live audit](../root-and-security/n3-runtime-permissive-live-audit.md);
other live results are cited with their source dates and links.

**Evidence labels** follow [findings/README.md](../README.md#reading-the-evidence):
**LIVE**, **REPLAY**, **STATIC**, **EXTERNAL**, **HYPOTHESIS**, **DISPROVEN**,
**SUPERSEDED**. The external survey's 100 Hz genlock result is G3 evidence and does
not transfer to N3.

**External digital video:** External USB video receivers, capture devices and host
drivers are covered separately in the
[digital-video index](../digital-video/README.md) and
[display bridges](../digital-video/display-path.md); they are not duplicated here.

---

## 1. Status of the reviewed claims

| Claim under review | Status | Repository evidence and correction |
|---|---|---|
| Runtime permissive lets `dji_services` `LD_PRELOAD`/`dlopen` directly from `/data/local/tmp/odji` or tmpfs, removing `/vendor` writes | **LIVE** for the mode switch and direct `dji_services` preload/interposition from both paths (2026-12-22) | Phase 3 live audit ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)): `dji_services` loaded a tiny constructor `.so` into `/system/bin/getprop` and the real `resource-redirect` mod into `/system/bin/toybox cat` via `LD_PRELOAD` from `/data/local/tmp/odji` and `/tmp` under runtime Permissive; the constructor printed `ODJI_PRELOAD_OK` and `resource-redirect` redirected reads with `dlsym(RTLD_NEXT)`. Live N3 labels differ from the earlier label note: `/data/local/tmp` and files created there via adb/`su` are `u:object_r:system_data_file:s0`; `dji_services`-created `/tmp` files are `u:object_r:dji_services_tmpfs:s0` and `/tmp` is tmpfs `rw` without `noexec`. Full UI `dji_glasses` relaunch and the full mod suite were not tested; SELinux remains permissive-only, with DAC/mount flags/seccomp unchanged. |
| All 17/17 mods work this way, including `resource-redirect` with `RTLD_NEXT` | **HYPOTHESIS** for full mod suite; **LIVE** for `resource-redirect` direct preload | Historical offline result is **STATIC** (qemu): 16/17 mods via the reflective ELF loader, with `resource-redirect` excluded because it needs `LD_PRELOAD` for `dlsym(RTLD_NEXT)` ([selinux-and-injection](../root-and-security/selinux-and-injection.md) §3). Current tree has 26 module directories, 22 manifest entries and 9 mods in `mods/Makefile`; do not repeat 17/17. `resource-redirect` requires direct `LD_PRELOAD` (its source and `mod.json`); [`install_mods.py`](../../mods/host/install_mods.py) now uses each mod's `mod.json` `preload` flag (including `resource-redirect` and `duml-probe`) after the fix. Phase 3 built `mod_resource_redirect.so` with NDK r27c and live-tested read redirection via `RTLD_NEXT` from both `/data/local/tmp/odji` and tmpfs as `dji_services`; the full mod suite and UI process relaunch remain untested. |
| `elf_loader.c` is obsolete in permissive mode and can replace the `gps.default.so` patch together with `sys_perf` | **HYPOTHESIS** (conditional) | Historical `elf_loader.c`/`.h` source is not present in this checkout, so the offline 16/17 result cannot be reproduced from this tree. Under Enforcing, `elf_loader` is a `process:execmem` workaround whose live `dji_services` test was still pending. If direct `/data` preload is validated, the reflective loader is unnecessary for that load path; keep it as the Enforcing fallback. `sys_perf` is the working N3 `0900` cold-boot root; `gps.default.so` is a `dji_sys` loader carrier (static artifact + external cold starts; OpenDJI has not booted a patched copy). Permissive itself is runtime-only and does not remove the need for a boot-time root/permissive mechanism ([n3-root-and-persistence](../root-and-security/n3-root-and-persistence.md), §3). |
| RAM `mount --bind` over `buzzer.json` or `media_storage_conf.json`; redirect `BackgroundRecord` from eMMC to SD | **DISPROVEN** for RAM `mount --bind` on stock N3 (2026-12-22); **not supported** by config bind for `BackgroundRecord` | Phase 3 ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)): toybox `mount --bind`/`-o bind` and a direct `mount(2)` helper returned `EINVAL` (errno 22) for directories and files under `/data/local/tmp` and on a fresh tmpfs, from both `su` and `dji_services` under stock Permissive; `mount -t tmpfs` itself succeeded and was unmounted. No bind mount was created and `/system/etc/audio/buzzer.json` was not touched. `BackgroundRecord` hardcodes `/mnt/media_rw/emulated` in `LastDurRemux`/`getPlayBackUrl`; config bind alone cannot redirect it, and live BackgroundRecord start/landing was not triggered in Phase 3 (avoiding eMMC wear; see §4). |
| `ptrace` injection into running `dji_glasses`/`dji_sys` without a USB drop | **LIVE** read-only attach/peek/detach of `dji_glasses`; **HYPOTHESIS** for `dji_sys`/code patch | Phase 3: as `su` under runtime Permissive (`CapEff=CapPrm=CapBnd=0000003fffffffff`, no seccomp, shared namespaces) a static helper performed `PTRACE_ATTACH`/`waitpid`/`PTRACE_PEEKDATA`/`PTRACE_DETACH` on a scratch process and `dji_glasses` (pid 898): all succeeded and the target stayed alive in `u:r:dji_services:s0`. `Dumpable` is not a 5.4 procfs field; `su` shell `PR_GET_DUMPABLE=1`, targets `coredump_filter=0x23`. `CONFIG_SECURITY_YAMA` is absent (**STATIC**). `dji_sys` was not touched and no code/register patch (`odji_patch_bl patch/restore`) was attempted; stopping/pausing `dji_sys` retains documented USB gadget hazards ([n3-duss-event-self-helper](../root-and-security/n3-duss-event-self-helper.md)). |
| VSync-IRQ/genlock on the `boe_ek7930`/`boe_rs035` panel is the biggest latency win | **HYPOTHESIS** | N3 DT defines both `dji,boe_ek7930` and `dji,boe_rs035` with identical 1920×1080@60 timings and live `/proc/display/timing` selects `boe_ek7930_re[native]` ([N3 display/VSync §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)); `boe_rs035_platform_shutdown` appears as a symbol in N3 kernel static analysis ([n3-sd-card-os](../firmware/n3-sd-card-os.md)); N3 SD-OS panel cadence is live (`60.0001 Hz` VSYNC, ~15.51 ms VSYNC→CFG offset; [display-compositor](display-compositor-and-ui.md) §4), while glass-to-glass latency remains unmeasured. N3 `0900` exports 18 non-GPL `dji_display_*` symbols including `dji_display_wait_vsync` and `dji_display_set_timing`/`set_timing_gen` (**STATIC** `__ksymtab`), but using them from a module remains **HYPOTHESIS**. Phase 1 maps all 18 signatures/behaviors and finds no `schedule()` call in `dji_display_wait_vsync` ([DJI kernel subsystems](../root-and-security/dji-kernel-subsystems.md)). The external survey's panel capability gate + VSync genlock is **EXTERNAL** G3 100 Hz only and explicitly excludes N3 60 Hz ([analog-ecosystem-and-borrowables](analog-ecosystem-and-borrowables.md) §3). "Biggest latency win" is not a local N3 measurement. |
| Own hardware overlay (`VIDEO0`/`GRAPH1`) removes CPU3's 2× blit (~442 MB/s) and firmware-sensitive `libew_gls.so` vtable offsets | **STATIC/LIVE** for the blit and G2 `VIDEO0`; **HYPOTHESIS** for N3/G3 overlay; vtable claim conflates paths | The 2-surface CPU blit is recorded as ~442 MB/s of stores and 7–12 % of CPU3 ([analog-intake-chroma-snr](../sdr/analog-intake-chroma-snr.md) §10); `dji_glasses` is pinned to CPU3 by `product_config.sh` ([analog-cpu-re](../firmware/analog-cpu-re.md) §1). N3 display config uses `GRAP0`; the family plane table has `VIDEO0=4` and `GRAPH1=6`; G2 `mod_g2_video0` drives `VIDEO0` live, and N3 synthetic `VIDEO0` was captured by stock NormalRecord. Plane-6 takeover is designed but not implemented or validated on hardware (`test_disp` validation pending). `libew_gls.so` vtable/GOT offsets are used by `menu-inject`, not by the existing `sdr-view`/`analog-menu` overlay path, which uses dmabuf writes plus `duss_hal_display_push_frame` interposition. A kernel module is not required for plane ownership; exported non-GPL `dji_display_*` symbols are API candidates only. |
| A global `input_handler` bypasses denied `EVIOCGRAB` and enables a hardware emergency combo even if `dji_glasses` hangs | **HYPOTHESIS** for handler/injection; **LIVE** device availability | `EVIOCGRAB` denial on N3 is recorded in [input-guard README](../../mods/mods/input-guard/README.md) (E420Z notes). Current `input-guard` v0.2.0 is **LD_PRELOAD GOT/PLT interposition** of `EwBspKeyEventProcess`/`EwBspTouchEventProcess`; the earlier v0.1.0 inline trampoline failed on N3 ([display-compositor-and-ui](display-compositor-and-ui.md) §2). Embedded configs have `CONFIG_INPUT_UINPUT=1`, `CONFIG_INPUT_EVDEV=1` and `CONFIG_KPROBES=1` (**STATIC**), and `input_register_handler` is exported non-GPL. Phase 3 live-confirmed `/dev/uinput` (`10:223`, `/proc/misc` `223 uinput`) and `kprobes/enabled=1`/empty list on stock N3. Userspace `uinput` injection and an in-kernel input handler for observation/emergency combo are both untested; test them against the supported TX and RX radio states with an explicit TX/RX plan. |
| System-wide PWM buzzer control via a kernel module | **LIVE** existing PWM/sysfs path and interposition; **HYPOTHESIS** for direct kernel control | Button beeps use the PWM buzzer via `buzzer_play`/`buzzer_stop` (`libapp_util.so`) and `/system/etc/audio/buzzer.json`; interposition is live-confirmed ([display-compositor-and-ui](display-compositor-and-ui.md) §3, [buzzer-mute](../../mods/mods/buzzer-mute/README.md)). Firmware catalog lists `leds-pwm.ko` and `test_pwm` ([FUNCTION_INDEX](../reversing/FUNCTION_INDEX.md)); `CONFIG_PWM_SYSFS=1` is built-in, N3 `0900` exports `pwm_request` GPL-only (**STATIC**), and Phase 3 live-confirmed `/sys/class/pwm/pwmchip0 -> .../f804c000.pwm0/pwm/pwmchip0` on stock N3. Static audit maps `pwm1` = buzzer, `pwm3` = fan, `pwm6` = CrystalOscillatorObj, `pwm2/4/7` = DT regulators, `pwm0/5` = capture inputs ([N3 display/VSync §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)); direct PWM or register control is untested and a kernel module would need a GPL-compatible license. |
| Zero-copy ION/dmabuf into `codec_h264e_e3t.ko` for DVR | **HYPOTHESIS** | [Analog DVR design](../sdr/analog-dvr-design.md) has host helpers/e2e PASS and live H.264 PAL/NTSC encode on SD-OS plus NormalRecord microSD output; daemon integration and zero-copy/ABI bring-up remain pending. `codec_h264e_e3t.ko`, `codec_h265e_e3t.ko` and test binaries exist in the firmware catalog; device nodes are live and the static ioctl/ION ABI map is in [N3 display/VSync/input/DVR](n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan), while live freestanding capture, buffer format and dmabuf import remain unknown. Live N3 SD-OS `/dev/codec-h264e` and `e3t_h264_testenc` evidence (§4.4) does not close the ioctl/zero-copy questions; zero-copy into `codec_h264e_e3t.ko` remains **HYPOTHESIS**. Stock live DVR uses OMX `vc8000e` from LCDC writeback, not this kernel module path. ION is the legacy Android 9 allocator; no DMA-BUF heaps evidence is present. |
| Bionic `LD_PRELOAD` deadlock rules still apply | **LIVE/STATIC** | Confirmed in [mod-framework-and-bionic](mod-framework-and-bionic.md) §2: early preloaded hooks must be syscall-only, built with NDK r27c API 28/bionic; interposing mods must be in `LD_PRELOAD` and use the same path as `dlopen` to avoid duplicate instances. This is independent of SELinux mode. |

---

## 2. Permissive SELinux: what changes and what does not

The verified switch ([selinux-and-injection](../root-and-security/selinux-and-injection.md)
§4, **LIVE** N3 `0900`/`29024`, 2026-12-21; N3 `1000` 2026-12-23; G3 `1600` and
`1400` 2026-12-24) loads a `system_file`-labelled kernel
module from a read-only ext4 image mapped with `dm-linear`; the module writes `0` or
`1` to `/sys/fs/selinux/enforce` with kernel credentials and returns `-ECANCELED` so
nothing remains loaded. Permissive lasts until reboot; `restore` zeroes the slice
and removes `dmslice`. It requires root ADB and the USB network/blackbox transport.
The module matches one kernel build/vermagic; target profiles pin product,
version, build and transport, both built module vermagics are checked, and both
`g3-1600` and `g3-1400` are live-enabled after the 2026-12-24
runtime-permissive/LSM-wall comparisons; `g3-1500` has no public
artifact/profile (only `ODJI-sd-builder` metadata, no firmware included)
([Phase 6 offline targets](../root-and-security/phase6-offline-targets.md),
[§9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).

**What permissive changes:** SELinux policy denials become audit-only. Labeled
access checks that failed under Enforcing — `dji_services` execute/map on
`system_data_file`, read on `shell_data_file`, `ptrace`, `mounton`, process/file
transitions — no longer return `EACCES` from SELinux.

**What permissive does not change:** Linux capabilities (`CAP_SYS_ADMIN`,
`CAP_SYS_PTRACE`, `CAP_DAC_OVERRIDE`), UID/GID ownership and file mode bits,
seccomp filters, Android linker namespace/permitted-path rules, mount options
(`noexec`, `nosuid`, `nodev`), and mount-namespace visibility. `su` and
`dji_services` processes have different process attributes even when both report
UID 0; do not assume identical capabilities, dumpability or seccomp state. It also
does not change kernel module loading requirements: exact vermagic/ABI,
`CAP_SYS_MODULE` and `module_load`/SELinux still apply. Embedded configs (N3 `0900`,
G3 `1400`/`1600`) have no `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` or
`CONFIG_MODVERSIONS`, so module signing is not enforced by config; `CONFIG_KPROBES=1`
and `CONFIG_DEBUG_FS=1` are present, while `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`,
`CONFIG_TRACEPOINTS`, `CONFIG_TRACING` and `CONFIG_USB_MON` are absent (tracefs and
usbmon are not compiled). `CONFIG_SECURITY_YAMA`, `CONFIG_RT_GROUP_SCHED` and
`CONFIG_DEBUG_CREDENTIALS` are absent (no Yama LSM/`ptrace_scope`; per-cgroup RT files
absent, though global `sched_rt_runtime_us`/`sched_rt_period_us` sysctls still
exist); `CONFIG_SECURITY_SELINUX_DISABLE=1` and `CONFIG_SECURITY_WRITABLE_HOOKS=1`
are present.

### 2.1 Label/access baseline and corrections

| Path | Label recorded in repo | Enforcing baseline (scoped) |
|---|---|---|
| `/data/local/tmp` | `shell_data_file` (G3 CIL); **N3 live 2026-12-22: `system_data_file`** | G3 `38460` CIL matrix: `su` and `dji_services` have no allow rules on `shell_data_file`; `adbd` has full RW ([sparrow2-g3-1600-variants-and-selinux](../sdr/sparrow2-g3-1600-variants-and-selinux.md) §3). N3 notes record `su` execution from `/data/local/tmp` as allowed. Phase 3 live `ls -laZ` on stock N3 `0900` shows `/data/local/tmp`, its `/data/local/tmp/odji` test dir and files created there via adb/`su` carrying `u:object_r:system_data_file:s0` (not `shell_data_file`); under Enforcing `dji_services` could not `module_load`/execute a `system_data_file` there (Phase 2.2), while under runtime Permissive `dji_services` loaded `LD_PRELOAD` `.so`s from there ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)). |
| `/data/local/odji` | `system_data_file` (`system_data_file_28_0`) | `su`: full RW + `map execute execute_no_trans`; `dji_services`: RW + `map` but **no execute/execmod**; live `dji_services` `CANNOT LINK EXECUTABLE ... Permission denied` from `/data` under Enforcing ([mod-framework-and-bionic](mod-framework-and-bionic.md) §2, live 2026-12-02). Phase 3 tested `/data/local/tmp/odji` (observed `system_data_file`); `/data/local/odji` itself was not re-created on stock in this session. |
| `/vendor/*.so` | `vendor_file` | `dji_services` has execute/read/map; `su` can read but cannot write `vendor_file`; flat `/vendor` files are the proven Enforcing mod surface ([selinux-and-injection](../root-and-security/selinux-and-injection.md) §1-§2). |
| tmpfs | `/tmp`: tmpfs `rw,seclabel,relatime,size=32768k` (no `noexec`) | Live N3 Phase 3: files created by `dji_services` under `/tmp` are `u:object_r:dji_services_tmpfs:s0`; `su` cannot create files under `/tmp` under Enforcing; under runtime Permissive `dji_services` loaded `LD_PRELOAD` `.so`s from `/tmp` and executed them (AVC `execute ... dji_services_tmpfs permissive=1`); no `/vendor` write. |

**N3 `1300` state-dir note (STATIC/LIVE, 2026-12-25):** the 2026-12-25 `1300`
final-state capture shows root `su` gets `ls: /data/local/tmp: Permission
denied`; live SDR bring-up therefore used `ODJI_STAGE_DIR=/data/local/odji`.
The mods loader/mods now resolve state via `odji_state_dir()` (`ODJI_STATE_DIR`,
then `/data/local/odji` when present and legacy absent/denied, else
`/data/local/tmp/odji`), host tools accept `--dev-state`/`ODJI_STATE_DIR`, and
`vendor_push.py` selects `19/31` or the stock `sys_perf` hook shell (`1000+`,
`1300`, G3) with base64 root-shell staging when `adb push` is denied. This is
host-tested; live `/vendor` mod bring-up on 1300 remains a gate.

**Corrections to existing notes:** Label claims are build/context-scoped. G3
`38460` CIL rules name `shell_data_file` for `/data/local/tmp`, but on stock N3
`0900` (Phase 3 live `ls -laZ`) `/data/local/tmp` and adb/`su`-created files there
are `u:object_r:system_data_file:s0`; files created by `dji_services` under
`/tmp` are `dji_services_tmpfs`. Under Enforcing both are denied for
`dji_services` execution/module-load; under runtime Permissive both load
`LD_PRELOAD` in `dji_services`. Check `ls -Z` on the actual unit/build before
generalizing ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)).

### 2.2 Injection mechanisms and remaining gates

| Mechanism | What permissive removes | What remains to verify / risk | Status |
|---|---|---|---|
| `LD_PRELOAD` / `dlopen` of mods from `/data/local/tmp/odji` or tmpfs | SELinux `system_data_file`/`dji_services_tmpfs` read, execute, map denials | File mode/ownership and parent traversal; mount `noexec`; `dji_services` UID/capabilities; bionic linker namespace; seccomp; bionic deadlock rule; same-path dedup. `LD_PRELOAD` is resolved before `main`, so a non-UI dynamic binary is not enough to prove `dji_glasses` accepts the path. | **LIVE** for `dji_services` direct load/interpose from both paths (tiny constructor + `resource-redirect`/`RTLD_NEXT`, 2026-12-22); **HYPOTHESIS** for full UI `dji_glasses` relaunch |
| Replacing Enforcing `/vendor` staging and reflective `elf_loader` | SELinux execute/map block that motivated `/vendor` and `process:execmem` | Historical `elf_loader.c`/`.h` source is absent from this checkout, so the offline qemu 16/17 result cannot be reproduced from this tree. Keep `/vendor/*.so` as the proven fallback under Enforcing. Current mod counts: 26 directories, 22 manifest entries, 9 Makefile MODS (not 17/17). `resource-redirect`, `display-hook`, `sounds`, `background`, `input-guard`, `clip-poll`, `duml-probe` require direct `LD_PRELOAD` for symbol interposition; the installer now uses each mod's `mod.json` `preload` flag (covering `resource-redirect` and `duml-probe`). | **STATIC** / **HYPOTHESIS**; Phase 3 live-validated `resource-redirect` from `/data/local/tmp/odji` and tmpfs under Permissive (`dji_services` test binary), full mod suite/UI not tested |
| `mount --bind` over a file (`buzzer.json`, `media_storage_conf.json`) | SELinux `mounton`/file relabel denials (blocked under Enforcing 2026-12-03) | `CAP_SYS_ADMIN` in the caller's user/mount namespace; target visible in the target process's mount namespace; `/system` is dm-verity read-only (a bind does not write the underlying filesystem, but target lookup still applies); mount flags; processes may have cached/opened configs. Diagnostic `mount-test` is not in the Makefile MODS and has no result. Prefer existing interposition mods for UI beeps/read-only resources; `resource-redirect` only redirects read opens (`open`/`fopen`/`access`/`stat`) and never write opens. | **DISPROVEN** on stock N3 even under Permissive: toybox `mount --bind` and direct `mount(2)` returned `EINVAL` for su and dji_services on ext4 and tmpfs, while `mount -t tmpfs` succeeded (Phase 3, 2026-12-22) |
| `ptrace` into `dji_glasses`/`dji_sys` | SELinux ptrace denial; Enforcing restricted `ptrace` on `dji_services` to `crash_dump` | Linux ptrace: same UID and dumpable target or `CAP_SYS_PTRACE`; target `PR_SET_DUMPABLE`; seccomp. `CONFIG_SECURITY_YAMA` is absent in the embedded configs, so there is no Yama LSM/`ptrace_scope` (**STATIC**). `dji_glasses`/`dji_sys` are UID 0 per [ap-entry-surfaces](../root-and-security/ap-entry-surfaces.md); Phase 3 live measured `CapEff=CapPrm=CapBnd=0000003fffffffff`, no seccomp and shared namespaces. Attaching pauses the target: risk to UI health, loader crash guard, watchdogs and USB gadget. `dji_sys` is the duss fork server; stopping it is documented to tear down USB gadget (`2ca3:0020`) requiring a power cycle (2026-12-06), although a later record notes an init restart restored traffic, so treat any pause as high risk and keep a power-cycle recovery path. `odji_patch_bl` is word-checked but not live-tested. | **LIVE** read-only `PTRACE_ATTACH`/`PEEKDATA`/`DETACH` of `dji_glasses` as `su` under Permissive (2026-12-22); **HYPOTHESIS** for `dji_sys`/code patch |
| Resident kernel module (any path) | SELinux `module_load` label gate while permissive; **LIVE** one-shot `n3_selinux_mod.c` and a resident GPL v2 no-op from a `system_file`-labelled ext4 image under stock Enforcing (2026-12-22) | `CAP_SYS_MODULE` in the loading domain; `module_load`/SELinux; exact vermagic/ABI; `kheaders.ko` ships headers/config but no `Module.symvers`/`.config`; embedded configs have no `MODULE_SIG`/`MODULE_SIG_FORCE`/`MODVERSIONS`, so signing is not enforced by config. Under stock Enforcing, `dji_services` loaded/unloaded the GPL v2 no-op from the labelled ext4 image (`/proc/modules` `Live`, clean `rmmod`), while `insmod` from `/tmp` (`dji_services_tmpfs`) and `/data/local/odji` (`system_data_file`) failed with `avc: denied { module_load }` (`permissive=0`). N3 `0900` `__ksymtab`/`__ksymtab_gpl` marks `register_kprobe`, `usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams`, `usb_submit_urb` and `pwm_request` GPL-only, and `__ioremap`, `memremap`, `__put_cred`, `input_register_handler` and 18 `dji_display_*` symbols non-GPL (`put_cred` is `static inline`; only `__put_cred` is exported; `kallsyms_lookup_name` is unexported, kprobe-based resolution **HYPOTHESIS**). `CONFIG_KPROBES=1`/`CONFIG_DEBUG_FS=1`; `CONFIG_KPROBE_EVENTS`/`FTRACE`/`TRACEPOINTS`/`TRACING`/`USB_MON` absent (no tracefs/usbmon). No functional resident driver/display/input/PWM/codec module exists; functional ABI/GPL-symbol/kprobe paths remain untested. | **LIVE** carrier/no-op load; **STATIC/HYPOTHESIS** for functional drivers |
| `gps.default.so` carrier and `sys_perf` | Not a permissive-mode mechanism by itself | `gps.default.so` is loaded in `dji_sys` via `libduml_hal.so` (static artifact; external patched cold boots; OpenDJI has not booted a patched copy). `sys_perf` filename hooks are the working N3 `0900` cold-boot root. Enabling permissive after reboot still requires a boot-time root/exec path; a `/vendor` carrier may be unnecessary for loading mods if direct `/data` preload is validated, but no live test proves replacement. | **STATIC/EXTERNAL** / **HYPOTHESIS** |

---

## 3. Kernel-module opportunity matrix

**Loading constraint (STATIC, LIVE for the switch module and resident no-op):** The existing
`n3_selinux_mod.c` is a freestanding module blob with hardcoded `struct module`
offsets for N3 kernel `5.4.123-rt59`; it writes a sysfs file and returns
`-ECANCELED`. A functional module must match the exact kernel build/vermagic and
ABI, resolve/export symbols, return `0` from init to stay loaded, and be delivered
via a `system_file`-labelled image or another proven load path. Embedded configs
(N3 `0900`, G3 `1400`/`1600`) have no `CONFIG_MODULE_SIG`,
`CONFIG_MODULE_SIG_FORCE` or `CONFIG_MODVERSIONS`, so module signing is not
enforced by config; `CAP_SYS_MODULE` and the `module_load`/SELinux path still apply,
and `kheaders.ko` provides build headers/config but no `Module.symvers` or `.config`.
`CONFIG_KPROBES=1` and `CONFIG_DEBUG_FS=1` are present; `CONFIG_KPROBE_EVENTS`,
`CONFIG_FTRACE`, `CONFIG_FUNCTION_TRACER`, `CONFIG_TRACEPOINTS`, `CONFIG_TRACING`,
`CONFIG_USB_MON` and `CONFIG_BLK_DEV_IO_TRACE` are absent (no tracefs/tracepoints/
usbmon), and `CONFIG_SECURITY_YAMA`/`CONFIG_RT_GROUP_SCHED`/`CONFIG_DEBUG_CREDENTIALS`
are absent (`CONFIG_SECURITY_SELINUX_DISABLE=1` and
`CONFIG_SECURITY_WRITABLE_HOOKS=1` are present; global `sched_rt_runtime_us`/
`sched_rt_period_us` sysctls still exist). N3 `0900` builds `CONFIG_INPUT_UINPUT=1`,
`CONFIG_INPUT_EVDEV=1`, `CONFIG_INPUT_EVBUG=1`, `CONFIG_PWM_SYSFS=1`,
`CONFIG_GPIO_SYSFS=1`, `CONFIG_RT_MON=1`, `CONFIG_RT_THROTTLE_MON=1`,
`CONFIG_OFFCPU_TRACE=1`, `CONFIG_LTCMON=1`, `CONFIG_DJI_KEE_ISR_MONITOR=1`,
`CONFIG_DJI_REG_TRACER=1`, `CONFIG_DJI_POWER_MONITOR=1`, `CONFIG_DDR_TRACE=1`,
`CONFIG_DJI_BPF=1`, `CONFIG_DRM_DJI=1`, `CONFIG_DRM_DJI_VOP_V4=1` and
`CONFIG_VIDEO_DJI_VTX=1`; G3 `1400`/`1600` have `CONFIG_DJI_BPF=1` and
`CONFIG_DRM_DJI=1` but not `CONFIG_RT_MON` (do not assume the other N3 options on G3).

N3 `0900` production kernel `__ksymtab`/`__ksymtab_gpl` exports mark `register_kprobe`,
`usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams`, `usb_submit_urb`
and `pwm_request` GPL-only; `__ioremap`, `memremap`, `__put_cred`,
`prepare_kernel_cred`, `override_creds`, `revert_creds`, `kernel_write`,
`input_register_handler` and 18 `dji_display_*` symbols (init/deinit plus 16
functions) are non-GPL. `put_cred` is `static inline` in `include/linux/cred.h`
(only `__put_cred` is exported); `kallsyms_lookup_name` is in kallsyms but not
exported, so a GPL-compatible module resolving arbitrary symbols via a kprobe trick
is **HYPOTHESIS** until built/tested. The repo contains no functional kernel module
for display, input, PWM or codec work. All rows below are **HYPOTHESIS** unless
noted; module load can panic or hang the unit.

| Opportunity | Baseline evidence | Expected benefit (hypothesis) | Risk / caveats | First validation step |
|---|---|---|---|---|
| **Display: VSync-IRQ / genlock** | **STATIC:** N3 DT defines `dji,boe_ek7930` and `dji,boe_rs035` with identical 1920×1080@60 DSI timing (148.5 MHz, 2200×1125; live `/proc/display/timing` selects `boe_ek7930_re[native]`, [N3 display/VSync §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)); N3 kernel has `boe_rs035_platform_shutdown`; N3 `0900` exports 18 non-GPL `dji_display_*` symbols including `dji_display_wait_vsync`, `dji_display_set_timing_gen`, `dji_display_set_timing`, `dji_display_set_scale`, `dji_display_set_crop`, `dji_display_set_input_src` and `dji_display_set_frame_offset` (`__ksymtab`); `zv90x_gui_disp.json` records 1920×1080 `ARGB8_I32`, DSI, `GRAP0`, `lcdc`; `liblw_compositor` has `VsyncThread`→`activateComposing` ([display-compositor-and-ui](display-compositor-and-ui.md) §1). **LIVE N3 SD-OS (2026-12-21):** shows no DRM/SurfaceFlinger, `/dev/dji_display`/`/dev/dji_c2d`, backlight `aw99703-bl` `1453/2047`, idle IRQ deltas `c2d` +64/s, `vop0_bld` +253/s, `dsi_host0_dsi_irq` 0/s ([display & compositor](display-compositor-and-ui.md#4-live-n3-display-backlight--interrupt-profile-2026-12-21-sd-os-090029024)); VSync 60.0001 Hz and VSync→CFG 15.51 ms (§2 of [N3 display/VSync](n3-display-vsync-input-dvr.md#2-passive-vsyncteconfig-kprobe-live)). **EXTERNAL:** AnalG3N panel capability gate + VSync genlock is G3 100 Hz only; N3 60 Hz excluded ([analog-ecosystem-and-borrowables](analog-ecosystem-and-borrowables.md) §3). **EXTERNAL:** DJI lists N3 display up to 60 Hz; panel drift unqualified ([n3-analog-cadence](../sdr/n3-analog-cadence.md)). | Potentially lower presentation latency/less full-field buffering if the panel can be paced or VSync-timed; exported `dji_display_*` functions are concrete API candidates, but using them for N3 panel timing/genlock is untested and "largest latency win" is from the external panel-pacing survey, not an N3 measurement. | Panel timing/DSI driver is firmware-specific; DT timings are static evidence but panel command/emission latency is unmeasured; conflicts with compositor and stock OSD; wrong timing can blank or damage the panel. Kernel module not required to query/measure first; `CONFIG_KPROBES=1`/`DEBUG_FS=1` exist but no tracefs/VOP tracepoints (`FTRACE`/`TRACEPOINTS` absent). | Read-only DT/sysfs/`/proc/display` baseline is done; run the §5a optical/high-speed test plan for glass-to-glass latency and trace `VsyncThread` timing; map `dji_display_*` call sites/exports. Only prototype a reversible module behind a flag after baseline numbers exist. |
| **Display: own hardware overlay plane (`VIDEO0`/`GRAPH1`)** | **LIVE (G2):** `mod_g2_video0` acquires `VIDEO0=4`, `ARGB8_I32=20014`, 1920×1080, pushed 1200+ frames; note `VIDEO0` lies behind opaque idle `GRAP0` ([g2-video0 README](../../mods/mods/g2-video0/README.md), [g2 analog guide](../../docs/guides/g2-analog.md)). **LIVE N3 (synthetic):** NormalRecord test captured synthetic `VIDEO0` source ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md)). **STATIC:** family plane table 0–3 OSD0–3, 4 VIDEO0, 5 GRAP0, 6 GRAP1, 7 WRB, 8 NBLD; ioctls/struct family-identical; N3/G3 ARGB `20015`, G2 `20014`; N3 display config `GRAP0`; existing overlay scans 1920×1080 dmabuf surfaces and repushes via `display-hook`; `libdji_display`/display driver records 51 ioctl commands ([display-compositor-and-ui](display-compositor-and-ui.md) §1-§2, [2026-12-13 log](../log/2026-12-12-to-15.md)). N3 `0900` also exports non-GPL `dji_display_*` plane/timing APIs (`set_input_src`, `set_frame_offset`, `set_scale`, `set_crop`, `set_timing*`, etc.). **STATIC/measured:** 2-surface CPU blit ~442 MB/s stores, 7–12 % of CPU3 ([analog-intake-chroma-snr](../sdr/analog-intake-chroma-snr.md) §10); plane-6 takeover not implemented, `test_disp` validation pending. | Removes per-frame CPU 2× blit and canvas dmabuf scanning/repush; user-space plane path already exists conceptually and avoids a kernel module. Exported `dji_display_*` APIs are available to a module, but a module is not required for plane ownership and `menu-inject` vtable offsets are unrelated to the canvas overlay path. | Display driver/plane ownership, stock UI plane ordering, panel timing, format ids differ by model; kernel module must coexist with `dji_display`/compositor; G2 `GRAP0` overlay must be parked for fullscreen. Plane-6 validation is hardware-gated; not a kernel-module task until user-space plane path is tested. | Run read-only plane query / stock `test_disp` plane/scale/crop/pushframe test on N3 (left pending on G2/G3 2026-12-10); then prototype user-space `dfb_alloc_buffer` + `aquire_plane` before considering kernel code; verify any exported `dji_display_*` use is still **HYPOTHESIS**. |
| **Input: kernel `input_handler` + emergency combo** | **STATIC/EXTERNAL:** N3 `EVIOCGRAB` denied (E420Z notes recorded in [input-guard README](../../mods/mods/input-guard/README.md)); **LIVE:** `input-guard` v0.2.0 is `LD_PRELOAD` GOT/PLT interposition, live-verified on N3 `0900`/`29024` (README), consistent with [display-compositor-and-ui](display-compositor-and-ui.md) §2 (v0.1.0 inline failed). **STATIC:** `CONFIG_INPUT_UINPUT=1`, `CONFIG_INPUT_EVDEV=1`, `CONFIG_INPUT_EVBUG=1` and `CONFIG_KPROBES=1` are built-in; `input_register_handler` is exported non-GPL; `CONFIG_SECURITY_YAMA` is absent (no Yama LSM/`ptrace_scope`). `analog-menu` reads `/dev/input/event0`/`event3` directly. | In-kernel input handlers receive input events regardless of evdev client grab; could observe buttons for a hardware emergency combo when `dji_glasses` hangs and expose state through a misc device. Userspace `uinput` is a potential no-module synthetic-input path if `/dev/uinput` is accessible (untested). | Kernel input API/context constraints; key mapping and debounce; accidental synthetic input can change radio/menu state or trigger TX/arm actions; module cannot recover a hung UI by itself; evdev grab semantics and `/dev/uinput` permissions/SELinux must be verified on this kernel. | Read-only `/dev/uinput`/evdev inventory; test `uinput` only in a harmless scratch consumer first (radio TX/RX tests separate); prototype read-only `input_handler` logging key codes while `input-guard`/evdev grab is active and while `dji_glasses` is stopped/hung; verify no unintended injection path; then define an emergency combo and test recovery. |
| **Buzzer: system-wide PWM control** | **LIVE:** button beeps use PWM buzzer via `buzzer_play`/`buzzer_stop` in `libapp_util.so` + `/system/etc/audio/buzzer.json`; `mod_buzzer-mute`/`mod_sounds` interposition is live-confirmed ([display-compositor-and-ui](display-compositor-and-ui.md) §3, [buzzer-mute README](../../mods/mods/buzzer-mute/README.md)). **STATIC:** firmware catalog lists `leds-pwm.ko`, `test_pwm` ([FUNCTION_INDEX](../reversing/FUNCTION_INDEX.md)); `CONFIG_PWM_SYSFS=1` is built-in and N3 `0900` exports `pwm_request` GPL-only (`__ksymtab_gpl`); static channel map: `pwm1` buzzer, `pwm3` fan, `pwm6` CrystalOscillatorObj, `pwm0/5` capture, `pwm2/4/7` DT regulators ([N3 display/VSync §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)). **LIVE N3 SD-OS (2026-12-21):** maps `f804c000.pwm0` (`pwm-3` 25 kHz 50 % inversed enabled, `pwm-6` 50 kHz 0 % enabled, `pwm-2/4/7` regulator-owned; [analog DVR design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles)). | Mute/control tones independently of `dji_glasses`/`libapp_util` process lifetime; system-wide policy. | Conflict with stock PWM/leds driver; wrong frequency/duty or direct register writes risk hardware/audio glitches; current UI mute already covers stock beeps; channel ownership is now static-mapped but no active PWM test has been run; a kernel module using `pwm_request` needs a GPL-compatible license. | Read-only DT/sysfs/`leds-pwm` inventory is done; only then test a reversible GPL-compatible module with snapshot/restore, scope/audio check and without touching regulator-owned `pwm2/4/7`. |
| **DVR: dmabuf/ION into `codec_h264e_e3t.ko`** | **STATIC/HOST/LIVE:** [analog-dvr-design](../sdr/analog-dvr-design.md) has host-tested freestanding helpers (`dvr_ring.h`/`dvr_au.h`/`dvr_mux.h`) and live encoder bring-up (2026-12-21); raw ioctl ABI is mapped statically in [N3 display/VSync/input/DVR](n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan) (live capture pending). **STATIC:** `codec_h264e_e3t.ko`/`codec_h265e_e3t.ko` and test binaries exist in firmware catalog; stock DVR uses OMX `OMX.dji.video_encoder.avc/hevc.vc8000e` fed from LCDC writeback ([analog-cpu-re](../firmware/analog-cpu-re.md) §4); **LIVE** NormalRecord synthetic VIDEO0 to microSD 2026-12-18; BackgroundRecord live unverified ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md)). **STATIC:** `dji_display` exposes legacy `ION_IOC_*`; no DMA-BUF heaps evidence. **LIVE N3 SD-OS (2026-12-21):** boot shows `/dev/codec-h264e` `10,69` (also `-h265e/-cdma/-r2t`), `dji_media_server` holding codec/ION fds, and `e3t_h264_testenc` encoding PAL `640×288`/NTSC `640×240` (10/10 frames, 72,332 B/65,590 B, `lu_stride=768`, `ffmpeg` decode clean), concurrent with `dji_glasses`/`dji_media_server` ([analog-dvr-design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles)). | Lower CPU/copy cost for recording decoded analog frames directly to SD; zero-copy buffer handoff into hardware encoder. | Static codec ioctl/ION ABI map now in [N3 display/VSync/input/DVR](n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan); a live freestanding ioctl capture is still pending; live codec nodes do not prove zero-copy; `codec_h264e_e3t.ko` relationship to stock OMX `vc8000e`/`vc_encoder.ko` partially mapped; dmabuf export/import and format/stride support unknown; kernel module risks codec driver conflicts and thermal/watchdog load; must write SD not eMMC (140 MiB eMMC media partition wear). | Bench first in user space: capture the raw ioctl ABI for `e3t_h264_testenc`/`codec-h264e`, test dmabuf/ION import/export, and verify zero-copy path; only then consider a kernel bridge. Codec nodes are live; zero-copy remains **HYPOTHESIS**. |

---

## 4. BackgroundRecord and bind-mount assessment

### 4.1 Stock storage topology (STATIC/decomp; LIVE NormalRecord)

From [n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md) and
[n3-on-device-storage](../firmware/n3-on-device-storage.md):

| Volume | Mount | Config role | Evidence |
|---|---|---|---|
| microSD | `/mnt/media_rw/sdcard0` | logical `INTERNAL`, `SDCARD0`, master, visible | Stock config matches archive hashes; NormalRecord to microSD live-verified 2026-12-18 (`DCIM/100MEDIA/DJI_0001.MOV`, H.264 1080p50) |
| Built-in eMMC media partition (`p24`) | `/mnt/media_rw/emulated` | logical `EXTERNAL0`, `EMMC`, hidden, 143,340 KiB exFAT | Stock `media_storage_conf.json` SHA-256 `4c43620b…`; NormalRecord live test wrote no sectors to `mmcblk0p24` |

- `MediaBackgroundRecorderObj::registMediaStorage` scans for
  `storage_type == STORAGE_MGR_DEV_TYPE_EMMC` and selects entry 0 (`emulated`),
  ignoring the current master.
- `libOmxLastDurRemux.so` constructs the output path as
  `/mnt/media_rw/emulated/` + time and renames clips under the same directory;
  `getPlayBackUrl` and the clip-poll loop also scan `/mnt/media_rw/emulated`.
- Live start/landing of a stock BackgroundRecord clip remains **unverified**
  ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md) "Bench checks still
  required").

### 4.2 What a RAM `media_storage_conf.json` bind can and cannot do

**Assessment: DISPROVEN for `mount --bind` in stock Permissive; still not sufficient by static evidence for config bind alone.**

- Phase 3 live audit (2026-12-22): `mount --bind` failed with `EINVAL` even under
  runtime Permissive, from both `su` and `dji_services`, on `/data/local/tmp` and
  a fresh tmpfs ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted));
  the mount namespace is shared, `CAP_SYS_ADMIN` is present in `CapEff`, and
  `mount -t tmpfs` itself works, but bind mounts are evidently rejected by this
  kernel/context. A bind over `/system/etc/media_storage_conf.json` could therefore
  not be installed.
- It could not change the hardcoded `/mnt/media_rw/emulated` literals in
  `libOmxLastDurRemux.so` and the playback/clip-poll scan. Changing only the config
  would therefore leave the final clip path on `/mnt/media_rw/emulated`, or break
  registration if the EMMC-typed entry is removed/retyped.
- Existing SD-card OS design maps both paths at the storage/mount layer: it makes
  `/dev/block/by-name/media` point to the SD exFAT partition, symlinks
  `/mnt/media_rw/sdcard0` → `/mnt/media_rw/emulated`, and patches entry 1's
  `vold_client_id` to `DUSS_STORAGE_EMMC0` ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md)
  "SD-card OS mapping").
- To redirect safely without replacing the OS, a test would need path
  redirection/interposition for the hardcoded emulated path (write opens are not
  redirected by `resource-redirect`) and `mmcblk0p24` versus `mmcblk1p3` counter
  measurement across a real BackgroundRecord start/stop. Phase 3 captured the
  idle baseline (`mmcblk0p24/stat` 2 write I/Os / 16 sectors; `mmcblk1p3/stat` and
  existing `0.mov..9.mov` present) but did not trigger a new BackgroundRecord
  recording (eMMC wear; no harness); live start/landing remains unverified.

### 4.3 `buzzer.json` bind

- Target `/system/etc/audio/buzzer.json` is on the dm-verity `/system` mount;
  a bind mount is RAM-only and does not write `/system`, but still needs
  `CAP_SYS_ADMIN`, a visible mount namespace and target lookup. Under Enforcing,
  `mount --bind` was recorded blocked (2026-12-03).
- Phase 3 (2026-12-22) tested harmless bind mounts as `su` and `dji_services`
  under stock runtime Permissive: toybox and direct `mount(2)` returned `EINVAL`
  for ext4 and tmpfs sources/targets; no bind mount was created, so
  `/system/etc/audio/buzzer.json` was not touched
  ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)).
- [`mount_test.c`](../../mods/mods/mount-test/mount_test.c) is a diagnostic that
  mounts `/vendor/buzzer-silent.json` over `/system/etc/audio/buzzer.json` from the
  `dji_sys` domain and logs the result. It has no `mod.json`, is not in the Makefile
  MODS, and [mods/manifest.toml](../../mods/manifest.toml) marks it non-installable;
  no live result is recorded (and the bind path is disproven here).
- The historical `buzzer-mute` LD_PRELOAD interposition is live-confirmed for
  N3 UI beeps; `mod_sounds` v0.1.0 is host-tested and awaits live
  `ui`/`off` verification. A kernel PWM module would be a separate system-wide
  path (not yet verified).

### 4.4 Live N3 SD-OS evidence (2026-12-21/22)

Read-only N3 `0900`/`29024` SD-OS telemetry is recorded in the topic pages:
no DRM/SurfaceFlinger, display via `/dev/dji_display` + `/dev/dji_c2d`,
backlight `aw99703-bl` `1453/2047`, idle IRQ deltas `c2d` +64/s, `vop0_bld`
+253/s, `dsi_host0_dsi_irq` 0/s; `f804c000.pwm0` map; `dji_media_server` holds
`/dev/codec-h264e`, `/dev/codec-r2t`, `/dev/codec-cdma`, `/dev/ion`,
`/dev/dji_display`, `/dev/dji_c2d` and active dmabufs; `e3t_h264_testenc`
produced valid PAL/NTSC Annex-B streams (see table above); `media_storage_conf.json`
(`aa2823ad…`) sets `DUSS_STORAGE_EMMC0` on `INTERNAL` with `sdcard0 → emulated` on
the SD exFAT volume ([display & compositor](display-compositor-and-ui.md#4-live-n3-display-backlight--interrupt-profile-2026-12-21-sd-os-090029024),
[N3 DVR media storage](../firmware/n3-dvr-media-storage.md#live-sd-os-media-storage-verification-2026-12-21-build-29024),
[analog DVR design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles)).
The separate N3 SD-OS permissive evaluation (2026-12-20) is in
[N3 SD-OS permissive evaluation](../firmware/n3-sd-os-selinux-permissive.md) and
[runtime-permissive-surface](../root-and-security/runtime-permissive-surface.md).
These live results do not close the bind-mount, ptrace, kernel-module or
zero-copy-dmabuf questions.

---

## 5. Validation checklist for permissive injection (not yet run)

Run only on owned hardware with the recovery kit and `n3_selinux.py restore`
available. Prefer the `dji_services` shell transport from
[`tools/root/n3_selinux.py`](../../tools/root/n3_selinux.py) (blackbox `19/31` on
`0900`; `sys_perf` hook transport on N3 `1000` (live-validated 2026-12-23) and
G3 `1600`/`1400` (live-validated 2026-12-24, [Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24));
see [Phase 6 offline targets](../root-and-security/phase6-offline-targets.md));
do not stop or freeze `dji_sys` during exploratory tests, and keep a
power-cycle recovery path. Record device, build, date, commands and raw output.

### 5.1 Read-only preflight

```sh
# As dji_services and as adb su after enabling permissive:
id; getenforce 2>&1
cat /proc/self/status | grep -E '^(Uid|Gid|CapEff|CapBnd|Seccomp|NoNewPrivs|TracerPid):'
ls -ldZ /data/local/tmp /data/local/tmp/odji /data/local/odji /vendor \
         /system/etc/audio/buzzer.json /system/etc/media_storage_conf.json
cat /proc/mounts | grep -E ' (/data|/vendor|/system|/dev|/tmp|/mnt/media_rw) '
# CONFIG_SECURITY_YAMA is absent in embedded configs; node not expected:
[ -e /proc/sys/kernel/yama/ptrace_scope ] && cat /proc/sys/kernel/yama/ptrace_scope || echo "no yama node"
mount | grep -E 'debugfs|tracefs' || true
ls -l /sys/kernel/debug/kprobes /sys/kernel/debug/dji_lcdc_debug 2>&1
cat /proc/sys/kernel/sched_rt_runtime_us /proc/sys/kernel/sched_rt_period_us 2>&1
```

For each target process (`pidof dji_glasses`, `pidof dji_sys`, `pidof dji_media_server`):

```sh
cat /proc/<pid>/status | grep -E '^(Name|Uid|Gid|CapEff|CapBnd|Seccomp|NoNewPrivs|TracerPid|Dumpable):'
cat /proc/<pid>/attr/current
cat /proc/<pid>/mountinfo
readlink /proc/<pid>/ns/mnt
```

Verify whether `/data/local/tmp`/tmpfs mounts carry `noexec`, whether the target
process shares the caller's mount namespace, and whether `dji_services` and `su`
have effective `CAP_SYS_ADMIN`/`CAP_SYS_PTRACE`.

### 5.2 Gated live tests

1. **`dji_services` read/map from `/data` and tmpfs (Phase 3 LIVE for non-UI):** From a
   `dji_services` shell under permissive, read a file from `/data/local/tmp/odji`
   and run a short-lived dynamic binary with
   `LD_PRELOAD=/data/local/tmp/odji/libodji_loader.so` (or a tiny test `.so`),
   capturing stderr/linker errors. Repeat with a `.so` on an existing tmpfs mount if
   available (creating tmpfs is itself the `CAP_SYS_ADMIN` test). Only after the
   non-UI test passes, stop/relaunch `dji_glasses` with the `/data/local/tmp/odji`
   preload list (include `mod_resource_redirect.so` explicitly), check `loader.log`,
   `frames`, DCS/UI behavior and USB; restore stock with
   `setprop dji.glasses_service 1`. Compare against the `/vendor` path fallback.
   **Phase 3 result (2026-12-22):** non-UI tests passed from both
   `/data/local/tmp/odji` (`system_data_file`) and `/tmp` (`dji_services_tmpfs`) as
   `dji_services`: tiny constructor printed `ODJI_PRELOAD_OK`; NDK-built
   `resource-redirect` loaded via `LD_PRELOAD` into `/system/bin/toybox cat` and
   redirected reads with `dlsym(RTLD_NEXT)` (`OURS_OK`/`OURS_TMP_OK`, log entries).
   UI `dji_glasses` relaunch with the preload list was not performed.
2. **`mount --bind` / capabilities (Phase 3 DISPROVEN on stock N3):** From the
   `dji_services` shell, test `mount --bind` on two harmless files under
   `/data/local/tmp` (e.g. create a scratch source and target), read the target,
   `umount`, and record `rc`/`errno`. If that succeeds, test binding a silent JSON
   over `/system/etc/audio/buzzer.json` while the UI is running, confirm beep
   behavior, and unmount immediately; inspect `/proc/<pid>/mountinfo` for visibility
   in `dji_glasses`/`dji_sys`. Do not leave a bind mount installed across reboot or
   use it for writes to `/system`. **Phase 3 result:** toybox and direct
   `mount(2)` returned `EINVAL` (errno 22) for ext4 and tmpfs sources/targets from
   both `su` and `dji_services` under Permissive; `mount -t tmpfs` succeeded and
   was unmounted; no bind was created and buzzer/media configs were untouched.
3. **`ptrace` access (Phase 3 LIVE read-only for `dji_glasses`):** Check target
   `Dumpable`/`CapEff`/`Seccomp`
   (confirm `yama/ptrace_scope` is absent as configured), then perform a read-only
   `PTRACE_ATTACH`/`PTRACE_PEEKDATA`/`PTRACE_DETACH` probe from `dji_services` and
   from `su` against `dji_glasses` first (not `dji_sys`). The existing
   [`odji_patch_bl.c`](../../tools/root/odji_patch_bl.c) `check` path is the
   word-checked helper for `dji_sys` and is itself unverified live; do not send
   `patch` until attach/peek is proven and a recovery path is ready. Watch UI
   health, `loader.log`/crash guard and USB; do not pause `dji_sys` in a session
   that cannot be power-cycled. **Phase 3 result:** as `su` under Permissive,
   `PTRACE_ATTACH`/`waitpid`/`PEEKDATA`/`DETACH` succeeded on a scratch `sleep` and
   `dji_glasses` pid 898; both stayed alive; `dji_sys` was not touched and no
   patch/register write was attempted. `su` shell `PR_GET_DUMPABLE=1`, targets
   `coredump_filter=0x23`, full caps/no seccomp, shared namespaces.
4. **Storage/BackgroundRecord (Phase 3 baseline only; HYPOTHESIS remains):** After
   the bind/mount test, snapshot
   `/sys/class/block/mmcblk0p24/stat` and `/sys/class/block/mmcblk1p3/stat`, and
   compare stock BackgroundRecord output with a bind-config trial. Verify actual
   recording start/stop, file landing path, playback, and whether changing the
   config alone redirects `LastDurRemux`; do not write `/system` or leave eMMC
   wear unmeasured. **Phase 3 result:** baseline counters/files captured
   (`mmcblk0p24` 2 write I/Os / 16 sectors; `emulated/0.mov..9.mov`), but no new
   BackgroundRecord recording was triggered because bind mounts are unavailable and
   deliberate eMMC wear was avoided; live start/landing remains unverified.
5. **Kernel-module path (HYPOTHESIS):** Only after user-space display/input/PWM/DVR
   validation and a build-matched module is prepared. Reuse the `system_file`-labelled
   image/dmslice delivery and `n3_selinux.py` restore discipline. Embedded configs have
   `CONFIG_KPROBES=1` and `CONFIG_DEBUG_FS=1` but no `CONFIG_KPROBE_EVENTS`/`FTRACE`/
   `TRACEPOINTS`/`USB_MON` (no tracefs/usbmon); a GPL-compatible license is required for
   GPL-only exports (`register_kprobe`, USB APIs, `pwm_request`), while `__ioremap`,
   `memremap`, `input_register_handler` and `dji_display_*` are non-GPL and
   `kallsyms_lookup_name` is unexported (kprobe-based resolution is **HYPOTHESIS**).
   Module signing is not enforced by config (`MODULE_SIG`/`FORCE`/`MODVERSIONS`
   absent), but `CAP_SYS_MODULE`, `module_load`/SELinux and exact vermagic/ABI still
   apply; `kheaders.ko` has headers/config but no `Module.symvers`. No Yama or
   `RT_GROUP_SCHED` (`ptrace_scope` and per-cgroup RT files absent; global
   `sched_rt_runtime_us`/`sched_rt_period_us` still exist). A functional module must
   stay loaded until reboot/unload and be verified with a rollback/power-cycle plan;
   confirm debugfs `kprobes` access is read-only and no radio/UI is disturbed. No
   functional resident driver module is complete or verified; the Phase 2.2
   GPL v2 no-op only proves the `system_file`-labelled ext4 load/unload path and
   `module_load` gate on N3 `0900` Enforcing ([hardening §6.2](../root-and-security/n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22)).

---

## 6. Safety, limits and repository issues

- **Volatile mode:** Permissive is RAM-only and reverts to Enforcing on reboot. The
  switch module returns `-ECANCELED` so it unloads; `restore` zeroes the vendor slice
  and removes `dmslice`; run `restore` before firmware updates or factory reset.
- **Write scope:** Never write `/system` (dm-verity `restart_on_corruption`); prefer
  SD or RAM/tmpfs for transient data; `/data/local/tmp` is for short-lived files,
  not persistent state; avoid eMMC wear (the media partition is only ~140 MiB).
- **Radio access:** TX and RX paths are both supported; exercise input injection
  or radio-state commands under an explicit TX/RX test plan and restore radio
  state afterwards. Do not stop
  `dji_sdrs_agent` (die resets to BootROM) or `dji_sys` (USB gadget/watchdog
  hazards) casually.
- **Bionic rules:** Early `LD_PRELOAD` hooks must remain syscall-only, NDK r27c
  API 28/bionic, with matching preload/dlopen paths; a mode change does not relax
  these linker/runtime rules.
- **Watchdog/USB:** UI relaunch and crash guard (`5` unclean boots in `120 s` →
  `DISABLED`), render health (`health=1 && frames=0`), idle USB suspend after ~5 min
  without GUI input, and `route_control` USB hangs are existing hazards; a permissive
  experiment does not remove them.
- **Repository discrepancies (status after this reconciliation):**
  1. **Label note updated:** [selinux-and-injection](../root-and-security/selinux-and-injection.md) §1
     and [mod-framework-and-bionic](mod-framework-and-bionic.md) §2 distinguish
     `/data/local/tmp` (`shell_data_file` in G3 CIL) from `/data/local/odji`
     (`system_data_file`); Phase 3 live `ls -laZ` on stock N3 `0900` observed
     `/data/local/tmp` and adb/`su`-created files there as
     `u:object_r:system_data_file:s0`, and `dji_services`-created `/tmp` files as
     `u:object_r:dji_services_tmpfs:s0` ([audit](../root-and-security/n3-runtime-permissive-live-audit.md#3-controlled-safetyinjection-tests-stock-permissive-unless-noted)).
  2. **Resolved here:** [display-compositor-and-ui](display-compositor-and-ui.md) §2
     describes `input-guard` v0.2.0 as `LD_PRELOAD` GOT/PLT interposition and records
     the v0.1.0 inline trampoline failure on N3.
  3. Historical `elf_loader.c`/`.h` source is absent from this checkout, so the 16/17
     offline result cannot be reproduced from this tree. `memfd_probe.c` now guards
     its T3(2) ELF-loader probe behind `ODJI_HAVE_ELF_LOADER` and builds without the
     missing header.
  4. **Resolved here:** [`install_mods.py`](../../mods/host/install_mods.py) uses each
     mod's `mod.json` `preload` flag (including `resource-redirect` and
     `duml-probe`); manual `LD_PRELOAD` lists still need those paths explicitly.
  5. Historical/current mod counts differ (17 vs 26 directories / 22 manifest /
     9 Makefile MODS); do not quote "17/17" without naming the tree and build set.
  6. `SECURITY.md` named in the review brief is not present in this repository;
     safety notes above rely on the cited findings, `AGENTS.md`, `CONTRIBUTING.md`
     and `n3_selinux.py`/`selinux-and-injection.md`.

---

## Related pages

- [SELinux domains, `/vendor` exec surface and injection paths](../root-and-security/selinux-and-injection.md)
- [N3 `duss_event_send_self` offline helper](../root-and-security/n3-duss-event-self-helper.md)
- [Mod framework and bionic constraints](mod-framework-and-bionic.md)
- [Display stack, compositor, overlay UI and buzzer](display-compositor-and-ui.md)
- [Analog DVR design](../sdr/analog-dvr-design.md)
- [N3 DVR/media storage](../firmware/n3-dvr-media-storage.md)
- [N3 on-device storage and recording](../firmware/n3-on-device-storage.md)
- [Digital video index](../digital-video/README.md)
