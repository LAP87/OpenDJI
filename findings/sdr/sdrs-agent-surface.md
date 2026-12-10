# `dji_sdrs_agent` Surface — Boot Control, Relay, GPIO Map & "Pigeon"

**Status: ⚠️ static analysis of the live G3 `fw 1400` binary (`/system/bin/dji_sdrs_agent`,
419,240 B, aarch64, stripped, Android 28) + `/system/etc/dji.json`; GPIO levels not yet
exercised.** What the stock agent controls, and the open pins for the TX and module
work. Pulled read-only 2026-12-10; binary kept out of the repo (vendor artifact).

---

## 1. The power/reset GPIO map (from `dji.json`, `sdrs_agent_service/configuration`)

| Pin | Group/Port/Index | Role (string evidence in `sa_bootctrl.c`) |
|---|---|---|
| `reset_pin` | G0/P0/I0 | Sparrow2 die reset — "hold P1/S1 reset pin" / "release P1/S1 reset pin"; pulsing this is our existing BootROM dance |
| `sys_power_pin` | G3/P0/I0 (`power_level: high`) | modem/system power rail — "request power off/reset/on modem" |
| `fem_power_pin` | G3/P0/I3 (`power_level: high`) | **FEM/front-end power** — `sa_rf_power_pin_ctrl`, "rf_power_ctrl pin set low/high" |
| USB hub reset | (pin in code, not in json excerpt) | "hold/release usb hub reset pin" — the SoC talks to the radios **through a reset-controlled USB hub** |

`sa_reset_pin_init` loads this configuration ("Load reset-pin configuration failed!").
`power_need_init: 0`. This is the concrete map POC 2.2 asked for; bench confirmation
(pull the FEM pin low/high and measure) is the remaining half.

## 2. Boot control (`bootctrl`)

`configuration/bootctrl/usb`: `{dev_path: /sys/bus/usb/devices, bus: 1, btrom_pid: "0040",
btloader_pid: "d00d"}` — the agent itself performs the full volatile bring-up dance
(strings: `brload %s fail`, `brload bootarea image success`, `fastboot %s fail/success`,
`start flashing device, stop device monitor`, `reopen device monitor`). It watches USB
uevents (`sa_uevent` + `duss_event_regist_uevent_cb`; parsed fields include `firmware`,
`partition_name`, `mod_alias`, `accessory`, `dev_state`) and completes with the marker
file **`/dev/.pigeon_bringup_done`**. Not present on a healthy booted unit — it is a
transient bring-up marker.

## 3. The "Pigeon" surface (second module behind the relay)

`sa_relay` (source dir `sa_relay/src/sa_relay_core.c` in DJI's tree):

- **P1 = Pigeon 1, S1 = Sparrow 1** — the reset string "hold P1/S1 reset pin" names two
  modules. The Goggles 3 radio board carries at least two radio modules behind one USB
  hub, and the agent can power/shutdown/reset them independently
  (`sa_relay_shutdown_pigeon`, `sa_relay_reset_pigeon`, "request power off/reset/on
  modem", "request hold/release modem").
- **Pigeon attaches over USB CDC**: the agent scans `/sys/class/tty/ttyACM%d`, reads
  `device/modalias`, parses `vid/pid/m_int_id` (`%*[^:]:v%4xp%4xd`), and opens
  `/dev/ttyACM%d` (`sdrs_ttyacm_channel_parse/active`, `find_ttyacm_name`).
- `sa_relay` functions: `get_profile`, `set_profile`, `route_switch to %d`,
  `try_open` (active stream channel / change relay only), plus `sa_relay_libwlm_init`
  — the relay ties into WLM (Wi-Fi Link Manager, DUML `0xee`). Profile + route switching
  suggests Pigeon is a second transport (Wi-Fi/companion-link class) the agent can
  switch the stream onto.
- Heartbeat: `device_heartbeat_ack/handle`, property `dji.p1.heartbeat_disable`,
  `heartbeat/N_reset_max: 100`.
- **Live check on our G3:** no `ttyACM*`, no `/dev/.pigeon_bringup_done` — Pigeon is
  powered down / not populated in the current mode (or absent on this board revision;
  the agent binary ships the surface regardless).

**Consequence for the 1403/2.4 GHz question** (`radio-control-and-telemetry.md` §5 left
"exact SPI master unverified"): the agent's own control path for the second module is
**USB CDC-ACM, not SPI** — the ttyACM channel code is the 2.4 GHz control link's host
side on this generation, and the ELRS report's "CDC-ACM check" experiment is answered
for the agent's own traffic: the kernel carries the CDC class driver and the agent
already consumes it.

## 4. Route tables

The agent maintains internal route tables (`Route table %d: dev name %s, status = %d`,
Enable/Disable per entry, `/dev/%s`) — the mapping of its 11 USB interfaces into
channels (`/bulk/s2`, `s2_da`, `s2_remotefile`, `usb0bulk10`, ...). Useful for
understanding which interfaces are safe to co-claim and what the agent re-opens when
`dji.sdrs_agent_service` returns to 1.

## 5. Open items

1. Exercise the FEM power pin (G3/P0/I3) on the bench and measure the RX/TX front-end
   effect (POC 2.2's live half; pairs with the TXDFE carrier POC 2.1).
2. Determine Pigeon's vid/pid (the modalias parser is in the binary; a USB bus sniff
   during a mode that powers it — or a relay `try_open` — would reveal it).
3. Check whether any G3 board revision / region variant actually populates Pigeon
   (the `.pigeon_bringup_done` marker's absence on ours is consistent with both).
4. The `sa_relay` route-switch table: enumerate profiles (get_profile reply layout)
   to see which transports the agent believes exist.

## 6. Related

- [tx-path.md](tx-path.md) §2 — the FEM/PA row now has its pin.
- [poc-backlog.md](poc-backlog.md) §2.1–2.4 — the TX experiment queue this feeds.
- [sparrow2-architecture.md](sparrow2-architecture.md) §1 — the die-side USB map
  (this doc is the host-side agent view of the same hardware).
