# Goggles 3 — USB composition, DUML-on-MI1, and the on-device DUSS tooling

First live hardware pass on the **Goggles 3 (ZV902)** unit (2026-12-11, evening).
Everything here was done with the unit in its stock composition over the PC USB
link, plus a rooted ADB shell that was already in place. No write command was
sent to any DJI device; the only state created is `/data/dji/duss_shell.conf`
on the goggles, written by the goggles' own `duss_shell config` subcommand.

## Live session state

- `adb shell id` → `uid=0(root) ... context=u:r:su:s0` — the perma-root from the
  earlier pass is still in place across the reboot that separated sessions.
- `getprop`: model `Android NATIVE on E3T zv902`, incremental `32055`.
- Host gotcha worth keeping: this desktop's `adb` on PATH inherits an AppImage
  `libstdc++` environment that crashes it (`GLIBCXX_3.4.32 not found`). Run
  every adb call through `env -i PATH=/usr/bin:/bin adb ...` — the daemon then
  starts fine and the device is listed as `987654321ABCDEF`.

## G3 stock USB composition (2ca3:0020)

`rc_usb_probe.py list` against this unit:

| IF | class | endpoints | role |
|---|---|---|---|
| 0 | 02/02/01 (CDC ctrl) | int 0x82 | control |
| 1 | 0a/00/00 (CDC data) | bulk OUT 0x01, IN 0x81 | **DUML pipe** (binds host-side as `/dev/ttyACM0`) |
| 2 | ff/42/01 | bulk OUT 0x02, IN 0x83 | **ADB** (Google ADB class; answers only while the adb server holds it) |

This differs from the N3, whose DUML lives on MI4 (bulk `0x04`/`0x85`). On the
G3, MI2 is not a vendor interface at all — it *is* ADB, which is why probing it
with DUML handshake frames (rc_usb_probe default pick) answers silence.
`rc_usb_probe.py` needs `--iface 1` for the G3, and its `pick_interface`
skips class `0a` when auto-picking, so the auto-pick can never find the G3
DUML pipe without the flag.

A 6 s passive listen on `/dev/ttyACM0` with the goggles idle produced zero
bytes — the pipe is quiet unless something is talking on the MB.

## MI1 speaks DUML v1, but with a different route map than the N3

Using the repo's `duml` package with `UsbTransport.find(iface=1,
ep_out=0x01, ep_in=0x81)` (scratchpad one-off `probe_g3_if1.py`):

- `get_version` (00/01, source 0x2a) to every N3 target in `KNOWN_TARGETS`
  (0xBC, 0x3C, 0x1C, 0x1F, 0x5C, 0x9C) returned a **valid DUML v1 frame with
  `status=255` and empty payload** for every target — the device parses our
  frames and answers, it just refuses them all.
- Reading: the codec and framing are the same as the N3's, but the G3's
  host-id/route map (or the source address 0x2a) is not. The N3 answer-behaviour
  note still holds — the device answers even when rejecting, which keeps the
  interface usable for enumeration.

Open question: find the G3 route map. It is not a file under `/vendor/etc` or
`/system/etc` (only GNSS `config.xml`, engpc channel/device confs, selinux…),
so it is most likely compiled into the DUML service binaries or lives on
another machine in the duss domain.

## duss_shell exists on the G3 — the MB debug console is on-device

`/system/bin/duss_shell v0.0.1-test` prints a help menu with:

```
config   config_id(hex) target_machine_id(hex) target_host_id(hex) my_service_name(string) my_role_name(string)
dump     [config_id] dump [params]
ping     [config_id] [target_machine=(hex)] host_id=(hex) length=(dec) count=(dec) interval=(dec)
log      [--debug|--v1|--format|--level] enable|disable|get|set...
stat     [--show|--reset] [send|recv|forward]
capture  [--add|--del|--set|--list] [module=(hex) mode=(1:send 2:recv 3:forward) msg_id|send_host|rec_host=(hex)]...
route_control  item_target=(hex) item_index=(hex) enable|disable
msg_send [config_id] [target_machine=(hex)] host_id=(hex) cmd_set=(hex) cmd_id=(hex) [s] [r] [data=(hex)] [count=(dec)]
trans_heartbeat / asym_ping / async_ping
```

`ping`/`capture`/`stat` are exactly the primitives needed to map the G3
host-id space and passively sniff MB traffic (e.g. while a controller pairs).

Also present in `/system/bin`: `duml_googletest` (its symbols name the whole
MB route-table machinery: `compare_route_table`, `compare_mb_route_item_attrib`,
`duss_mb_set_rml_test_signal`…), `sdr_shell`, `dji_sdrs_agent`, `dji_wlm`,
`wlm_mid_info_dump`, `wlm_share_info_dump`, and engineering configs under
`/vendor/etc/engpc/{chnl,dev}` (`pc.conf`, `cp.conf`, `ap.conf`, …).

### Why duss_shell init fails today

With no saved config it loads a default (`loadDefault: host_id = 0x1c01` —
note the 16-bit host form) and still fails. With a config saved
(`duss_shell config 0x0 0x0 0x1c duss_shell test`, persisted to
`/data/dji/duss_shell.conf`) every command gets further but dies at:

```
DUSS44 : Can't get mb_channel, the rmlsync channel attr is not enabled
init:291: duss_mb_create_route_table error: -1001
```

i.e. the shell's `my_service_name`/`my_role_name` pair must exist in the
compiled MB route table — arbitrary names (`duss_shell test`, `glass GLASS`,
`dji_arhome main`, `duss_event_shell shell`) all fail the same way. The
strings in `libduml_frwk.so` confirm the lookup shape:
`Can't find MB route table role %s/%s!`, `Parsing rt table error for domain:
%s role: %s!`. Next step is to read a real service/role pair out of a service
binary or its config source, then duss_shell's `capture`/`ping` become the
fastest way to enumerate the G3 MB.

## Where this leaves the controller plan

- The goggles' USB side is confirmed live-probeable with existing repo tooling
  (with `--iface 1`), and MI1 is a real DUML v1 endpoint — once the G3 host map
  is known, `rc_usb_probe listen` and the duml client apply unchanged.
- `duss_shell capture` (recv mode) on the goggles is the natural next capture
  point for RC/Motion traffic — it sits *inside* the MB, no LD_PRELOAD needed,
  but requires unlocking the route-table role check first.
- RC-N3/Motion 3 were neither USB-present nor visible in the goggles' BT/input
  state during this pass; their own entry points remain unprobed until a
  controller is put on the bench.
