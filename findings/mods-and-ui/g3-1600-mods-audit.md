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
| `duss-probe` | `duss_event_handle_one` / `duss_event_send` exported by `libduml_frwk.so` | both exports preserved on 1400/1600 (ELF64 AArch64); signatures 2-arg `int`; first 16 bytes non-PC-relative on both functions; state paths via `odji_state_file()` | **G3 enabled** (`devices=["n3","g2","g3"]`, `default=false`, `target_g3="ui"`); static + host-tested/built + **live hook-injected 2026-12-23** (515 events/25 s, `match=0`, no `0x510003` standalone); N3 target remains `dji_sys` |
| `memfd-probe` / `mount-test` / `vendor-test` / `pc-display` / `g2-video0` | diagnostics / N3 OMX / G2 VIDEO0 routes | not part of SDR/analog G3 stack; paths/log targets not changed except `mount-test`/`vendor-test` log paths | N3/G2-only, documented |

### 2.3 `duss-probe` G3 1400/1600 audit (2026-12-23, static)

- **Artifacts:** 1600 `full/system/lib64/libduml_frwk.so` is ELF64 AArch64
  Android 28, SHA-256 `917f9fbfdaf977d7b323a577e8edd27272112d96152aa435df64597323a11c36`
  (BuildID `4ce891e191bd9350612d577866d8665b`); 1400
  `fw-1400zv902/root/lib64/libduml_frwk.so` has the same layout/sizes, SHA-256
  `5fd8847404ea232023dabf7feb9513caff4a91dba33ba7ace1c2d8ca91dd3603`
  (BuildID `99cda2f0fe26c70bc1c8cc982fbb415a`). Both keep the exports:
  `duss_event_handle_one` @ `0x108ae8` (1600) / `0x108894` (1400), 1512 B;
  `duss_event_send` @ `0x10cba4` (1600) / `0x10c950` (1400), 128 B.
- **Callers / ABI:** `dji_sys` and `dji_glasses` both `NEEDED libduml_frwk.so`
  and import `duss_event_send` via `R_AARCH64_JUMP_SLOT`/PLT on both builds
  (1600: 109 call sites in `dji_sys`, 1 in `dji_glasses`). Neither imports
  `duss_event_handle_one`; it is called internally by `libduml_frwk.so`
  (`bl` at `0x10b5f0`, `0x113398` on 1600). Both prologues consume two pointer
  args (`x0`,`x1`) and return `int` in `w0`; the mod's interposer/hooks were
  changed to `int` accordingly (previously `unsigned long`).
- **Trampoline safety:** the 16-byte forwarding trampoline copies the first
  four instructions and resumes at +16. On 1600 `duss_event_handle_one` starts
  with four `stp` saves (`resume 0x108af8`); `duss_event_send` starts with
  `sub sp`/`str x19`/`stp x29,x30`/`add x29` (`resume 0x10cbb4`). 1400 has the
  identical sequences at `0x1088a4`/`0x10c960`. No PC-relative instructions or
  branches occur in the overwritten 16 bytes, so the copied prologue is safe.
  Hooks are symbol-resolved and offset-independent; the worker only opens
  `libduml_frwk.so` when its mapping already exists in `/proc/self/maps` (via
  the library handle, so a preloaded `duss_event_send` export cannot shadow
  the real symbol), and never pulls the DUSS framework into unrelated carriers.
- **Target / state handling:** stock `dji_sys` and `dji_glasses` both execute
  from `dji_services_exec` -> `u:r:dji_services:s0` (`vendor_file_contexts`).
  G3 mods staged in `/data/local/odji` (`system_data_file`) can be mapped/
  executed by `su:s0` only; stock `dji_services` has no `execute` rule there.
  Therefore the manifest keeps N3 `target="dji_sys"` (`preload.dji_sys.list`)
  and adds `target_g3="ui"` so `odji_ctl`/`odji_agent.sh` do not write a
  `preload.dji_sys.list` for G3 and the G3 root-`su` `dji_glasses` session loads
  it through the loader's enabled marker. `duss_capture.py` was ported to
  both layouts: N3 verifies `/vendor/libodji_loader.so` +
  `/vendor/mod_duss-probe.so` + `preload.dji_sys.list` + enabled marker;
  G3 copies loader+probe into an isolated `/data/local/odji/duss-probe-run/`
  tree (fresh `state/`, enabled marker), runs `dji_glasses -g -f` with
  `LD_PRELOAD=loader:probe ODJI_DUSS_AUTOSTART=1`, saves evidence, restores
  `dji.glasses_service=1` and removes the run tree. `dji_sys` is refused on
  G3 (shutdown router/fork-server; would require unsupported `su` relaunch).
  State/log paths use `odji_state_file()` (`/data/local/tmp/odji` on N3,
  `/data/local/odji` on G3).
- **Manifest/build/tests:** `[mods.duss-probe]` now has `devices=["n3","g2","g3"]`,
  `default=false`, `needs_ui_restart=true`, `target_g3="ui"`; added to
  `mods/Makefile` (`all`/`check-host`/`test-duss-probe`). Host tests cover the
  parser, `duss_capture` N3/G3 plan+run/restore self-test, `duss_link_table`,
  `odji_ctl` per-model target/index/plan and G3 apply, and
  `install_mods.py` G3 plan inclusion (16 G3-supported mods; duss-probe not in
  `LD_PRELOAD`). Built with NDK r27c (Docker `opendji-mods-builder`);
  `mod_duss_probe.so` SHA-256
  `af131b201b967c8a3a12f3f0f36e579026779d7a63f1995424348a663587d3d4`,
  ELF64 AArch64 Android 28, exports `odji_mod_entry` + `duss_event_send`.
- **G3 live injection (2026-12-23, isolated run):** staged loader +
  `mod_duss_probe.so` in `/data/local/odji`, then `duss_capture.py --run`
  copied them into `duss-probe-run/` and launched `dji_glasses -g -f` with
  `LD_PRELOAD=loader:probe ODJI_DUSS_AUTOSTART=1`. Loader log: `mods loaded: 1`
  (`duss-probe v0.1.0`); probe log: `hooked duss_event_handle_one` +
  `hooked duss_event_send`, `stats seen=515 match=0` over 25 s. No `0x510003`
  WMS link-state event appeared standalone without an O4/WMS link; the
  capture timed out (no `duss-0x510003.bin`; the `.bin.missing.txt` in
  evidence is only an attempted-pull error text) and `duss_capture.py`
  returned 1. Stock `dji_glasses` was restored (`init.svc.dji_glasses=running`,
  `u:r:dji_services:s0`) and staging/run files were removed. Evidence:
  `/home/lenny/.opendji-safe/g3-1600-live/duss-probe-20261223c/`.

### 2.4 Loader / mod API safety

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
  `menu-inject` was later ported to the same helpers for N3 1300 (still
  build-gated to 0900/29024); `pc-display`/`g2-video0` also use the helpers.
  **2026-12-25 N3 `1300` static follow-up:** `mods/api.h` now defines the
  `odji_state_dir()`/`odji_state_path()`/`odji_state_file()` helpers and
  `loader/loader.c` uses them; host scripts accept `ODJI_STATE_DIR`/`--dev-state`
  and `install_mods.py`/`odji_ctl.py`/`odji_agent.sh` gained base64 root-shell
  push fallback and configured-state persist blocks (tests in
  `mods/host/test_elf_validate.py`, `mods/tests/test_odji_ctl.py`,
  `mods/loader/test_host.sh`); `vendor_push.py` now has
  `--transport auto|rce|sys_perf`, base64 staging and fixed mount parsing
  (`tools/root/tests/test_vendor_push.py`). The full G3 host-tool port
  (`tools/common/adb_select.py`, auto-detection and manifest filtering) is
  described above from the G3 live branch; this static branch implements the
  portable state-dir/base64/sys_perf pieces only.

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
  the 16 audited G3-supported mods, including opt-in `duss-probe`; N3-only/
  G2-only/unlisted dirs such as `menu-inject`, `buzzer-mute`, `g2-video0`,
  `pc-display`, `wms-*`, `hdvt-channel` are excluded; `--only` for an
  unsupported mod fails). `duss-probe` is a dlopen/inline hook, not an
  `LD_PRELOAD` entry.
- `mods/host/odji_ctl.py`: per-model path overrides from
  `[devices.g3]` in `mods/manifest.toml`; transport/product/USB selection;
  G3 state writes use the shared push fallback; `install-persist` refuses G3
  clearly; G3 remains guarded behind `--allow-g3` / `ODJI_ALLOW_G3=1` (still
  required after the 2026-12-23 live validation). Per-model target overrides
  (`target_<model>` in a mod table, e.g. `duss-probe` `target_g3 = "ui"`) are
  reflected in `mods.index` and `preload.dji_sys.list` decisions. Follow-up fix:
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
  G3 support enabled for audited mods including `duss-probe`
  (`devices=["n3","g2","g3"]`, `default=false`, `target_g3="ui"`);
  `menu-inject` N3-only.
- `mods/host/duss_capture.py` / `duss-probe`: G3 1400/1600 symbol/ABI/prologue
  audit + opt-in manifest enablement; capture tool ported to N3
  (`/vendor` + `/data/local/tmp/odji`, `dji_sys`) and G3
  (`/data/local/odji`, root-`su` `dji_glasses`, isolated
  `duss-probe-run/` tree, explicit device selection, evidence save and
  finally restore); see §2.3.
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
   `duss-probe` is now **G3-enabled** (`devices=["n3","g2","g3"]`, `default=false`,
   `target_g3="ui"`): 1400/1600 `libduml_frwk.so` exports and 2-arg `int` ABI
   verified, both 16-byte prologues are non-PC-relative (safe trampoline),
   state paths use `odji_state_file()` and the G3 target is the root-`su`
   `dji_glasses` UI session (stock `dji_services` cannot map-exec
   `/data/local/odji` mods; `dji_sys` is never relaunched on G3). Host tests
   and NDK build pass; G3 live hook injection was validated on 2026-12-23
   (515 DUSS events/25 s, no `0x510003` link-state event standalone without an
   O4/WMS link; see §2.3/§7), so only the payload capture still needs a live
   O4/WMS link; N3 `dji_sys` capture remains live-unverified.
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
   the audited G3-supported mods — 16 after `duss-probe` enablement — with no
   `menu-inject`, `buzzer-mute`, `g2-video0`, `pc-display`, `wms-*`,
   `hdvt-channel` or diagnostics).

---

## 6. Host tests run

- `python3 tools/safe-restore/safe_restore.py selftest`
- `python3 -m unittest discover -s tools/tests -p 'test_device_tools.py'`
- `python3 -m unittest discover -s mods/tests -p 'test_odji_ctl.py'`
- `PYTHONPATH=tools/duml python3 -m unittest discover -s tools/duml/tests`
- `make -C mods check-host` and `make -C mods test-host` (or the individual
  `mods/mods/*/test_host.sh`, `mods/loader/test_host.sh`, including
  `mods/resource-redirect/test_host.sh` and
  `mods/mods/duss-probe/test_host.sh`, plus
  `python3 mods/host/duss_capture.py --self-test` and
  `python3 mods/host/duss_link_table.py --self-test`)
- `sh mods/mods/duss-probe/build.sh` (NDK r27c in Docker) →
  `mods/build/mod_duss_probe.so` ELF64 AArch64 Android 28, validated with
  `mods/host/elf_validate.py`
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

**duss-probe G3 live attempt (2026-12-23 ~18:13 CET, read-only baseline only
— injection skipped):** under `flock /tmp/opencode/g3-hw.lock`, explicit
`G3SDADB`/`e3t_zv902`/build `38460` verified, shell `uid=0` `u:r:su:s0`,
SELinux Permissive; evidence
`/home/lenny/.opendji-safe/g3-1600-live/duss-probe-20261223/`
(`baseline.txt`, `baseline-extra.txt`, `live-status.txt`). The G3 UI was not
stock at baseline: `init.svc.dji_glasses` was `[stopped]` and a manual
`dji_glasses -g -f` (PID 2516, PPid 2507, `u:r:dji_services:s0`) was running
under a concurrent tinkerglass live session
(`/vendor/tinkerglass/v0.5.0-dev-3bccf407-2670f989/bin/tgd start --detach`,
`tinkerglass_hub`/`tinkerglass_link`, tinkerglass `LD_PRELOAD`). Restarting
`dji_glasses` or flipping `dji.glasses_service` would have killed that
session and could not restore it safely, so duss-probe injection was skipped
and no device files/services were changed (only read-only adb queries; N3
`987654321ABCDEF` and Wi-Fi `alioth` were never targeted). No G3 live capture
claim is made; static + host tests + NDK build stand.

**duss-probe G3 live validation (2026-12-23 ~20:06 CET, completed):** after
the card reprovision restored the stock SD OS UI, staged
`libodji_loader.so` + `mod_duss_probe.so` (`af131b20…`) in `/data/local/odji`
and ran `duss_capture.py --run --yes --serial G3SDADB --model g3 --timeout 25`.
The isolated root-`su` `dji_glasses` launch loaded `duss-probe v0.1.0`, hooked
`duss_event_handle_one` and `duss_event_send`, and counted 515 DUSS events in
25 s with `match=0` (no `0x510003` link-state event while standalone without
O4/WMS link; no payload capture). The tool restored stock `dji_glasses`
(`u:r:dji_services:s0`, VOP0 1920x1080@100), removed the run tree; the test
staging `/data/local/odji` and overlay test script `/data/g3/custom_os_handoff.sh`
were then removed and the device rebooted cleanly (no marker, no hook/daemon,
G3VIDEO 15 clips + MISC DBs intact). Evidence:
`/home/lenny/.opendji-safe/g3-1600-live/duss-probe-20261223c/`.
