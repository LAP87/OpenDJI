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

## Device support (manifest: `devices = ["n3", "g3"]`, `default = false`)

| Device | Target process | Why |
|---|---|---|
| N3 fw 0900 | `dji_sys` (`preload.dji_sys.list`) | Legacy N3 target; not live-verified for capture. |
| G3 1400/1600 | `dji_glasses` (root-`su` UI session; manifest `target_g3 = "ui"`) | Both stock `dji_sys` and `dji_glasses` run in `u:r:dji_services:s0`, which cannot map-exec mods staged on `system_data_file` (`/data/local/odji`). The audited G3 injection path is the root-`su` UI session (live-verified for other mods 2026-12-23). This tool does not relaunch `dji_sys` on G3. |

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
analysis is static + host-tested. G3 live capture was not executed on
2026-12-23 because a concurrent live session occupied the G3 UI
(`init.svc.dji_glasses` stopped, manual `dji_glasses` under tinkerglass);
no G3 runtime capture claim is made.
