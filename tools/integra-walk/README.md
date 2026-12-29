# Integra upgrade-walk tool (ZV901)

Unauthenticated firmware-update driving on the DJI Goggles Integra
(ZV901, fw 01.10/01.11) over the stock USB wire — no SD card.

**⚠ Before you run `walk`:** the tool writes files into the device's
`/blackbox/upgrade/` folder, drives the stock firmware-update service,
and a verification failure triggers an automated cleanup that deletes
files under `/data` — including `/data/enable_uvc`, which removes root
ADB at next boot on rooted units. There are no firmware/partition
flashes: nothing touches flash, `/system`, or OTP/eFuse, and nothing
is flashed when all module versions already match.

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
  Plain libusb1 (WinUSB/libusbK) fails with errno 13 on this stack; the
  tool selects the libusb0 backend and needs a libusb-win32
  (`libusb0.sys`) binding on interface 4.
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
    python integra_walk.py walk        # the full ceremony (asks for
                                       # confirmation unless --yes)

Before sending anything, `walk` prints the cfg's target firmware
version (parsed from the signed container itself), compares the cfg's
MD5 against the device's own stock cfg when ADB is available, and asks
for confirmation (`--yes` skips).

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
  removes root ADB at next boot on rooted units. After a failed run on
  a rooted unit: `adb shell touch /data/enable_uvc`.
- `0x83` payload `04` is an *action* (starts a session), not a status
  query. A refused session self-heals after a goggle reboot.

## Safety

Research use on your own device only. No firmware/partition flashing:
no flash writes, no `/system` writes, no eFuse/OTP access. The tool
does write files under `/blackbox/upgrade/` and drives the stock
upgrade service; a verification failure triggers the `/data` janitor
(see the warning at the top). JSONL captures in `logs/` record frame
metadata (src/dst/set/cid/ack and the first 48 payload bytes) that can
be device-specific — review and sanitize before sharing.

## License

MIT
