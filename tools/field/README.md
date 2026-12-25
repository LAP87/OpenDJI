# `odji_field.py` — field controller

Run the volatile Sparrow2 stack and the analog daemon from the device the goggles are
plugged into, without a PC. Built for an Orange Pi 5 (or any Linux host / Termux) with
`adb` and `python3`; `pyusb` is needed for the first root-enable and the bring-up.

```sh
./odji_field.py detect                 # what is on USB / adb
./odji_field.py up                     # root if needed, bring up, start the daemon
./odji_field.py up --skip-bringup      # radio already live, just restart the daemon
./odji_field.py status --json
./odji_field.py cmd "set-mode analog band A ch 4 freq 5785"
./odji_field.py mode R 1               # built-in 5.8 GHz plan
./odji_field.py mods list
./odji_field.py serve --host 0.0.0.0 --port 8080
./odji_field.py down                   # stop daemon, restore stock
```

`serve` opens a phone-friendly page (channel picker, ANALOG/DIGITAL, scan, capture,
gate-scan, antenna cycle, live status) and a JSON API:

| Call | Body | Effect |
|---|---|---|
| `GET /api/status` | — | `analog.status` as JSON |
| `GET /api/detect` | — | USB + adb state |
| `POST /api/cmd` | `{"line": "..."}` | append to `analog.cmd` |
| `POST /api/mode` | `{"band": "A", "ch": 4}` | tune |

Environment: `ADB` (default `adb`), `ODJI_ROUTE`, `ODJI_ANT`, `ODJI_TARGET`.

## Read-only N3 USB/OTG census

`n3_usb_census.py` collects N3 USB role (`otg_state`), UDC, platform controllers,
driver registrations/bindings, USB devices, video4linux nodes, regulators and
markers without writing sysfs, loading modules or changing USB composition/role:

```sh
python3 tools/field/n3_usb_census.py --selftest
python3 tools/field/n3_usb_census.py --live --pretty --out /tmp/n3-usb.json
```

Offline tests: `python3 -m unittest discover -s tools/field/tests -p 'test_*.py' -v`.
See [N3 USB host/OTG baseline](../../findings/digital-video/n3-usb-host-otg-baseline.md)
and the [N3 USB-C OTG host bench](../../docs/guides/n3-usb-host-bench.md).

`usb_descriptor_parse.py` parses raw USB config/SuperSpeed endpoint companion
descriptors (used for the live N3 `2ca3:1020` fixture; `--hex-file` or `--file`).
See [N3 SDR baseline](../../findings/sdr/n3-sdr-baseline.md).

## Offline N3 telemetry and codec ioctl helpers

Both helpers are read-only/offline: they never touch device nodes, run ADB or
write eMMC/media.

`n3_telemetry.py` parses read-only `omc-v1` snapshots and the N3 M7
`dji_charger` `0x0d/0x1a` raw (`0x2b` B) and combined (`0x22`/`0x23` B)
battery payloads, preserving units, missing/invalid fields and validity flags:

```sh
python3 tools/field/n3_telemetry.py selftest
python3 tools/field/n3_telemetry.py parse-omc /tmp/omc-snapshot
python3 tools/field/n3_telemetry.py parse-raw-hex <0x2b-byte-hex>
python3 tools/field/n3_telemetry.py parse-combined-hex <0x22-or-0x23-byte-hex>
```

`n3_codec_log.py` decodes `sdr/codec_ioctl_logger.c` records and exact
`/dev/codec-h264e`/legacy ION payloads (shared layouts in
[`sdr/codec_abi.h`](../../sdr/codec_abi.h)):

```sh
python3 tools/field/n3_codec_log.py selftest
python3 tools/field/n3_codec_log.py decode /tmp/odji_ioctl.log --json
```

See [telemetry provenance](../../findings/sdr/radio-control-and-telemetry.md#static-battery-and-omc-v1-rail-mapping-2026-12-25-staticoffline)
and [N3 media/DVR storage](../../findings/firmware/n3-dvr-media-storage.md#static-codecion-abi-and-background-recorder-confirmation-2026-12-25).
Live capture and any preload/encoder run require explicit hardware approval.

## Install on the goggles' host

Copy the repository's `sdr/`, `tools/root/adb_enable.py`, `mods/host/`, `mods/manifest.toml`,
the `mods/mods/*/mod.json` manifests and this directory to `/opt/odji-field/`, then:

```sh
python3 /opt/odji-field/tools/field/odji_field.py detect
python3 /opt/odji-field/tools/field/odji_field.py install-service   # systemd, port 8080
```

The first `up` needs the goggles in the stock `2ca3:0020` composition so the DUML root
enable can run. Use a USB-A host port with a C-to-A cable; the USB-C OTG port is dual-role
and can lose VBUS (see [`findings/protocol/otg-host-and-field-control.md`](../../findings/protocol/otg-host-and-field-control.md)).
