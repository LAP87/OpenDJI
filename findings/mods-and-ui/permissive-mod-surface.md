# Permissive-Mode Injection Surface and Kernel-Module Opportunities

**Scope:** Validation of a third-party summary about the runtime SELinux-permissive
surface added with PR #92, and assessment of proposed kernel-module work for display,
input, buzzer and DVR on the Goggles N3.

**Device/build and method:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`,
Android 9 (API 28), kernel `5.4.123-rt59`; repository review on 2026-12-22 based on
`docs/selinux-permissive-followup` including PR #92 commit `971e737`. Nothing in
this page is a new hardware measurement. Existing live results are cited with their
source dates; other statements are static analysis, external reports or hypotheses.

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
| Runtime permissive lets `dji_services` `LD_PRELOAD`/`dlopen` directly from `/data/local/tmp/odji` or tmpfs, removing `/vendor` writes | **LIVE** for the mode switch; **HYPOTHESIS** for injection | The mode switch is live on N3 `0900`/`29024` (2026-12-21, [`n3_selinux.py`](../../tools/root/n3_selinux.py), [selinux-and-injection](../root-and-security/selinux-and-injection.md) §4). SELinux denials become audit-only. DAC ownership/modes, mount flags, linker namespaces, seccomp and capabilities are not changed. Direct load from `/data/local/tmp/odji` (label `shell_data_file`) or tmpfs has not been tested from `dji_services`. |
| All 17/17 mods work this way, including `resource-redirect` with `RTLD_NEXT` | **HYPOTHESIS**; count is outdated | Historical offline result is **STATIC** (qemu): 16/17 mods via the reflective ELF loader, with `resource-redirect` excluded because it needs `LD_PRELOAD` for `dlsym(RTLD_NEXT)` ([selinux-and-injection](../root-and-security/selinux-and-injection.md) §3). Current tree has 26 module directories, 22 manifest entries and 9 mods in `mods/Makefile`; do not repeat 17/17. `resource-redirect` requires direct `LD_PRELOAD` (its source and `mod.json`); the current [`install_mods.py`](../../mods/host/install_mods.py) preload set does not include it (see §6). |
| `elf_loader.c` is obsolete in permissive mode and can replace the `gps.default.so` patch together with `sys_perf` | **HYPOTHESIS** (conditional) | `elf_loader.c`/`.h` are not present in this checkout; [`memfd_probe.c`](../../mods/mods/memfd-probe/memfd_probe.c) includes `../../loader/elf_loader.h`. Under Enforcing, `elf_loader` is a `process:execmem` workaround whose live `dji_services` test was still pending. If direct `/data` preload is validated, the reflective loader is unnecessary for that load path; keep it as the Enforcing fallback. `sys_perf` is the working N3 `0900` cold-boot root; `gps.default.so` is a `dji_sys` loader carrier (static artifact + external cold starts; OpenDJI has not booted a patched copy). Permissive itself is runtime-only and does not remove the need for a boot-time root/permissive mechanism ([n3-root-and-persistence](../root-and-security/n3-root-and-persistence.md), §3). |
| RAM `mount --bind` over `buzzer.json` or `media_storage_conf.json`; redirect `BackgroundRecord` from eMMC to SD | **HYPOTHESIS** / **not supported** for `BackgroundRecord` | `mount --bind` was blocked under Enforcing (2026-12-03). Under permissive it still needs `CAP_SYS_ADMIN` and a mount namespace visible to the target. A diagnostic source exists ([`mount_test.c`](../../mods/mods/mount-test/mount_test.c)) with no recorded result. `BackgroundRecord` hardcodes `/mnt/media_rw/emulated` in `LastDurRemux`/`getPlayBackUrl`; a config bind alone cannot redirect those paths (see §4). |
| `ptrace` injection into running `dji_glasses`/`dji_sys` without a USB drop | **HYPOTHESIS** | Under Enforcing, `ptrace` on `dji_services` is restricted to `crash_dump` (2026-12-03). Permissive removes the SELinux denial, not Linux ptrace access checks: same UID/dumpable or `CAP_SYS_PTRACE`, target dumpability and seccomp state must be tested. Patching `dji_sys` text is an in-process change; the tested helper [`odji_patch_bl`](../../tools/root/odji_patch_bl.c) is offline-built only ([n3-duss-event-self-helper](../root-and-security/n3-duss-event-self-helper.md)). Stopping/pausing `dji_sys` has documented USB gadget hazards. |
| VSync-IRQ/genlock on the `boe_rs035` panel is the biggest latency win | **HYPOTHESIS** | `boe_rs035_platform_shutdown` appears as a symbol in N3 kernel static analysis ([n3-sd-card-os](../firmware/n3-sd-card-os.md)); no N3 panel mode, VSync IRQ timing or glass-to-glass latency is recorded. The external survey's panel capability gate + VSync genlock is **EXTERNAL** G3 100 Hz only and explicitly excludes N3 60 Hz ([analog-ecosystem-and-borrowables](analog-ecosystem-and-borrowables.md) §3). "Biggest latency win" is not a local N3 measurement. |
| Own hardware overlay (`VIDEO0`/`GRAPH1`) removes CPU3's 2× blit (~442 MB/s) and firmware-sensitive `libew_gls.so` vtable offsets | **STATIC/LIVE** for the blit and G2 `VIDEO0`; **HYPOTHESIS** for N3/G3 overlay; vtable claim conflates paths | The 2-surface CPU blit is recorded as ~442 MB/s of stores and 7–12 % of CPU3 ([analog-intake-chroma-snr](../sdr/analog-intake-chroma-snr.md) §10); `dji_glasses` is pinned to CPU3 by `product_config.sh` ([analog-cpu-re](../firmware/analog-cpu-re.md) §1). N3 display config uses `GRAP0`; the family plane table has `VIDEO0=4` and `GRAPH1=6`; G2 `mod_g2_video0` drives `VIDEO0` live, and N3 synthetic `VIDEO0` was captured by stock NormalRecord. Plane-6 takeover is designed but not implemented or validated on hardware (`test_disp` validation pending). `libew_gls.so` vtable/GOT offsets are used by `menu-inject`, not by the existing `sdr-view`/`analog-menu` overlay path, which uses dmabuf writes plus `duss_hal_display_push_frame` interposition. A kernel module is not required for plane ownership. |
| A global `input_handler` bypasses denied `EVIOCGRAB` and enables a hardware emergency combo even if `dji_glasses` hangs | **HYPOTHESIS** | `EVIOCGRAB` denial on N3 is recorded in [input-guard README](../../mods/mods/input-guard/README.md) (E420Z notes). Current `input-guard` v0.2.0 is **LD_PRELOAD GOT/PLT interposition** of `EwBspKeyEventProcess`/`EwBspTouchEventProcess`, not the inline hook still described in [display-compositor-and-ui](display-compositor-and-ui.md) §2. An in-kernel input handler sees input events independent of an evdev client grab, but module observation, emergency-combo policy and synthetic input injection are untested. |
| System-wide PWM buzzer control via a kernel module | **LIVE/STATIC** for existing PWM path and interposition; **HYPOTHESIS** for direct kernel control | Button beeps use the PWM buzzer via `buzzer_play`/`buzzer_stop` (`libapp_util.so`) and `/system/etc/audio/buzzer.json`; interposition is live-confirmed ([display-compositor-and-ui](display-compositor-and-ui.md) §3, [buzzer-mute](../../mods/mods/buzzer-mute/README.md)). Firmware catalog lists `leds-pwm.ko` and `test_pwm` ([FUNCTION_INDEX](../reversing/FUNCTION_INDEX.md)); no PWM channel/pin, DT node or exported kernel API is recorded. Direct PWM or register control is untested. |
| Zero-copy ION/dmabuf into `codec_h264e_e3t.ko` for DVR | **HYPOTHESIS** | [Analog DVR design](../sdr/analog-dvr-design.md) is a design only, with encoder bring-up explicitly pending. `codec_h264e_e3t.ko`, `codec_h265e_e3t.ko` and test binaries exist in the firmware catalog; device node/ioctl ABI, buffer format and dmabuf import are unknown. Stock live DVR uses OMX `vc8000e` from LCDC writeback, not this kernel module path. ION is the legacy Android 9 allocator; no DMA-BUF heaps evidence is present. |
| Bionic `LD_PRELOAD` deadlock rules still apply | **LIVE/STATIC** | Confirmed in [mod-framework-and-bionic](mod-framework-and-bionic.md) §2: early preloaded hooks must be syscall-only, built with NDK r27c API 28/bionic; interposing mods must be in `LD_PRELOAD` and use the same path as `dlopen` to avoid duplicate instances. This is independent of SELinux mode. |

---

## 2. Permissive SELinux: what changes and what does not

The verified switch ([selinux-and-injection](../root-and-security/selinux-and-injection.md)
§4, **LIVE** N3 `0900`/`29024`, 2026-12-21) loads a `system_file`-labelled kernel
module from a read-only ext4 image mapped with `dm-linear`; the module writes `0` or
`1` to `/sys/fs/selinux/enforce` with kernel credentials and returns `-ECANCELED` so
nothing remains loaded. Permissive lasts until reboot; `restore` zeroes the slice
and removes `dmslice`. It requires root ADB and the USB network/blackbox transport.
The module matches one kernel build/vermagic and refuses other product/version
values.

**What permissive changes:** SELinux policy denials become audit-only. Labeled
access checks that failed under Enforcing — `dji_services` execute/map on
`system_data_file`, read on `shell_data_file`, `ptrace`, `mounton`, process/file
transitions — no longer return `EACCES` from SELinux.

**What permissive does not change:** Linux capabilities (`CAP_SYS_ADMIN`,
`CAP_SYS_PTRACE`, `CAP_DAC_OVERRIDE`), UID/GID ownership and file mode bits,
seccomp filters, Android linker namespace/permitted-path rules, mount options
(`noexec`, `nosuid`, `nodev`), and mount-namespace visibility. `su` and
`dji_services` processes have different process attributes even when both report
UID 0; do not assume identical capabilities, dumpability or seccomp state.

### 2.1 Label/access baseline and corrections

| Path | Label recorded in repo | Enforcing baseline (scoped) |
|---|---|---|
| `/data/local/tmp` | `shell_data_file` | G3 `38460` CIL matrix: `su` and `dji_services` have no allow rules on `shell_data_file`; `adbd` has full RW ([sparrow2-g3-1600-variants-and-selinux](../sdr/sparrow2-g3-1600-variants-and-selinux.md) §3). N3 notes record `su` execution from `/data/local/tmp` as allowed; [`vendor_push.py`](../../tools/root/vendor_push.py) records that `dji_services` cannot read `shell_data_file`. Label is `shell_data_file`, not `system_data_file`. |
| `/data/local/odji` | `system_data_file` (`system_data_file_28_0`) | `su`: full RW + `map execute execute_no_trans`; `dji_services`: RW + `map` but **no execute/execmod**; live `dji_services` `CANNOT LINK EXECUTABLE ... Permission denied` from `/data` ([mod-framework-and-bionic](mod-framework-and-bionic.md) §2, live 2026-12-02). |
| `/vendor/*.so` | `vendor_file` | `dji_services` has execute/read/map; `su` can read but cannot write `vendor_file`; flat `/vendor` files are the proven Enforcing mod surface ([selinux-and-injection](../root-and-security/selinux-and-injection.md) §1-§2). |
| tmpfs | Not documented for the N3 units | Existing `mount` options and SELinux label must be checked on device; do not assume exec or read access. |

**Corrections to existing notes:** [selinux-and-injection](../root-and-security/selinux-and-injection.md)
§1 labels `/data/local/tmp/*` as `(system_data_file)`. That is the wrong label; the
table's allow/deny conclusion for `dji_services` still holds because it has no
`shell_data_file` rules and no execute on data/tmpfs. [mod-framework-and-bionic](mod-framework-and-bionic.md)
§2 similarly calls `/data/` `system_data_file`; `/data/local/odji` is
`system_data_file`, while `/data/local/tmp` is `shell_data_file`. The G3 CIL matrix
and N3 observations are build-scoped; check `ls -Z` on the N3 unit before generalizing.

### 2.2 Injection mechanisms and remaining gates

| Mechanism | What permissive removes | What remains to verify / risk | Status |
|---|---|---|---|
| `LD_PRELOAD` / `dlopen` of mods from `/data/local/tmp/odji` or tmpfs | SELinux `shell_data_file`/`system_data_file`/`tmpfs` read, execute, map denials | File mode/ownership and parent traversal; mount `noexec`; `dji_services` UID/capabilities; bionic linker namespace; seccomp; bionic deadlock rule; same-path dedup. `LD_PRELOAD` is resolved before `main`, so a non-UI dynamic binary is not enough to prove `dji_glasses` accepts the path. | **HYPOTHESIS**; switch **LIVE** |
| Replacing Enforcing `/vendor` staging and reflective `elf_loader` | SELinux execute/map block that motivated `/vendor` and `process:execmem` | Current `elf_loader.c` is absent from this checkout; only offline qemu 16/17 evidence exists. Keep `/vendor/*.so` as the proven fallback under Enforcing. Current mod counts: 26 directories, 22 manifest entries, 9 Makefile MODS (not 17/17). `resource-redirect`, `display-hook`, `sounds`, `background`, `input-guard`, `clip-poll`, `duml-probe` require direct `LD_PRELOAD` for symbol interposition; the installer's hardcoded `INTERPOSING_MODS` currently omits `resource-redirect` and `duml-probe`. | **STATIC** / **HYPOTHESIS** |
| `mount --bind` over a file (`buzzer.json`, `media_storage_conf.json`) | SELinux `mounton`/file relabel denials (blocked under Enforcing 2026-12-03) | `CAP_SYS_ADMIN` in the caller's user/mount namespace; target visible in the target process's mount namespace; `/system` is dm-verity read-only (a bind does not write the underlying filesystem, but target lookup still applies); mount flags; processes may have cached/opened configs. Diagnostic `mount-test` is not in the Makefile MODS and has no result. Prefer existing interposition mods for UI beeps/read-only resources; `resource-redirect` only redirects read opens (`open`/`fopen`/`access`/`stat`) and never write opens. | **HYPOTHESIS** |
| `ptrace` into `dji_glasses`/`dji_sys` | SELinux ptrace denial; Enforcing restricted `ptrace` on `dji_services` to `crash_dump` | Linux ptrace: same UID and dumpable target or `CAP_SYS_PTRACE`; target `PR_SET_DUMPABLE`; seccomp; Yama/`ptrace_scope` is not recorded in the repo (verify `[ -e /proc/sys/kernel/yama/ptrace_scope ]`). `dji_glasses`/`dji_sys` are UID 0 per [ap-entry-surfaces](../root-and-security/ap-entry-surfaces.md); their dumpable/capability state is unmeasured. Attaching pauses the target: risk to UI health, loader crash guard, watchdogs and USB gadget. `dji_sys` is the duss fork server; stopping it is documented to tear down USB gadget (`2ca3:0020`) requiring a power cycle (2026-12-06), although a later record notes an init restart restored traffic, so treat any pause as high risk and keep a power-cycle recovery path. `odji_patch_bl` is word-checked but not live-tested. | **HYPOTHESIS** |
| `gps.default.so` carrier and `sys_perf` | Not a permissive-mode mechanism by itself | `gps.default.so` is loaded in `dji_sys` via `libduml_hal.so` (static artifact; external patched cold boots; OpenDJI has not booted a patched copy). `sys_perf` filename hooks are the working N3 `0900` cold-boot root. Enabling permissive after reboot still requires a boot-time root/exec path; a `/vendor` carrier may be unnecessary for loading mods if direct `/data` preload is validated, but no live test proves replacement. | **STATIC/EXTERNAL** / **HYPOTHESIS** |

---

## 3. Kernel-module opportunity matrix

**Loading constraint (STATIC, LIVE for the switch module):** The existing
`n3_selinux_mod.c` is a freestanding module blob with hardcoded `struct module`
offsets for N3 kernel `5.4.123-rt59`; it writes a sysfs file and returns
`-ECANCELED`. A functional module must match the exact kernel build/vermagic,
resolve/export symbols, return `0` from init to stay loaded, and be delivered via a
`system_file`-labelled image or another proven load path. The repo has no kernel
build/header setup or functional kernel module for display, input, PWM or codec
work. All rows below are **HYPOTHESIS** unless noted; module load can panic or hang
the unit.

| Opportunity | Baseline evidence | Expected benefit (hypothesis) | Risk / caveats | First validation step |
|---|---|---|---|---|
| **Display: VSync-IRQ / genlock** | **STATIC:** N3 kernel has `boe_rs035_platform_shutdown`; `zv90x_gui_disp.json` records 1920×1080 `ARGB8_I32`, DSI, `GRAP0`, `lcdc`; `liblw_compositor` has `VsyncThread`→`activateComposing` ([display-compositor-and-ui](display-compositor-and-ui.md) §1). **Branch LIVE (unmerged):** 2026-12-21 N3 SD-OS shows no DRM/SurfaceFlinger, `/dev/dji_display`/`/dev/dji_c2d`, backlight `aw99703-bl` `1453/2047`, idle IRQ deltas `c2d` +64/s, `vop0_bld` +253/s, `dsi_host0_dsi_irq` 0/s. **EXTERNAL:** AnalG3N panel capability gate + VSync genlock is G3 100 Hz only; N3 60 Hz excluded ([analog-ecosystem-and-borrowables](analog-ecosystem-and-borrowables.md) §3). **EXTERNAL:** DJI lists N3 display up to 60 Hz; panel drift unqualified ([n3-analog-cadence](../sdr/n3-analog-cadence.md)). | Potentially lower presentation latency/less full-field buffering if the panel can be paced or VSync-timed; "largest latency win" is from the external panel-pacing survey, not an N3 measurement. | Panel timing/DSI driver is firmware-specific; no panel command/video-mode data in repo; conflicts with compositor and stock OSD; wrong timing can blank or damage the panel. Kernel module not required to query/measure first. | Read-only: identify panel driver/DT, mode, refresh and VSync signals; measure panel cadence and latency with optical/high-speed capture and trace `VsyncThread` timing. Only prototype behind a reversible flag after baseline numbers exist. |
| **Display: own hardware overlay plane (`VIDEO0`/`GRAPH1`)** | **LIVE (G2):** `mod_g2_video0` acquires `VIDEO0=4`, `ARGB8_I32=20014`, 1920×1080, pushed 1200+ frames; note `VIDEO0` lies behind opaque idle `GRAP0` ([g2-video0 README](../../mods/mods/g2-video0/README.md), [g2 analog guide](../../docs/guides/g2-analog.md)). **LIVE N3 (synthetic):** NormalRecord test captured synthetic `VIDEO0` source ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md)). **STATIC:** family plane table 0–3 OSD0–3, 4 VIDEO0, 5 GRAP0, 6 GRAP1, 7 WRB, 8 NBLD; ioctls/struct family-identical; N3/G3 ARGB `20015`, G2 `20014`; N3 display config `GRAP0`; existing overlay scans 1920×1080 dmabuf surfaces and repushes via `display-hook`; `libdji_display`/display driver records 51 ioctl commands ([display-compositor-and-ui](display-compositor-and-ui.md) §1-§2, [2026-12-13 log](../log/2026-12-12-to-15.md)). **STATIC/measured:** 2-surface CPU blit ~442 MB/s stores, 7–12 % of CPU3 ([analog-intake-chroma-snr](../sdr/analog-intake-chroma-snr.md) §10); plane-6 takeover not implemented, `test_disp` validation pending. | Removes per-frame CPU 2× blit and canvas dmabuf scanning/repush; user-space plane path already exists conceptually and avoids a kernel module. A kernel module owning a plane might also avoid GOT/vtable patching, but `menu-inject` vtable offsets are unrelated to the canvas overlay path. | Display driver/plane ownership, stock UI plane ordering, panel timing, format ids differ by model; kernel module must coexist with `dji_display`/compositor; G2 `GRAP0` overlay must be parked for fullscreen. Plane-6 validation is hardware-gated; not a kernel-module task until user-space plane path is tested. | Run read-only plane query / stock `test_disp` plane/scale/crop/pushframe test on N3 (left pending on G2/G3 2026-12-10); then prototype user-space `dfb_alloc_buffer` + `aquire_plane` before considering kernel code. |
| **Input: kernel `input_handler` + emergency combo** | **STATIC/EXTERNAL:** N3 `EVIOCGRAB` denied (E420Z notes recorded in [input-guard README](../../mods/mods/input-guard/README.md)); **LIVE:** `input-guard` v0.2.0 is `LD_PRELOAD` GOT/PLT interposition, live-verified on N3 `0900`/`29024` (README), correcting the inline-hook description in [display-compositor-and-ui](display-compositor-and-ui.md) §2. `analog-menu` reads `/dev/input/event0`/`event3` directly. | In-kernel input handlers receive input events regardless of evdev client grab; could observe buttons for a hardware emergency combo when `dji_glasses` hangs and expose state through a misc device. | Kernel input API/context constraints; key mapping and debounce; accidental synthetic input can change radio/menu state (avoid unintended radio/menu state changes); module cannot recover a hung UI by itself; evdev grab semantics must be verified on this kernel. | Prototype read-only `input_handler` logging key codes while `input-guard`/evdev grab is active and while `dji_glasses` is stopped/hung; verify no injection path; then define a safe emergency combo and test recovery. |
| **Buzzer: system-wide PWM control** | **LIVE:** button beeps use PWM buzzer via `buzzer_play`/`buzzer_stop` in `libapp_util.so` + `/system/etc/audio/buzzer.json`; `mod_buzzer-mute`/`mod_sounds` interposition is live-confirmed ([display-compositor-and-ui](display-compositor-and-ui.md) §3, [buzzer-mute README](../../mods/mods/buzzer-mute/README.md)). **STATIC:** firmware catalog lists `leds-pwm.ko`, `test_pwm` ([FUNCTION_INDEX](../reversing/FUNCTION_INDEX.md)); no PWM channel/pin/DT or exported API on main. **Branch LIVE (unmerged):** 2026-12-21 N3 SD-OS maps `f804c000.pwm0` (`pwm-3` 25 kHz 50 % inversed enabled, `pwm-6` 50 kHz 0 % enabled, `pwm-2/4/7` regulator-owned). | Mute/control tones independently of `dji_glasses`/`libapp_util` process lifetime; system-wide policy. | Conflict with stock PWM/leds driver; wrong frequency/duty or direct register writes risk hardware/audio glitches; current UI mute already covers stock beeps; no verified PWM consumer API or direct kernel route. | Read-only DT/sysfs/`leds-pwm` inventory and existing `test_pwm`/`test_buzzer` behavior probe; identify channel and whether an exported PWM API exists; only then test a reversible module with scope/audio check. |
| **DVR: dmabuf/ION into `codec_h264e_e3t.ko`** | **STATIC/design:** [analog-dvr-design](../sdr/analog-dvr-design.md) is design only on main; encoder bring-up is pending in main docs. **STATIC:** `codec_h264e_e3t.ko`/`codec_h265e_e3t.ko` and test binaries exist in firmware catalog; stock DVR uses OMX `OMX.dji.video_encoder.avc/hevc.vc8000e` fed from LCDC writeback ([analog-cpu-re](../firmware/analog-cpu-re.md) §4); **LIVE** NormalRecord synthetic VIDEO0 to microSD 2026-12-18; BackgroundRecord live unverified ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md)). **STATIC:** `dji_display` exposes legacy `ION_IOC_*`; no DMA-BUF heaps evidence. **Branch LIVE (unmerged):** 2026-12-21 N3 SD-OS boot shows `/dev/codec-h264e` `10,69` (also `-h265e/-cdma/-r2t`), `dji_media_server` holding codec/ION fds, and `e3t_h264_testenc` encoding PAL `640×288`/NTSC `640×240` (10/10 frames, 72,332 B/65,590 B, `lu_stride=768`, `ffmpeg` decode clean), concurrent with `dji_glasses`/`dji_media_server`. | Lower CPU/copy cost for recording decoded analog frames directly to SD; zero-copy buffer handoff into hardware encoder. | Codec ioctl ABI from a freestanding caller still unrecorded; `codec_h264e_e3t.ko` relationship to stock OMX `vc8000e`/`vc_encoder.ko` partially mapped; dmabuf export/import and format/stride support unknown; kernel module risks codec driver conflicts and thermal/watchdog load; must write SD not eMMC (140 MiB eMMC media partition wear). | Bench first in user space: capture the raw ioctl ABI for `e3t_h264_testenc`/`codec-h264e`, test dmabuf/ION import/export, and verify zero-copy path; only then consider a kernel bridge. |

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

**Assessment: HYPOTHESIS / not sufficient by static evidence.**

- If `CAP_SYS_ADMIN` is present and `dji_media_server` sees the mount in its mount
  namespace (both unverified under permissive), a bind over
  `/system/etc/media_storage_conf.json` could change the config as read by a newly
  started/initialised recorder process.
- It cannot change the hardcoded `/mnt/media_rw/emulated` literals in
  `libOmxLastDurRemux.so` and the playback/clip-poll scan. Changing only the config
  would therefore leave the final clip path on `/mnt/media_rw/emulated`, or break
  registration if the EMMC-typed entry is removed/retyped.
- Existing SD-card OS design maps both paths at the storage/mount layer: it makes
  `/dev/block/by-name/media` point to the SD exFAT partition, symlinks
  `/mnt/media_rw/sdcard0` → `/mnt/media_rw/emulated`, and patches entry 1's
  `vold_client_id` to `DUSS_STORAGE_EMMC0` ([n3-dvr-media-storage](../firmware/n3-dvr-media-storage.md)
  "SD-card OS mapping").
- To redirect safely without replacing the OS, a test would need to verify mount
  namespace visibility, use path redirection/interposition for the hardcoded
  emulated path (or bind `/mnt/media_rw/emulated` itself to the SD volume), and
  measure `mmcblk0p24` versus `mmcblk1p3` sector counters across a real
  BackgroundRecord start/stop. None of this is verified.

### 4.3 `buzzer.json` bind

- Target `/system/etc/audio/buzzer.json` is on the dm-verity `/system` mount;
  a bind mount is RAM-only and does not write `/system`, but still needs
  `CAP_SYS_ADMIN`, a visible mount namespace and target lookup. Under Enforcing,
  `mount --bind` was recorded blocked (2026-12-03).
- [`mount_test.c`](../../mods/mods/mount-test/mount_test.c) is a diagnostic that
  mounts `/vendor/buzzer-silent.json` over `/system/etc/audio/buzzer.json` from the
  `dji_sys` domain and logs the result. It has no `mod.json`, is not in the Makefile
  MODS, and [mods/manifest.toml](../../mods/manifest.toml) marks it non-installable;
  no live result is recorded.
- The existing `sounds`/`buzzer-mute` LD_PRELOAD interposition is live-confirmed
  for UI beeps and is the lower-risk option; a kernel PWM module would be a
  separate system-wide path (not yet verified).

### 4.4 Cross-branch live N3 SD-OS evidence (unmerged)

The not-yet-merged branch `extract_crypto_keys_goggles` records read-only N3
`0900`/`29024` SD-OS telemetry on 2026-12-21/22: no DRM/SurfaceFlinger, display via
`/dev/dji_display` + `/dev/dji_c2d`, backlight `aw99703-bl` `1453/2047`, idle IRQ
deltas `c2d` +64/s, `vop0_bld` +253/s, `dsi_host0_dsi_irq` 0/s; `f804c000.pwm0`
map; `dji_media_server` holds `/dev/codec-h264e`, `/dev/codec-r2t`,
`/dev/codec-cdma`, `/dev/ion`, `/dev/dji_display`, `/dev/dji_c2d` and active dmabufs;
`e3t_h264_testenc` produced valid PAL/NTSC Annex-B streams (see table above);
`media_storage_conf.json` (`aa2823ad…`) sets `DUSS_STORAGE_EMMC0` on `INTERNAL`
with `sdcard0 → emulated` on the SD exFAT volume. These live results do not close
the bind-mount, ptrace, kernel-module or zero-copy-dmabuf questions and are not yet
on `main`; absorb the branch docs when they merge. A separate unmerged evaluation
(`research/zv300-decompilation-v2`, 2026-12-20) is summarized in
[runtime-permissive-surface](../root-and-security/runtime-permissive-surface.md).

---

## 5. Validation checklist for permissive injection (not yet run)

Run only on owned hardware with the recovery kit and `n3_selinux.py restore`
available. Prefer the `dji_services` shell transport from
[`tools/root/n3_selinux.py`](../../tools/root/n3_selinux.py) (blackbox `19/31` on
`0900`); do not stop or freeze `dji_sys` during exploratory tests, and keep a
power-cycle recovery path. Record device, build, date, commands and raw output.

### 5.1 Read-only preflight

```sh
# As dji_services and as adb su after enabling permissive:
id; getenforce 2>&1
cat /proc/self/status | grep -E '^(Uid|Gid|CapEff|CapBnd|Seccomp|NoNewPrivs|TracerPid):'
ls -ldZ /data/local/tmp /data/local/tmp/odji /data/local/odji /vendor \
         /system/etc/audio/buzzer.json /system/etc/media_storage_conf.json
cat /proc/mounts | grep -E ' (/data|/vendor|/system|/dev|/tmp|/mnt/media_rw) '
[ -e /proc/sys/kernel/yama/ptrace_scope ] && cat /proc/sys/kernel/yama/ptrace_scope || echo "no yama node"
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

1. **`dji_services` read/map from `/data` and tmpfs (HYPOTHESIS):** From a
   `dji_services` shell under permissive, read a file from `/data/local/tmp/odji`
   and run a short-lived dynamic binary with
   `LD_PRELOAD=/data/local/tmp/odji/libodji_loader.so` (or a tiny test `.so`),
   capturing stderr/linker errors. Repeat with a `.so` on an existing tmpfs mount if
   available (creating tmpfs is itself the `CAP_SYS_ADMIN` test). Only after the
   non-UI test passes, stop/relaunch `dji_glasses` with the `/data/local/tmp/odji`
   preload list (include `mod_resource_redirect.so` explicitly), check `loader.log`,
   `frames`, DCS/UI behavior and USB; restore stock with
   `setprop dji.glasses_service 1`. Compare against the `/vendor` path fallback.
2. **`mount --bind` / capabilities (HYPOTHESIS):** From the `dji_services` shell,
   test `mount --bind` on two harmless files under `/data/local/tmp` (e.g. create a
   scratch source and target), read the target, `umount`, and record `rc`/`errno`.
   If that succeeds, test binding a silent JSON over `/system/etc/audio/buzzer.json`
   while the UI is running, confirm beep behavior, and unmount immediately; inspect
   `/proc/<pid>/mountinfo` for visibility in `dji_glasses`/`dji_sys`. Do not leave a
   bind mount installed across reboot or use it for writes to `/system`.
3. **`ptrace` access (HYPOTHESIS):** Check `yama/ptrace_scope`, target
   `Dumpable`/`CapEff`/`Seccomp`, then perform a read-only
   `PTRACE_ATTACH`/`PTRACE_PEEKDATA`/`PTRACE_DETACH` probe from `dji_services` and
   from `su` against `dji_glasses` first (not `dji_sys`). The existing
   [`odji_patch_bl.c`](../../tools/root/odji_patch_bl.c) `check` path is the
   word-checked helper for `dji_sys` and is itself unverified live; do not send
   `patch` until attach/peek is proven and a recovery path is ready. Watch UI
   health, `loader.log`/crash guard and USB; do not pause `dji_sys` in a session
   that cannot be power-cycled.
4. **Storage/BackgroundRecord (HYPOTHESIS):** After the bind/mount test, snapshot
   `/sys/class/block/mmcblk0p24/stat` and `/sys/class/block/mmcblk1p3/stat`, and
   compare stock BackgroundRecord output with a bind-config trial. Verify actual
   recording start/stop, file landing path, playback, and whether changing the
   config alone redirects `LastDurRemux`; do not write `/system` or leave eMMC
   wear unmeasured.
5. **Kernel-module path (HYPOTHESIS):** Only after user-space display/input/PWM/DVR
   validation and a build-matched module is prepared. Reuse the `system_file`-labelled
   image/dmslice delivery and `n3_selinux.py` restore discipline; a functional module
   must stay loaded until reboot/unload and be verified with a rollback/power-cycle
   plan. No kernel-module work is complete or verified.

---

## 6. Safety, limits and repository issues

- **Volatile mode:** Permissive is RAM-only and reverts to Enforcing on reboot. The
  switch module returns `-ECANCELED` so it unloads; `restore` zeroes the vendor slice
  and removes `dmslice`; run `restore` before firmware updates or factory reset.
- **Write scope:** Never write `/system` (dm-verity `restart_on_corruption`); prefer
  SD or RAM/tmpfs for transient data; `/data/local/tmp` is for short-lived files,
  not persistent state; avoid eMMC wear (the media partition is only ~140 MiB).
- **Radio and service safety:** Keep transmit experiments on explicit opt-in bench paths (see [tx-path.md](../sdr/tx-path.md)) rather than unintended UI/input side effects. Do not stop
  `dji_sdrs_agent` (die resets to BootROM) or `dji_sys` (USB gadget/watchdog
  hazards) casually.
- **Bionic rules:** Early `LD_PRELOAD` hooks must remain syscall-only, NDK r27c
  API 28/bionic, with matching preload/dlopen paths; a mode change does not relax
  these linker/runtime rules.
- **Watchdog/USB:** UI relaunch and crash guard (`5` unclean boots in `120 s` →
  `DISABLED`), render health (`health=1 && frames=0`), idle USB suspend after ~5 min
  without GUI input, and `route_control` USB hangs are existing hazards; a permissive
  experiment does not remove them.
- **Repository discrepancies to fix in the owning docs (not edited here):**
  1. [selinux-and-injection](../root-and-security/selinux-and-injection.md) §1
     labels `/data/local/tmp/*` as `system_data_file`; it is `shell_data_file`.
     [mod-framework-and-bionic](mod-framework-and-bionic.md) §2 has the same
     simplification for `/data/`.
  2. [display-compositor-and-ui](display-compositor-and-ui.md) §2 still describes
     `input-guard` as an inline hook; current v0.2.0 code/README uses `LD_PRELOAD`
     GOT/PLT interposition after the inline trampoline failed on N3.
  3. `elf_loader.c`/`.h` are absent from this checkout while
     [selinux-and-injection](../root-and-security/selinux-and-injection.md) cites
     them and [`memfd_probe.c`](../../mods/mods/memfd-probe/memfd_probe.c) includes
     `../../loader/elf_loader.h`; the 16/17 offline result cannot be reproduced from
     this tree.
  4. [`install_mods.py`](../../mods/host/install_mods.py) documents a per-mod
     `preload` flag and names `resource-redirect`, but its `plan()` only preloads
     the hardcoded `INTERPOSING_MODS` set, which omits `resource-redirect` and
     `duml-probe`; manual `LD_PRELOAD` lists need those paths explicitly.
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
