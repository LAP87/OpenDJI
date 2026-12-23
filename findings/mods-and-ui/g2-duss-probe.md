# Goggles 2 (`e3t_zv900`, build `19109`) — `duss-probe` static compatibility

**Status:** ✅ STATIC symbol/header compatibility + ✅ G2 manifest metadata;
⚠️ manifest capability `g2 = false` / live `dji_sys` launch **blocked**
(live validation pending; no hardware commands were sent for this audit).

**Evidence root:** `/home/lenny/.opendji-safe/zv900/g2_full_pull_20261223_173158_0112_root/`
(slot2 active, Android 9 build `19109`; slot1 build `13472` for comparison).
Local Ghidra input `host_libduml_frwk.so` is byte-identical to slot2
`extracted/slot2/system/lib64/libduml_frwk.so` (sha256
`31a5db7273123c81c20135744630f3d2aa28206fca4af625d85324b7ed7af3c6`).

## 1. ELF / symbol verification (STATIC)

- `build.prop`: `ro.product.device=e3t_zv900`, Android 9 (SDK 28),
  `ro.product.cpu.abilist=arm64-v8a`, `abilist32=` (empty). Host binaries are
  ELF64 AArch64; the 32-bit `pigeon/.../system/lib/libduml_frwk.so` is the
  separate baseband rootfs and was not used.
- `/system/lib64/libduml_frwk.so` (slot2/19109) exports **both** probe targets:

| Symbol | slot2 build 19109 | slot1 build 13472 | Size |
|---|---|---|---|
| `duss_event_handle_one` | `0xc1d74` | `0xbf3bc` | 864 B |
| `duss_event_send` | `0xc43d8` | `0xc1a20` | 28 B |

- `duss_event_send` checks `client`/`msg` non-null, zeroes `u16` fields at
  `msg+4` and `msg+10`, and tail-branches to `duss_event_send_v2` (`0xc43f4`).
- `duss_event_handle_one` reads `client` in `x0`, `msg` in `x1`, and returns
  `int` in `w0`; `duss_event_send` likewise uses `(client, msg) -> int`.
- First 16 bytes of both targets contain no PC-relative instructions
  (`stp`/`sub` prologue; `cbz`/`strh` wrapper). The existing 16-byte
  `ldr x16,#8; br x16` + trampoline (`hookkit.h`) and the `duss_event_send`
  LD_PRELOAD interposer are therefore **compatible without G2-specific code
  changes**.

## 2. DUSS header/payload layout (STATIC)

G2 19109 matches the N3/G3 20-byte header exactly (verified from
`duss_event_handle_one`, `duss_event_send_v2`, `duss_event_get_cmd_desc`,
`duss_event_send_by_channel_as_v2`, and the handler log format strings):

| Offset | Field | Evidence |
|---:|---|---|
| `0x00` | `msg_id` u32 | handler loads `ldr w,[msg]` |
| `0x04` | `from_machine` u16 | `ldrh [msg,#4]` |
| `0x06` | `from_host` u16 | `ldrh [msg,#6]` |
| `0x08` | `attr` u16 | `ldrh [msg,#8]`; handler tests `0x60`/`0x80` bits |
| `0x0a` | `attr_ext` u16 | `duss_event_send` clears `[msg,#10]`; send-by-channel loads `[msg,#10]` separately |
| `0x0c` | `seq` u16 | `ldrh [msg,#12]` |
| `0x0e` | reserved u16 | not read by handler/send-by-channel |
| `0x10` | `len` u32 | `ldr w,[msg,#16]` |
| `0x14` | payload | `duss_event_send_v2` compares `len` against `event_handle_buffer_size - 0x14` |

So `dp_parse()`'s 20-byte header and payload-at-`0x14` are unchanged.

## 3. `0x510003` vs G2 reality

- `0x510003` (encoded as `mov w,#3; movk w,#0x51,lsl#16`) is built in G2
  **`dji_lte`** (`push_link_report_info`, `hardware/dji/service/lte/link_report/common/lte_link_report_common.c`)
  and sent via `duss_event_send` to host `0x0907` (or `0x0e07`), with the
  same 20-byte header and payload copied after offset `0x14`.
- The pulled/19109 live `ps` and properties show `dji_lte` **stopped**
  (`dji.lte_service=0`, `init.svc.dji_lte: stopped`).
- G2 **`dji_wlm`** `wlm_link_state_manage_task` (`0x3aa64`) builds
  `0x51000c` (`mov w26,#4; movk w26,#0x51,lsl#16; add w9,w26,#8`) for
  `wlm_link_state_sync_to_sdr`, with a 10-byte payload at `+0x14`; no
  `0x510003` immediate/data exists in G2 `dji_wlm`. G2 `dji_network` has
  `wms_start_event`/`wms_duss_event_send` strings but imports
  `duss_event_send_sync`/`send_self` (not `duss_event_send` via JUMP_SLOT).
- Consequence: the existing `0x510003` matcher is retained (N3/G3 semantics)
  and logs other `0x51xxxx` headers; whether `0x510003` is emitted in a G2
  live session is **unverified** and likely requires `dji_lte` activity, not
  the default G2 WLM path. This is a live-validation open item, not a symbol
  or header incompatibility.

## 4. Process ownership of `libduml_frwk.so` (STATIC)

`libduml_frwk.so` is a shared library with `DT_NEEDED` in many G2 binaries;
each process maps its own copy. The slot2 scan found it linked by `dji_sys`,
`dji_glasses`, `dji_network`, `dji_wlm`, `dji_media_server`, `dji_sdrs_agent`,
`dji_agent`, `dji_amt`, `dji_blackbox`, `dji_config_store`, `dji_lte`,
`duss_shell`, media/OMX libraries and others. Exact PLT imports in 19109:

- `dji_sys`: `duss_event_send` (`JUMP_SLOT`), `duss_event_send_sync`,
  `duss_event_send_self`.
- `dji_glasses`: `duss_event_send` (`JUMP_SLOT`).
- `dji_wlm`: `duss_event_send`, `duss_event_send_sync`,
  `duss_event_send_multi_package`, response helpers.
- `dji_sys` and `dji_glasses` ran as init-spawned root services in the pulled
  live `ps` (`dji_system.rc`: service `dji_sys` on `dji.system_service`;
  `dji_glasses.rc`: service `dji_glasses -g -f` on `dji.glasses_service`).

## 5. Root / staging / target launch (G2)

- **Root (grounded):** G2 root ADB uses the `/data/enable_uvc` marker from
  SSID shell injection (`findings/root-and-security/zv900-goggles2-recon.md`,
  GxVRX, fw V01.05 target); 2026-12-23 full-pull README records root ADB
  `uid=0`, `u:r:su:s0`, `/data/enable_uvc` present, slot 2 active.
- **Staging paths (grounded):** existing live G2 launcher
  `sdr/g2_analog_start.sh` / `docs/guides/g2-analog.md` stages
  `/data/local/tmp/odji/libodji_loader.so` and `/data/local/tmp/odji/mods/`;
  extracted `userdata.img` confirms `/data/local/tmp/odji` (mode 0775,
  `shell_data_file`) contains `libodji_loader.so` and `mods/` with
  `mod_display_hook.so`/`mod_sdr_view.so`.
- **Target launch (BLOCKED / fail closed):** no verified G2 service-domain
  `dji_sys` launch/preload path exists. G2 SELinux policy (`plat_sepolicy.cil`)
  gives `su` **no** `shell_data_file` rule (`adbd` and `shell` do); the full
  pull's su shell could not `ls /data/local/tmp`. G2 `dji_sys` is init-spawned
  (`system/etc/init/dji_system.rc`, property `dji.system_service`), and there
  is no G2 boot hook/install-persist. The existing live G2 launcher only
  relaunches `dji_glasses`; that path does not cover `duss-probe`'s
  `dji_sys` target.

## 6. Manifest/host changes

- `mods/manifest.toml`: added `[devices.g2]` (`product` `e3t_zv900`/`zv900`,
  firmware `10.00.81.84 / build 19109 (slot2); slot1 build 13472`, root and
  staging paths above, `target_launch = "blocked: ..."`); added `"g2"` to
  `[mods.duss-probe] devices` (`["n3", "g2"]`; G3 intentionally unchanged);
  added `[capabilities] g2 = false` with static/blocker notes.
- `mods/host/install_mods.py`: detects `e3t_zv900` -> `g2`, filters plans
  against manifest `devices` (G2 plan includes only `duss-probe` among
  manifest mods; `g2-video0` remains unlisted), uses the grounded G2 layout
  (loader `/data/local/tmp/odji/libodji_loader.so`, mods
  `/data/local/tmp/odji/mods`, state `/data/local/tmp/odji`), and **refuses
  live `--yes` execution** with the blocker.
- `mods/host/duss_capture.py`: `--run` detects `e3t_zv900` and refuses before
  stopping/starting `dji_sys`; plan notes G2 fail-closed.
- `mods/host/odji_ctl.py`: accepts model `g2` in manifest validation,
  detects `zv900`, reports the `g2` capability blocker, and refuses
  `install-persist` on G2.
- Host tests: `tools/tests/test_device_tools.py` (G2 plan/paths and CLI
  dry-run/refusal), `mods/tests/test_odji_ctl.py` (manifest, paths, gated
  detection), `mods/mods/duss-probe/test_duss_probe.c` (G2 `0x51000c`
  non-match) and `duss_capture.py --self-test` (G2 refusal).

## 7. Remaining live requirements

1. Verify a service-domain `dji_sys` preload/launch path on G2 (or an
   init-preserving hook) without changing `/system`/`/vendor`; then flip
   `capabilities.g2` and test actual hook/PLT behavior in the right domain.
2. Determine whether G2 emits `0x510003` in the default setup (or whether
   `dji_lte`/`0x510003` or `dji_wlm`/`0x51000c` is the intended link-state
   capture on this platform); adjust payload parser only with live evidence.
3. Run `mods/host/duss_capture.py` only after the above; hardware was in use
   by another session and no adb/USB/hardware command was run for this audit.
