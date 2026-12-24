# Integra upgrade-walk tool (ZV901)

Unauthenticated firmware-update driving on the DJI Goggles Integra
(ZV901, fw 01.10/01.11) over the stock USB wire — no SD card, no
flashing, no device modification.

## What it does

The goggles expose an unauthenticated file-transfer channel on USB
interface 4 (DUML). Anything written through it lands in the device's
upgrade folder. A built-in firmware-update service reacts to simple
wire commands ("start an update", "here comes a package", "check and
apply"). Combined, a plain USB cable is enough to make the goggles run
their complete, genuine firmware-update ceremony on a config file that
was placed there over the wire.

Full method write-up: [`findings/protocol/zv901-integra-upgrade-walk.md`](../../findings/protocol/zv901-integra-upgrade-walk.md).

## Requirements

- Windows (tested on 11) + Python 3 + `pyusb`
- Goggles charged, powered on, connected by USB
- **Driver:** bind interface 4 (`USB\VID_2CA3&PID_0020&MI_04`, or
  `PID_0021` in uvc/adb compositions) to **libusb-win32** with Zadig.
  Plain libusb1 fails with errno 13 on this stack; the tool uses the
  libusb0 backend (bundled logic).
- **Signed config (not bundled):** the tool needs a `zv901.cfg.sig`
  IM*H container matching your firmware build. It is not contained in
  DJI's downloadable firmware packages in extractable form (the goggle
  module is encrypted there), so obtain it from the device itself:
  `adb pull /blackbox/upgrade/part_b/zv901.cfg.sig` on a unit with
  root ADB, or reconstruct it from a USB capture of the device's own
  over-the-air update (the goggles push it over this same interface).
  With root ADB the tool pulls the device's own copy automatically.

## Usage

    python integra_walk.py preflight   # passive sanity check, no traffic
    python integra_walk.py walk        # the full ceremony

Success is visible on-device in `/blackbox/system/upgrade.log`:
`dji_fw_verify ... success` → `succeed to unsign cfg file` →
`UPGRADE SUCCESS!`. Nothing is flashed when all module versions match;
the device returns to idle by itself.

## Notes that matter

- **mv-wipe trap:** after the finish command the service unpacks the
  archive into `signimgs/` and then wipes it, keeping only `.sig`
  files from the folder root — so the config must be pushed flat, not
  only packed.
- **Signature boundary:** the config container is fully authenticated
  (IM*H v2, RSA-3072). A forged config cannot pass; the stock config is
  what makes the run work. Forging remains closed.
- **Failure janitor:** a failed verification triggers a cleanup that
  deletes files under `/data` — including `/data/enable_uvc`, which
  re-enables ADB at next boot. After a failed run on a rooted unit:
  `adb shell touch /data/enable_uvc`.
- `0x83` payload `04` is an *action* (starts a session), not a status
  query. A refused session self-heals after a goggle reboot.

## Safety

Read-only with respect to firmware: no flash writes, no `/system`
writes, no eFuse/OTP access. Intended for use on your own device.

## License

MIT
