# duss-probe — DUSS `0x510003` link-state capture

Symbol-based probe for the DUSS message bus in `libduml_frwk.so`. It
inline-hooks `duss_event_handle_one` (and `duss_event_send`) with the
forwarding 16-byte trampoline from [`hookkit.h`](../../hookkit.h), and also
exports an `LD_PRELOAD` `duss_event_send` interposer. Every handled message is
counted; `0x510003` WMS link-state reports are logged and their 20-byte DUSS
header + payload are written to `<state>/duss-0x510003.bin`.

All files use `odji_state_file()`:

- N3 fw 0900: `/data/local/tmp/odji/duss-probe.log`,
  `/data/local/tmp/odji/duss-0x510003.bin`
- G3 1400/1600: `/data/local/odji/duss-probe.log`,
  `/data/local/odji/duss-0x510003.bin` (or the isolated
  `duss-probe-run/state/` tree used by `duss_capture.py`)

## Device support (manifest: `devices = ["n3", "g2", "g3"]`, `default = false`)

| Device | Target process | Why |
|---|---|---|
| N3 fw 0900 | `dji_sys` (`preload.dji_sys.list`) | Legacy N3 target; not live-verified for capture. |
| G3 1400/1600 | `dji_glasses` (root-`su` UI session; manifest `target_g3 = "ui"`) | Both stock `dji_sys` and `dji_glasses` run in `u:r:dji_services:s0`, which cannot map-exec mods staged on `system_data_file` (`/data/local/odji`). The audited G3 injection path is the root-`su` UI session (live-verified for other mods 2026-12-23). This tool does not relaunch `dji_sys` on G3. |
| G2 build 19109 | `dji_sys` (init-spawned) — **live blocked** | Static symbol/header match only; no verified G2 service-domain `dji_sys` launch/preload path. `capabilities.g2 = false`, `install_mods.py --yes` and `duss_capture.py --run` fail closed. |

The mod is opt-in (`default = false`) because it patches code pages and the
`0x510003` dump is diagnostic.

## G3 1400/1600 static audit (2026-12-23)

Artifacts:

- 1600 `/system/lib64/libduml_frwk.so` —
  SHA-256 `917f9fbfdaf977d7b323a577e8edd27272112d96152aa435df64597323a11c36`,
  BuildID `4ce891e191bd9350612d577866d8665b`
- 1400 `lib64/libduml_frwk.so` —
  SHA-256 `5fd8847404ea232023dabf7feb9513caff4a91dba33ba7ace1c2d8ca91dd3603`,
  BuildID `99cda2f0fe26c70bc1c8cc982fbb415a`
- Both are ELF64 AArch64 Android 28 shared objects. Exports (same sizes on
  1400/1600):

| Symbol | 1600 vaddr | 1400 vaddr | Size |
|---|---|---|---|
| `duss_event_handle_one` | `0x108ae8` | `0x108894` | 1512 B |
| `duss_event_send` | `0x10cba4` | `0x10c950` | 128 B |

`dji_sys` and `dji_glasses` both `NEEDED libduml_frwk.so` and import
`duss_event_send` via `R_AARCH64_JUMP_SLOT`/PLT on 1400 and 1600 (1600 call
sites: 109 in `dji_sys`, 1 in `dji_glasses`). Neither imports
`duss_event_handle_one`; it is called internally from two sites in
`libduml_frwk.so` (`0x10b5f0`, `0x113398` on 1600).

Signatures are two-pointer calls returning `int` in `w0`:

```c
int duss_event_send(void *client, void *msg);
int duss_event_handle_one(void *client, void *msg);
```

The first 16 bytes of both functions contain only non-PC-relative setup
instructions, so the copied-prologue trampoline is safe (instruction
boundaries at +16):

- `duss_event_handle_one`: 4× `stp` register saves; resume at `0x108af8`
  (1600) / `0x1088a4` (1400).
- `duss_event_send`: `sub sp`, `str x19`, `stp x29,x30`, `add x29`;
  resume at `0x10cbb4` (1600) / `0x10c960` (1400).

The mod is symbol/offset independent (no hardcoded G3 addresses), only
resolves `libduml_frwk.so` when its mapping is already present in
`/proc/self/maps`, and uses the library handle rather than `RTLD_DEFAULT` so
its own `duss_event_send` export does not shadow the real symbol.

## Build, test and capture

```sh
sh mods/mods/duss-probe/build.sh        # NDK r27c / Docker
sh mods/mods/duss-probe/test_host.sh
python3 mods/host/duss_capture.py --plan --model g3
python3 mods/host/duss_capture.py --run --yes --serial G3SDADB
python3 mods/host/duss_link_table.py --raw duss-0x510003.bin
```

`duss_capture.py` on G3 copies the staged loader + probe into an isolated
`/data/local/odji/duss-probe-run/` tree (own `state/` and enabled marker),
starts `dji_glasses -g -f` with `LD_PRELOAD` loader+probe and
`ODJI_DUSS_AUTOSTART=1`, pulls logs/bin and always restores
`dji.glasses_service=1` and removes the run tree. Stock `dji_sys` is never
touched.

**Test status:** parser/plan/run/restore host tests pass; G3 1400/1600
analysis is static + host-tested. On 2026-12-23 G3 live injection was
validated on build 38460 SD OS in an isolated root-`su` `dji_glasses` launch:
the loader loaded `duss-probe v0.1.0`, both `duss_event_handle_one`
(`0x713c9a6ae8` / `0x78dadb0ae8`) and `duss_event_send`
(`0x713c9aaba4` / `0x78dadb4ba4`) were hooked, and the probe counted **515
handled DUSS events in 25 s with `match=0`** — no `0x510003` link-state event
appeared while standalone without an O4/WMS link (so no payload dump was
produced). Stock `dji_glasses` was restored (`init.svc.dji_glasses=running`,
`u:r:dji_services:s0`) and the run tree/staging files were removed. Evidence:
`/home/lenny/.opendji-safe/g3-1600-live/duss-probe-20261223c/`.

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
