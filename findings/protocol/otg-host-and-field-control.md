# USB OTG Hosting & Field Control (Orange Pi 5 → Goggles N3)

**Status: ⚠️ host-side verified; the goggles link was observed once and is being
re-established.**

This page records how a small Linux host (Orange Pi 5, RK3588) can own the goggles over
USB, what each USB composition exposes, and the field controller built on top
([`tools/field/odji_field.py`](../../tools/field/odji_field.py)).

Tested on: Orange Pi 5, Linux `6.1.115-vendor-rk35xx` (aarch64), DietPi; Goggles N3
(`e3t_zv300`, product string `Goggles_N3 -8HAXMBF00136JX`, serial `987654321ABCDEF`).
The N3 enumerated once as `2ca3:0020` and disconnected; the role/VBUS findings below are
from that host.

---

## 1. The two USB ports are different controllers

| Controller | Debugfs | Role now | What it is |
|---|---|---|---|
| `fc000000.usb` | `/sys/kernel/debug/usb/fc000000.usb/mode` | `device` (default) | USB-C OTG, dwc3; also the xHCI host `xhci-hcd.11` (`usb7`/`usb8`) when forced to host |
| `fcd00000.usb` | `/sys/kernel/debug/usb/fcd00000.usb/mode` | `host` | the USB-A ports (`usb1`/`usb2`), VBUS always on |

The USB-C port is a **dual-role** port. By default the Type-C stack
(`fusb302-6-0022` + `tcpm-6-0022`, `port0`) picks the role from the CC lines. When the
partner presents as a source, the Pi becomes a device and the goggles never enumerate.

Force host mode with:

```sh
echo host > /sys/kernel/debug/usb/fc000000.usb/mode
```

After that `port0` reports `data_role=host`, `power_role=source`, and
`/sys/class/extcon/extcon0/state` shows `USB_VBUS_EN=1`. The catch: the TCPM was bypassed,
so the `vbus5v0_typec` regulator (GPIO `gpiochip3` line 16) can stay `disabled` and the
source capability reports `CURRENT_MAX=0`. The port then has data-role host but may not
power the goggles.

**Reliable field setup:** use a USB-A port with a C-to-A cable. VBUS is always on there and
there is no role negotiation to lose. Use the USB-C port only when you can also confirm
`vbus5v0_typec` is enabled (or the goggles are self-powered).

## 2. What the goggles expose

### Stock composition (no root): `2ca3:0020`

Observed on the Pi as `usb 7-1`, high speed, product `Goggles_N3 -8HAXMBF00136JX`:

| Interface | Driver | What it gives |
|---|---|---|
| RNDIS | `rndis_host` | a network interface (`enx42037fa50b88`, MAC `42:03:7f:a5:0b:88`) — an IP link to the goggles |
| Mass storage | `usb-storage` | `sda`: the SD card (recordings, logs) |
| Vendor bulk | — | DUML: identity, composition switch, the root-enable scan |

This is the interesting one for a no-root field controller: the RNDIS link and the DUML
bulk endpoint exist before any exploit.

### Rooted composition: `acm,adb`

`tools/root/adb_enable.py` re-enumerates the goggles as `MI_00` ACM (`class 2/2/1`) and
`MI_02` ADB (`ff/42/01`, EP `0x02/0x83`). This is what the daemon and the mods use.

### The radio die is a third device

After the volatile bring-up the Sparrow2 die appears as `2ca3:1020` (USB 3.0, 5000 Mbps)
with `usb0bulk10` for I/Q. That is independent of the ADB composition and is what
`s2_sdr_daemon` talks to.

## 3. What we have not measured yet

- The goggles' IP address on the RNDIS link (DHCP server vs static), and whether anything
  listens there (SSH, HTTP, DUML-over-TCP).
- Whether the mass-storage interface can be mounted read-write while the goggles run.
- Whether the DUML bulk endpoint can start the daemon or switch composition without ADB.
- Whether VBUS can be enabled reliably through the TCPM (not the debugfs bypass) so the
  USB-C port can host.

Each is a short experiment once the N3 enumerates again; the field controller is the tool
to run them from.

## 4. The field controller

`tools/field/odji_field.py` is a stdlib-only Python controller for the host the goggles are
plugged into (Orange Pi, laptop, Termux). It detects the goggles, enables ADB if needed,
runs the existing bring-up, and drives the existing `analog.cmd` / `analog.status`
contract. Nothing runs on the goggles beyond what the repository already deploys.

| Command | Effect |
|---|---|
| `detect` | USB (`2ca3:*`) and adb state as JSON |
| `up [--skip-bringup] [--no-root]` | root if needed, bring up, start the daemon |
| `down` | stop the daemon and restore stock |
| `status [--json]` | `analog.status` as key/value or JSON |
| `cmd "<line>"` | append one command to `analog.cmd` |
| `mode <band> <ch>` | tune an analog channel from the built-in plan |
| `mods <args>` | forward to `mods/host/odji_ctl.py` |
| `serve --host 0.0.0.0 --port 8080` | phone control page + JSON API |
| `install-service` | systemd unit for `serve` |

The HTTP API is four calls: `GET /api/status`, `GET /api/detect`, `POST /api/cmd`
(`{"line": "..."}`) and `POST /api/mode` (`{"band": "A", "ch": 4}`). The page is a
single dark HTML file with channel pickers and buttons for ANALOG / DIGITAL / SCAN /
CAPTURE / GATE-SCAN / antenna cycling, polling status every 2 s.

Deployment is a 1.2 MB bundle (the `sdr/` scripts and binaries, `tools/root/adb_enable.py`,
`mods/host/`, the manifest and the field script):

```sh
rsync -a bundle/ root@<host>:/opt/odji-field/
ssh root@<host> python3 /opt/odji-field/tools/field/odji_field.py detect
ssh root@<host> python3 /opt/odji-field/tools/field/odji_field.py install-service
```

The controller was verified on the Orange Pi: `detect` and `serve` work without the
goggles; `up` stops at `ensure_adb` until the N3 enumerates.

See also the [mobile host notes](mobile-otg-aoa.md).
