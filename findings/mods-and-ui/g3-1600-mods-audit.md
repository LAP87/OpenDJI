# G3 `01.00.16.00` / build `38460` — Mods & Host-Tool 1600 Audit

**Date:** 2026-12-20
**Scope:** static offline audit of the OpenDJI mod framework and host tools
against the full G3 1600 tree `/home/lenny/.opendji-safe/g3-1600-full/full/`
and its Ghidra index/artifacts (`analysis/artifacts/`). No hardware was used
for this audit (Track 1 owns the live G3).
**Companion docs:** [`mod-framework-and-bionic.md`](mod-framework-and-bionic.md),
[`display-compositor-and-ui.md`](display-compositor-and-ui.md),
[`../root-and-security/g3-root-and-comparison.md`](../root-and-security/g3-root-and-comparison.md),
[`../sdr/sparrow2-g3-1600-variants-and-selinux.md`](../sdr/sparrow2-g3-1600-variants-and-selinux.md).

---

## 1. G3 1600 SELinux & deployment boundary

Effective access matrix from the full 1600 policy (`full/vendor/etc/selinux/plat_pub_versioned.cil`,
`full/vendor/etc/selinux/vendor_sepolicy.cil`, platform-private rules from the
unchanged platform+mapping hash; see Track 5
`/home/lenny/.opendji-safe/g3-1600-port/abi-audit.md` §2). Important: explicit
`allow dji_services ...` lines are incomplete because generic
`allow dji_domain ...` rules apply to `dji_services` too.

| Domain | Target | Effective rules relevant to tools/mods |
|---|---|---|
| `u:r:su:s0` | `system_data_file` (`/data/local/odji`, `/data/dji`) | file/dir/fifo RW + create + map + execute + execute_no_trans |
| `u:r:su:s0` | `shell_data_file` (`/data/local/tmp`) | **zero allow rules** (su cannot read/write/execute there) |
| `u:r:su:s0` | `/proc/mounts` (`proc_mounts`), `/proc/version`, `/proc/iomem`, `/proc/kallsyms` | **no file allow**; su can read `/proc/cmdline` and sysfs |
| `u:r:adbd:s0` | `system_data_file` (`/data/local/odji`) | **only dir `search`** (no write/create) — plain `adb push /data/local/odji/...` is denied |
| `u:r:adbd:s0` | `shell_data_file`, `media_rw_data_file` | full file/dir RW + create (`adb push` works there) |
| `u:r:su:s0` | `block_device` | `dir` read/search/open; `blk_file` `ioctl read getattr lock map open` — **no write**; `su` is in `access_block_device_file_violators` with `neverallow` (`plat_pub_versioned.cil:7969`) |
| `u:r:dji_services:s0` | `block_device` (`block_device`, `cache_block_device`, `userdata_block_device`) | **r/w/append/open/ioctl/getattr/lock/map** via generic `allow dji_domain base_typeattr_87` (`:4108`) |
| `u:r:dji_services:s0` | `system_data_file`, `shell_data_file` | full file/dir RW/create/rename/unlink/map + `execute_no_trans`/`entrypoint`, **no `execute`** via generic `allow dji_domain base_typeattr_89` (`:4112-13`) |
| `u:r:dji_services:s0` | `vendor_file` | flat file read/write/create/append/unlink/link/rename/setattr/execute_no_trans; dir read/write/add_name/remove_name/search/relabelto but **no dir `create`** (`vendor_sepolicy.cil:1720-29`) |
| `u:r:su:s0` | `vendor_file` | read/execute/map/open only, **no write/create/unlink/rename** |

Consequences:

- **`su` block-device writes are denied** by both allow rules and `neverallow`;
  root `su` can read `/dev/block/by-name/*` for backups (`safe_restore backup`/
  `verify --live` work), including the generic `block_device` nodes. Platform
  by-name `cache`/`userdata` targets may carry `cache_block_device`/
  `userdata_block_device` labels where su has no `blk_file` allow.
- **Why G3 restore writes are refused:** policy-wise `dji_services` *does* have
  block_device r/w via generic `dji_domain` (`base_typeattr_87`). The blocker
  is lack of a supported `dji_services` command transport: `dji_blackbox`
  `19/31` is closed on G3 1400/1600 by `bb_misc_path_char_whitelist_check`
  (see [`../root-and-security/g3-root-and-comparison.md`](../root-and-security/g3-root-and-comparison.md)),
  and data-file staging lacks `execute` (`base_typeattr_89`) for a
  dji_services-side command. It is **not** "dji_services has no block_device
  allow rules".
- **Why G3 `/vendor` writes are refused:** `su` has no `vendor_file` write
  rule; `dji_services` policy can write flat `vendor_file` files (not create
  `/vendor/odji`), but without a dji_services command transport the
  two-domain `vendor_push` procedure cannot run.
- **Why `/data/local/odji` staging is required:** it is the common
  host↔su↔dji_services path (`su` full rw/execute, `dji_services` rw/no
  execute, `adbd` dir search only). `adb push` to it is denied by adbd; root
  `su` can stream base64 via `adb shell`. `shell_data_file` (`/data/local/tmp`)
  is writable by adbd and dji_services but has zero `su` access, so legacy N3
  mod paths are wrong for G3 su-launched workflows; force
  `ODJI_STATE_DIR=/data/local/odji` explicitly in G3 launch scripts (the mod
  helper auto-detect can pick legacy if `/data/local/tmp/odji` also exists).
- **Mod `.so` loading:** `su` can map/execute `.so` from `/data/local/odji`;
  `dji_services` cannot (no `execute` on data files). The live G3 UI runs from
  the root `su` session; stock `dji_services` would require `/vendor`.
- **`safe_restore` G9/`--skip-mounted` mount table:** `su` has no
  `/proc/mounts` (`proc_mounts`) allow; `mounted_rw()` now tries
  `/proc/self/mountinfo`, `/proc/mounts`, then `mount`, matching RW sources by
  path or block-device basename.

G3 1400 archive `fw-1400zv902/root/etc/selinux/plat_sepolicy.cil` shows the
same su block_device read-only rule and `access_block_device_file_violators`
entry (platform+mapping policy hash is identical 1400↔1600), so the G3
defaults apply to both 1400 and 1600.

---

## 2. ELF / symbol audit against 1600

All 1600 paths below are under `full/system/`. 1400 comparison used
`/home/lenny/Projekt/opendji-archive/artifacts/fw-1400zv902/root/`.

### 2.1 Unchanged / changed binaries

| Binary | 1400 vs 1600 | Why it matters |
|---|---|---|
| `lib64/libMediaRecorderClient.so` | byte-identical (134,800 B, sha256 `aca1f989ed46850f…`) | clip-poll interposition target |
| `lib64/libMediaRecorderServer.so` | byte-identical (267,616 B, sha256 `71f1e5c7edb2bfbd…`) | `MediaBackgroundRecorderObj::getParameter` path layout `+0x54`/`0x100` unchanged |
| `lib64/liblw_compositor_wrapper.so` | byte-identical (68,368 B, sha256 `9874b298b3842dc5…`) | compositor-hook target |
| `bin/dji_glasses` | changed (338,096 B); imports +631 same names, 7 new imports (`daylight_notice_*`, `gls_interconnect_*`, …) | mod host process; no mod-targeted import removed |
| `lib64/libew_gls.so` | changed (111,954,808 B); 8 `DuQuickBar*` exports gone, many new; all mod targets preserved | input-guard / menu-inject |
| `lib64/libapp_util.so` | changed (3,571,392 B); exports 6582 vs 6478, all buzzer targets preserved | sounds / buzzer-mute / clip-poll host PLT |
| `lib64/libduml_hal.so` | changed (986,240 B); `duss_hal_display_push_frame` preserved | display-hook |
| `lib64/libdisp_eng.so` | changed (68,256 B); imports `duss_hal_display_push_frame` (JUMP_SLOT) | display-hook |
| `lib64/liblw_compositor.so` | changed (134,544 B) | compositor-hook relies on unchanged wrapper API |
| `bin/dji_sys` | changed (1,718,464 B); 60 exports / 552 imports unchanged | duss-probe / keep_awake symbols |

### 2.2 Interposition targets

| Mod | Symbol / target | 1600 evidence | Verdict |
|---|---|---|---|
| `display-hook` | `duss_hal_display_push_frame` | exported by `libduml_hal.so` @ `0x1fd3c`; imported via `R_AARCH64_JUMP_SLOT` in `libdisp_eng.so` @ `0x1ffc0`; `libdisp_eng` calls with 3 args (`handle, plane, buf`) at decomp lines 1648/1655 | compatible; G3 enabled |
| `input-guard` | `EwBspKeyEventProcess` (4-arg) / `EwBspTouchEventProcess` (**5-arg on 1600**) | exported by `libew_gls.so` @ `0x968300` / `0x968410`; GOT JUMP_SLOT relocations @ `0x6cdff38` / `0x6cdff40` still reference the local symbols, so LD_PRELOAD preemption works. 1600 EW caller passes 5 args to Touch (`param_5` used by implementation); 1400/N3 4-arg impl ignores extra x4 (AArch64). Key remains 4-arg | **fixed**: interposer/forwarder now takes/forwards all 5 touch args; host test covers 4-arg key + 5-arg touch; G3 enabled |
| `sounds` | `buzzer_play` / `buzzer_stop` in `dji_glasses`; `gs_buzzer_*` in `libapp_util.so` | `dji_glasses` imports both via JUMP_SLOT; `libapp_util` exports `buzzer_play` @ `0x2398d4`, `buzzer_stop` @ `0x239920`, `gs_buzzer_playback` @ `0x262808`, `gs_buzzer_play_note` @ `0x262e3c`, `gs_buzzer_warning` @ `0x263328`, `gs_buzzer_pairing` @ `0x262f5c`, `gs_buzzer_pairing_done` @ `0x2630e0`, `gs_buzzer_BatWarning` @ `0x262cb4`, `gs_buzzer_enable_bat` @ `0x262bfc`; all have JUMP_SLOT entries in `libapp_util` | compatible; G3 enabled |
| `buzzer-mute` | inline hooks on 13 `BuzzerManager`/`SoundWithBuzzerPolicy` mangled symbols + `gs_buzzer_*` | all 13 mangled symbols present in 1600 `libapp_util.so` dynsyms, but 1600 packs `SoundWithBuzzerPolicy` methods into **8-byte/12-byte thunks** back-to-back (`0x25d3dc..0x25d410`); the 16-byte `odji_hk_patch_entry` overwrites adjacent functions | **N3-only**: removed `g3` from manifest `devices`; runtime build guard refuses G3 1400/1600 and logs; use `sounds` on G3 1600 |
| `clip-poll` | `media_recorder_get_param` (exported by unchanged `libMediaRecorderClient.so`, called via PLT in changed `libapp_util.so`) | `libMediaRecorderClient`/`Server` byte-identical; `libapp_util` still imports `media_recorder_get_param` via JUMP_SLOT @ `0x37e8a0`; 1600 `RecordManager::bgRecTask @0x23eefc` initializes param at vaddr `0x316b50` = `0x0000000100000010` (`mask=0x10, recorder=1`) and calls the PLT with handle `RecordManager+0x18`; stale 1400 comment addresses updated | compatible; G3 enabled; live-verified 2026-12-23 (§7): staged with matching hashes, loaded, armed and counters advanced |
| `resource-redirect` | `open`/`fopen`/`access`/`stat`/`__open_2` | `dji_glasses` imports `fopen`, `access`, `popen`, `__open_2` on both 1400 and 1600; no open/fopen/access import removed; `open` is imported by `libapp_util`/`libduml_*` | compatible; **`__open_2` wrapper added**; **`map_path` now lazily resolves `RTLD_NEXT access`** (calling `fopen`/`open`/`__open_2` before any `access` previously dereferenced NULL on a matching rule; fixed + host LD_PRELOAD test); added to Makefile/Docker build (`mod_resource_redirect.so`); G3 enabled; live-verified 2026-12-23 (§7): staged with matching hashes, loaded 2 rules and logged live asset redirects; constructor deadlock fixed and session-2 LD_PRELOAD chain verified |
| `background` | `open`/`openat`/`__open_2` | same import picture as 1400: `dji_glasses` uses `__open_2` directly, other UI libs use `open`; state-dir paths ported | **`__open_2` wrapper added**; `fopen` image loads still require `resource-redirect` (documented); G3 enabled; live-verified 2026-12-23 (§7): staged with matching hashes, open/openat resolved, session-2 served `/data/local/odji/bg/home.jpg` |
| `analog-menu` / `sdr-view` / `overlay-panel` / `capture` | no external symbols; scan `/proc/self/maps` for 1920×1080×4 `dmabuf` | 1600 `system/etc/display_frame_rate_map.json` lists only `DUSS_DISP_RES_1920X1080_*` timings; 1600 `system/etc/gui/zv902_gui_input.json` has the same 5 devices and 6 key mappings (`158/28/108/103/106/105`) as 1400/N3 | compatible surface/input assumptions; state-dir paths ported |
| `compositor-hook` | `liblw_compositor_wrapper.so` `compositor_init` / `compositor_register_postprocess_callback` / `compositor_resume`; `odji_overlay_blit_frame` | wrapper byte-identical; symbols preserved; loader/mod lookup paths updated | compatible; G3 enabled |
| `menu-inject` | hardcoded N3 GOT offsets `libew_gls+0x6316bf0` / `+0x6319460` | 1600 `libew_gls.so` is changed massively; bytes at those offsets are non-pointer data (`0x1cde246d08eae20f`, `0xc74c01a798e51691`); only build `29024` is gated in `supported_build()` | **N3-only, build-gated**; explicit G3 1600 rejection log; manifest `devices=["n3"]` |
| `hdvt-channel` | hardcoded `HdvtManager` offsets (`+0x4a` etc.) | build gate allowed only `29024`; previously still ran read-only polling on other builds; now `mod_init` stays passive on unsupported builds | N3-only; passive on G3 1600 |
| `wms-probe` / `wms-bitrate` | hardcoded `dji_network` offset `0x18fa0` in wms-probe / WMS table assumptions | not audited as portable; state paths ported | N3-only in manifest |
| `duss-probe` | `duss_event_handle_one` / `duss_event_send` exported by `libduml_frwk.so` | exports preserved 1600; symbol-based inline hook; state paths ported | symbol-compatible; excluded from G3 in manifest (N3 + G2 static; not exercised in the 2026-12-23 G3 live session) |
| `memfd-probe` / `mount-test` / `vendor-test` / `pc-display` / `g2-video0` | diagnostics / N3 OMX / G2 VIDEO0 routes | not part of SDR/analog G3 stack; paths/log targets not changed except `mount-test`/`vendor-test` log paths | N3/G2-only, documented |

### 2.3 Loader / mod API safety

- `mods/loader/loader.c` uses `odji_state_dir()` (env `ODJI_STATE_DIR` first,
  then G3 `/data/local/odji` auto-detect, else legacy `/data/local/tmp/odji`).
  Crash guard, `enabled/` marker filter, `DISABLED` kill switch and per-exe
  `preload.<exe>.list` logic are unchanged.
- G3 `su:s0` can map/execute `.so` files under `/data/local/odji`; this is the
  supported in-domain injection path on G3. `dji_services` cannot map
  `system_data_file` (no execute rule), so mods must be loaded by the root
  `su` session launch (or the loader/state must move to `/vendor` if a
  supported `dji_services` exec path is ever found). This matches the live
  G3 note in [`mod-framework-and-bionic.md`](mod-framework-and-bionic.md).
- State-dir paths ported in: `loader`, `resource-redirect`, `background`,
  `input-guard`, `display-hook`, `sounds`, `clip-poll`, `analog-menu`,
  `sdr-view`, `overlay-panel`, `compositor-hook`, `capture`, `sdr-status`,
  `duml-probe`, `buzzer-mute`, `ftp-creds-watch`, `mount-test`, `duss-probe`,
  `hdvt-channel`, `usb-adb-toggle`, `vendor-test`, `wms-bitrate`, `wms-probe`.
  N3-only `menu-inject` keeps its legacy path because it never runs on G3.

---

## 3. Host-tool changes (Track 3)

- Shared `tools/common/adb_select.py`:
  - parses `adb devices -l` with `transport_id`/`usb`/product fields;
  - selects explicitly by `--transport`, `--usb-port`, `--product`, or unique
    `--serial`; refuses to guess when multiple devices share a serial;
  - `adb_push_file()` tries `adb push` then streams base64 over `adb shell`
    with atomic temp+rename and mode preservation (G3 `system_data_file`).
- `mods/host/install_mods.py`: `--only`, `--transport`/`--usb-port`/`--product`,
  G3 1600 auto-detect (`/data/local/odji` dev-root/state), base64 shell push
  fallback, dynamic warning path, `ODJI_STATE_DIR` passed to the relaunch, and
  manifest `devices` filtering for the detected model (G3 plans/pushes only
  the 15 audited G3-supported mods; N3-only/G2-only/unlisted dirs such as
  `menu-inject`, `buzzer-mute`, `g2-video0`, `pc-display`, `wms-*`,
  `duss-probe`, `hdvt-channel` are excluded; `--only` for an unsupported mod
  fails).
- `mods/host/odji_ctl.py`: per-model path overrides from
  `[devices.g3]` in `mods/manifest.toml`; transport/product/USB selection;
  G3 state writes use the shared push fallback; `install-persist` refuses G3
  clearly; G3 remains guarded behind `--allow-g3` / `ODJI_ALLOW_G3=1` (still
  required after the 2026-12-23 live validation). Follow-up fix:
  `preload.list` is now built only from actually
  installed preload `.so` files (desired manifest defaults such as
  `duml-probe` whose build artifact is absent used to be written into
  `LD_PRELOAD`, making the agent preflight roll back); `mods/device/odji_agent.sh`
  filters missing `.so` in `build_preload` and polls the manual UI during the
  8 s settle window, rolling back as soon as the process disappears instead of
  holding the stock UI down.
- `mods/mods/resource-redirect`: added to `mods/Makefile` (and thus the Docker
  NDK build), new `build.sh`/`test_host.sh` LD_PRELOAD integration test; fixed
  `real_access` lazy resolution; `sdr/odji_analog_start.sh` gained `--serial
  <adb-serial>`, deploys `mod_resource_redirect.so`, and includes it in the
  printed UI `LD_PRELOAD`.
- `mods/manifest.toml`: G3 `firmware_seen` = 1400 + 1600; G3 paths under
  `/data/local/odji`; port-ready capability note; added `sounds`,
  `background`, `sdr-view` entries; `input-guard` corrected to `preload`;
  G3 support enabled for audited mods; `menu-inject` N3-only.
- `tools/root/adb_enable.py`, `tools/root/die_status.py`: pyusb selection
  (`--usb-port`, `--bus-device`, `--product`, `--transport`, `--serial`);
  `UsbTransport.find()` gained optional selectors and `require_unique`; tools
  refuse ambiguous multi-device buses.
- `tools/root/vendor_push.py`: deterministic adb/USB selection; explicit G3
  refusal before any `/vendor` or RCE action; N3 path preserved.
- `tools/safe-restore/safe_restore.py`: `--transport`/`--usb-port`/`--product`/
  `--serial` selection; G3 profile + extended manifest identity fields
  (`profile`, `build_id`, `android_release`, `android_sdk`,
  `build_date_utc`); `--auto` probes su write and on G3 prints the exact
  SELinux/RCE boundary and refuses with rc=2 (N3 fw 0900 fallback unchanged);
  `write_transport_choice()` covered by selftest.
- `tools/safe-restore/rescue_die.py`, `tools/rescue/n3_rescue.py`: selection
  flags, G3 1600 hints, G3 staging default `/data/local/odji/die_probe` for
  `rescue_die.py`.
- `tools/keep_awake.sh`: comments updated with verified 1600 `dji_sys`
  evidence; optional `ODJI_KEEP_AWAKE_PIDFILE` for G3 staging. Behavior
  unchanged.

---

## 4. Keep-awake 1600 verification (static)

`full/system/bin/dji_sys` (Ghidra export
`analysis/artifacts/dji_sys/decomp.c`):

- `ac103_init_subscriber(..., "gui_user_status", ac103_gui_info_callback)` at
  decomp line 85593; callback `0x19cc40` calls `ac103_usb0_into_suspend(1)` on
  byte `0` and `(0)` + RTC/BT re-enable on byte `1` (lines 87110-87157).
- `ac103_usb0_into_suspend` @ `0x19dab0`; `sys_ac103_usb_control` @ `0x1985f0`
  executes `echo %d > /sys/class/typec_usb_%d/typec_usb/otg_state` with index
  `0` (lines 84756-84830). `wa140`/`wa141`/`wa233` otg_state threads use the
  same sysfs format.
- Both `ac103_enable_shutdown_lock` @ `0x198ddc` and `ac103_shutdown` @
  `0x19934c` call `duss_access_file("/data/sysmode/ac103_disable_shutdown")`
  and return early when present (decomp lines 85038-85065, 85223-85250).
- Strings present: `gui_user_status`, `otg_state`, `/data/sysmode`,
  `/data/sysmode/ac103_disable_shutdown`.

---

## 5. Open items and live-bench closeout

1. **Live G3 1600 UI runtime validation — completed 2026-12-23 (§7).**
   Loader `mods loaded: 8`, display-hook target resolution, input-guard/
   clip-poll/sounds/background/resource-redirect runtime hooks, session-2
   background home override, `capture` dmabuf frame dumps and stock-UI restore
   all passed live.
2. `background` and `resource-redirect` fortified `__open_2` gap: both now
   export `__open_2` wrappers; `resource-redirect` also covers `fopen`, and its
   host LD_PRELOAD test exercises `fopen`/`open`/`__open_2`/`access`/`stat`
   plus write-passthrough and missing-target fallback. Live G3 UI behavior of
   both wrappers was exercised in the 2026-12-23 session (resource-redirect
   live redirect and background home override passed).
3. `analog-menu` hardware backlight sysfs path
   `/sys/class/backlight/aw99703-bl/brightness` is N3-specific; a read-only G3
   SD OS check on 2026-12-23 found `/sys/class/backlight/` empty (no
   `aw99703-bl` or other class entry; evidence
   `/home/lenny/.opendji-safe/g3-1600-live/dcache-universal-clean-20261223/backlight.txt`).
   The row therefore degrades read-only on G3 (no write attempted on absence),
   and that sysfs class exposes no G3 hardware brightness control.
4. `buzzer-mute` is **N3-only** (removed from G3 manifest devices): 1600 packs
   `SoundWithBuzzerPolicy` thunks into 8/12-byte regions that the 16-byte
   inline patch would overwrite; runtime guard refuses G3 builds and logs.
   `duss-probe` symbol hooks remain symbol-present on 1600 but manifest keeps
   it off G3 (N3 + G2 static); it was not exercised in the 2026-12-23 G3 live session
   (excluded by manifest `devices` filtering), so no G3 runtime claim is made.
5. `menu-inject` cannot be ported with the N3 GOT offsets; its G3 1600
   object-vtable locations are unknown/unidentified in the Ghidra index.
   Guarded by build gate (`29024` only); manifest N3-only.
6. `odji_analog_start.sh` (`sdr/`) prints/exports `ODJI_STATE_DIR=$ODJI_DIR`
   and `ODJI_MODS_DIR=$ODJI_DIR/mods` in the UI launch command, deploys and
   preloads `mod_resource_redirect.so`, and accepts `--serial <serial>`
   (`ADB="$ADB -s <serial>"`). The UI launch itself remains manual (the script
   does not kill/start `dji_glasses`); mods also auto-detect G3
   `/data/local/odji` when legacy `/data/local/tmp/odji` is absent.
7. `die_status.py --send` on G3 1600 with ADB enabled: live validation shows
   the ADB composition exposes only USB interfaces `0,1,2` (`acm,adb`) and no
   MI4 DUML interface (`ff/43/01`, endpoints `0x04/0x85`), so DUML discovery
   fails by design in that composition (documented in `die_status.py` help and
   `--selftest` remains offline). Raw DUML requires the stock composition /
   power-cycle.
8. Live validation (2026-12-20, G3 transport 1, root `su`, enforcing SELinux):
   `safe_restore backup panic` + `verify --live` rc=0; `rehearse --yes --auto`
   refused rc=2 with the G3 SELinux/`19/31` boundary; `vendor_push --probe`
   refused rc=1; `install_mods --probe` and `odji_ctl status --allow-g3`
   succeeded. Follow-up fix: `install_mods.py` now filters planned/pushed mods
   by `mods/manifest.toml` `devices` for the detected model (G3 pushes only
   the 15 audited G3-supported mods; no `menu-inject`, `buzzer-mute`,
   `g2-video0`, `pc-display`, `wms-*`, `duss-probe`, `hdvt-channel`,
   diagnostics).

---

## 6. Host tests run

- `python3 tools/safe-restore/safe_restore.py selftest`
- `python3 -m unittest discover -s tools/tests -p 'test_device_tools.py'`
- `python3 -m unittest discover -s mods/tests -p 'test_odji_ctl.py'`
- `PYTHONPATH=tools/duml python3 -m unittest discover -s tools/duml/tests`
- `make -C mods check-host` and `make -C mods test-host` (or the individual
  `mods/mods/*/test_host.sh`, `mods/loader/test_host.sh`, now including
  `mods/resource-redirect/test_host.sh`)
- `python3 -m unittest discover -s sdr -p 'test_*.py'` (includes
  `test_sdr_stage_dir.py` cases for `--serial` and resource-redirect preload)
- `python3 tools/root/adb_enable.py --send` (dry-run selftest)
- `python3 tools/root/die_status.py --selftest`
- `sh -n tools/keep_awake.sh`

---

## 7. Track 4 live runtime-validation (G3 1600 SD OS, 2026-12-20/23)

**Initial session (2026-12-20, staging/state live-verified)** — evidence
`/home/lenny/.opendji-safe/g3-1600-live/mods-live-20261220/`:

- Explicit `--serial G3SDADB` selection works across the host tools:
  `install_mods.py --probe --serial G3SDADB` detected `G3 1600`;
  `odji_ctl.py status --allow-g3 --serial G3SDADB --json` returned
  `model=g3`, `state_dir=/data/local/odji`, `mods_dir=/data/local/odji` with
  serial masked as `SERIAL`; `doctor` found device/root/build artifacts;
  `apply` dry-run planned `resource-redirect`, `duml-probe`, `sdr-status`.
- `install_mods.py --serial G3SDADB --yes --i-own-this-device --no-restart`
  staged loader + 8 G3 mod `.so` files (`analog-menu`, `background`,
  `clip-poll`, `display-hook`, `input-guard`, `resource-redirect`, `sdr-view`,
  `sounds`) plus `mod.json` descriptors under `/data/local/odji`; all 9 `.so`
  device SHA-256 hashes matched host `mods/build`. No `/data/local/tmp/odji`
  was created. `adb push` succeeded because SD OS is permissive and
  `/data/local/odji` is mode 0777; the SELinux-safe base64 fallback remains
  host-tested (not forced live).
- `odji_ctl.py install resource-redirect --allow-g3 --serial G3SDADB --apply`
  rc=0; `apply`/`disable`/`enable` produced intent
  `resource-redirect, display-hook, input-guard, clip-poll, sounds, background,
  analog-menu, sdr-view`, 8 enabled markers, and a 7-entry `preload.list`
  (loader + 6 interposers; missing `duml-probe`/`sdr-status` artifacts were
  correctly omitted).
- `odji_ctl start --apply` then failed and G3 left USB; this was traced on
  2026-12-23 to `resource-redirect`'s preload constructor deadlocking on
  bionic during early startup (`__thread`/emutls and `dlsym` before init), not
  to the device itself. The fixes are included below.

**2026-12-23 live runtime session (all checks passed)** — evidence
`/home/lenny/.opendji-safe/g3-1600-live/mods-live-20261223c/` (G3 `e3t_zv902`,
build `38460`, SD OS, explicit `G3SDADB`, root `su:s0`, SELinux Permissive;
N3 never targeted):

- Preflight `status`/`doctor`/`apply` dry-run, staging of loader + 8 mods with
  matching hashes, `odji_ctl install/apply/disable/enable`, and the 7-entry
  preload list all passed again (`8 G3 mod .so`; `/data/local/tmp/odji` not
  created).
- Session 1 (`odji_ctl start --apply`, 8 mods): loader log showed
  `mods loaded: 8` and all eight `mod loaded:` lines; frames flowed with
  `health=1`; display-hook resolved the real `duss_hal_display_push_frame`
  pointer matching `libduml_hal.so` load bias + `0x1fd3c`
  (`libduml_hal` first LOAD maps file offset 0 at vaddr `0x2000`, so the r-x
  mapping start is bias+`0x2000`); input-guard resolved key/touch reals and
  toggled `flag=1` with `overlay-on` and `flag=0` after removal; clip-poll
  armed and counters advanced; sounds sink, background open/openat resolved;
  resource-redirect loaded 2 rules and logged live asset redirects; mods.list,
  `/proc/<pid>/maps` (loader + all 8 mods) and UI environment
  (`ODJI_STATE_DIR`, `ODJI_MODS_DIR`, `LD_PRELOAD` loader) matched.
- Session 2 (`odji_ctl start --apply --clear-kill-switch`, resource rules
  cleared to 0): all 8 mods loaded, display-hook/frames health OK, and
  `background.log` logged `served: /data/local/odji/bg/home.jpg`, confirming
  the LD_PRELOAD chain `resource-redirect -> background -> libc`.
- `odji_ctl stop --apply` after both sessions restored stock `dji_glasses`
  (`dji_services` context, no mod mappings, no `LD_PRELOAD`/`ODJI_*` env, no
  `s2_sdr_daemon` left). Cleanup removed staged test files and left the stock
  SD OS healthy.
- **Runtime fixes landed from this session:** `resource-redirect` now opens
  its log/rules with raw syscalls + `fdopen` in the constructor, avoids
  `__thread`/emutls and pre-init `dlsym` during startup calls, resolves
  `RTLD_NEXT` only after init, and forwards through it to preserve downstream
  interposers; `map_path` uses a caller-owned stack buffer. `capture` fixes
  `CAP_DIR` string formatting so `mod_capture.so` builds; a separate live
  capture run produced two 1920x1080x4 dmabuf dumps (see
  `findings/firmware/zv902-1600-sdos-live.md` §8.1).
- **Residual:** `G3VIDEO` was untouched by mods cleanup; pre-existing files
  from another concurrent live session were left in place. No G3 mod files
  or logs remain under `/data/local/odji` after final cleanup (only the
  existing `s2_usb3_ctl`/`s2_ap_hook.bin`/`die_probe` helpers).
