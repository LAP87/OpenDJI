# OpenDJI field client (WebUSB + in-page ADB)

A static web app that talks **adb directly to the goggles over USB** from a
browser — no adb binary, no app store, no root on the host device. Works in
Chrome on Android (phone + OTG cable) and desktop Chrome/Edge.

Deployed on the Orange Pi 5 as `opendji-web.service` (systemd, port 8443):

- LAN: `https://192.168.50.58:8443`
- Tailnet: `https://100.69.171.5:8443`

## Phone usage

1. Chrome → the URL above → accept the self-signed certificate warning.
2. **Connect goggles (OTG)** → Chrome asks for the USB device → pick the
   goggles (vendor `2ca3`).
3. If the goggles' screen asks to allow USB debugging — accept it.
4. Status/Actions/Terminal become live: daemon start/stop (ANT/route pick),
   tune (e.g. `B8 5866`), scan, keep-awake (arms
   `/data/sysmode/ac103_disable_shutdown` + otg_state hold), log tails,
   free-form shell.

## Build

```sh
bash build.sh   # npm i @yume-chan/* + esbuild bundle → dist/
```

Serve `dist/` over HTTPS (secure context is mandatory for WebUSB):
`python3 server.py` (self-signed cert generated on first run).

## Scope notes (v1)

- Full bringup (volatile hook arming + binary deploys) still runs from the
  PC/Pi via `sdr/odji_analog_start.sh`; the app controls an already-brought-up
  unit (daemon start/stop/tune/status) and can root-arm nothing — adb root on
  the goggles comes up by itself on an armed unit.
- `--target n3` is the default in the app's daemon start; switch manually in
  the terminal for G3-specific flags if needed (the PC script auto-detects).
- ADB sync (file push/pull from the browser) = v2; until then use the Pi/PC
  for binary pushes.
