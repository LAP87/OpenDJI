# duss-probe — DUSS `0x510003` link-state probe

`mod_duss_probe.so` LD_PRELOADs into a DUSS host process, inline-hooks
`duss_event_handle_one` in `libduml_frwk.so` with a forwarding trampoline, and
logs/dumps `0x510003` DUSS messages. It also exports a pass-through
`duss_event_send` interposer for processes whose PLT calls are visible but
whose code page cannot be patched.

Built/tested as a standalone mod (`sh build.sh`, `sh test_host.sh`); it is a
`hook` target `dji_sys` in `mods/manifest.toml`, not a UI preload.

## G2 (`e3t_zv900`, build `19109`) — STATIC analysis only

Evidence: `/home/lenny/.opendji-safe/zv900/g2_full_pull_20261223_173158_0112_root/`
(slot2 19109 active; `extracted/slot2/system/lib64/libduml_frwk.so`, sha256
`31a5db72…f3c6`, byte-identical to the local `host_libduml_frwk.so` Ghidra
input) and the slot1 13472 comparison.

| Check | G2 result |
|---|---|
| Architecture | ELF64 little-endian AArch64 (`arm64-v8a`, `abilist32=`) |
| Exports | `libduml_frwk.so` exports **both** `duss_event_handle_one` (`0xc1d74`, 864 B) and `duss_event_send` (`0xc43d8`, 28 B) in 19109. Slot1 13472: `0xbf3bc`/864 B and `0xc1a20`/28 B. |
| Signatures | `int duss_event_handle_one(void *client, void *msg)`; `int duss_event_send(void *client, void *msg)` (28-byte wrapper clears header offsets `+4`/`+10` and tail-branches to `duss_event_send_v2`). |
| Inline hook | First 16 bytes of both functions are PC-relative-free (`stp`/`sub` prologue; `cbz`/`strh` wrapper). The existing 16-byte `ldr x16,#8; br x16` + trampoline and `duss_event_send` LD_PRELOAD interposer need **no G2-specific code change**. |
| Header | 20 bytes, same offsets as N3/G3: `msg_id` u32@0, `from_machine` u16@4, `from_host` u16@6, `attr` u16@8, `attr_ext` u16@0xa, `seq` u16@0xc, reserved u16@0xe, `len` u32@0x10, payload@0x14. G2 `duss_event_send_v2` checks `len <= event_handle_buffer_size - 0x14`; `duss_event_handle_one` reads fields at `+0/+4/+6/+8/+12/+16`. |
| Processes | `libduml_frwk.so` is a shared library with `DT_NEEDED` in many G2 binaries, including `dji_sys`, `dji_glasses`, `dji_network`, `dji_wlm`, `dji_media_server`, `dji_sdrs_agent`, `dji_agent`, `dji_amt`, `dji_blackbox`, `dji_config_store`, `dji_lte`, `duss_shell` (per-process mapping; there is no single owner). Live `ps` on 19109 showed `dji_sys` and `dji_glasses` running as init-spawned root services. |
| Target event caveat | `0x510003` exists in G2 `dji_lte` (`push_link_report_info`, host `0x0907`/`0x0e07`), which is stopped by default (`dji.lte_service=0`, `init.svc.dji_lte: stopped`). G2 `dji_wlm` `wlm_link_state_manage_task` builds `0x51000c` (10-byte payload) for its link-state sync, not `0x510003`. The probe still logs other `0x51xxxx` headers; whether `0x510003` appears on G2 live is unverified. |

## G2 deployment status — FAIL CLOSED / live validation pending

G2 root (`/data/enable_uvc` SSID-injection marker; full pull ran root ADB
`uid=0`, `u:r:su:s0`, slot2 active) and the staging paths used by the live G2
launcher (`sdr/g2_analog_start.sh`) are grounded:

- loader: `/data/local/tmp/odji/libodji_loader.so`
- mods: `/data/local/tmp/odji/mods/`
- state/logs: `/data/local/tmp/odji/` (`shell_data_file`)

However, **no verified G2 service-domain launch/preload path for `dji_sys`
exists**: `dji_sys` is init-spawned by `system/etc/init/dji_system.rc`
(`dji.system_service=1`), and G2 SELinux gives root `su:s0` no
`shell_data_file` allow (full pull `ls /data/local/tmp` was denied; the live
G2 launcher only covers `dji_glasses`). Therefore:

- `mods/manifest.toml` records `[devices.g2]` metadata and lists `g2` in
  `[mods.duss-probe] devices`, but `[capabilities] g2 = false`.
- `install_mods.py` filters a G2 plan accurately (only `duss-probe` is
  listed) and refuses live `--yes` execution (fail closed).
- `duss_capture.py --run` detects `e3t_zv900` and refuses before touching
  `dji_sys`; `odji_ctl.py` reports the g2 capability blocker.

A live G2 session must verify a service-domain `dji_sys` preload/launch path
(and whether `0x510003` or `0x51000c` is the relevant event) before flipping
`g2 = true` or claiming capture.
