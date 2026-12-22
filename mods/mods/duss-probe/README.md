# duss-probe

DUSS message-bus probe capturing the WMS `0x510003` link-state event.

## Mechanism

- Parses 20-byte DUSS headers (`msg_id`, `from_machine`, `from_host`, `attr`,
  `seq`, `len`) and payloads via `dp_parse()`.
- Uses `hookkit.h` to inline-hook `duss_event_handle_one` and `duss_event_send`
  in `libduml_frwk.so` with forwarding trampolines.
- Also exports `duss_event_send` for `LD_PRELOAD` PLT interposition when inline
  patching is denied (`EACCES`) in `dji_sys` / `dji_network` domains.
- Logs `0x510003` metadata and up to 48 payload bytes to
  `/data/local/tmp/odji/duss-probe.log`, writes the latest raw message to
  `/data/local/tmp/odji/duss-0x510003.bin`, and logs summary counts every 5 s.

## Build & preload notes

- Enable constructor autostart with `ODJI_DUSS_AUTOSTART=1`.
- Uses `stdio`, `pthread`, and `dlsym` (intended for diagnostic injection into
  the target process, such as `dji_sys`, rather than general UI preload).

## Scope & status

- **Read-only observation:** forwards intercepted calls unmodified.
- **Host/device status:** `HOST` — `mods/mods/duss-probe/test_host.sh` passes
  (`dp_parse` and `dp_is_link_state`). Live N3 verification is not recorded here.
