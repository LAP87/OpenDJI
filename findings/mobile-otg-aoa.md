# Mobile OTG / AOA — phone as the OpenDJI host (OP5 first pass, 2026-12-09)

Question: what can a phone do for OpenDJI "on the go"? Answer per tier, with
what is already proven vs what needs the OP5 in hand.

## 0. Framing: AOA is the wrong protocol (phone = host)

AOA (Android Open Accessory) is for the case where the *phone is the USB
device* and an external accessory talks to it. Here the phone is the **USB
host** (OTG) and the goggles are the device — so plain USB host semantics
apply: the phone sees the goggles' gadget composition and, like the PC,
either uses **adb** (client → goggles' adbd) or opens vendor interfaces
directly with Android's `UsbManager` (no root needed on the phone for that).
AOA only becomes relevant if we ever want the goggles to control the phone —
not a use case.

## 1. Composition facts (from firmware, host-verified)

- Stock composition restores to `2ca3:1020` (DIGITAL); our bringup deploys
  the same class. ADB+ACM persists across replug on G3 (fw 1400); only a
  real power-off re-needs `adb_enable.py` (07/60..65) on N3-armed dirs.
- `/dev/ttyGS0` (the ACM function) is a **duss ROUTE channel**:
  `sys_route_control_ttygs0_channel` (dji_sys, N3 decomp 47100) toggles it
  via `duss_event_control_rt_byname(..., "/dev/ttyGS0", on)`; the USB bulk
  slave path sits next to it (`sys_route_control_bulk_slave_channel`). This
  is the transport DJI Assistant 2 speaks — and the same duss
  event/ps layer we mapped for `gui_user_status`.
- There is **no getty/duss_shell on ttyGS0** in dji_sys (0 hits) — the ACM
  is a binary ROUTE mux, not a console. A raw serial terminal will see
  framing bytes, not a shell prompt.

## 2. Tier 1 — Termux + adb (no phone root): everything, today

The OpenDJI runtime already runs **on the goggles**; the host only needs
adb + bash. Termux (`pkg install android-tools git bash python3`) plus a
WiFi `git clone` gives the full workflow:

- `tools/odji-mobile.sh` (this branch) wraps: preflight, full bringup
  (`start`), daemon-only (`resume`), status, keep-awake deploy, log tail,
  stop/stock-restore.
- Mod booting = what `odji_analog_start.sh` already does (push mods +
  basename preload list + restart the UI service) — from the phone that is
  just another `adb` invocation, no phone root involved.
- Root acquisition: the perma-root arming (`sys_perf` hooks) is driven via
  adb shell commands, so a phone can re-arm on a fresh unit; on an already
  armed unit adb-root comes up by itself.
- adb auth: goggles' adbd may pop its RSA prompt **on the goggles' screen**
  (accept with the goggles' buttons) — or none if `ro.adb.secure=0`.
  Test on the OP5 first connect.
- OP5 = aarch64 + USB 3.1 gen1: if we ever need host-side SDR tooling on
  the phone (iq_inspect, capture pulls), Termux clang/python cover it.

## 3. Tier 2 — wireless: adb over the goggles' WiFi

`dji_network` runs on the goggles. With root: `setprop
service.adb.tcp.port 5555 && stop adbd && start adbd` (or the
`persist.adb.tcp.port` equivalent) → phone joins the goggles' hotspot (or
both on one hotspot) → `adb connect <ip>:5555`. Cable-less control in the
field. Untested — needs one session with the goggles on this host or the
phone. Watch out: WiFi scan paths and the SDR RX share the 5 GHz band;
streaming video while on the hotspot may see noise (the same WiFi-bleed
trap documented in rxdfe-and-iq-streaming.md).

## 4. Tier 3 — true accessory client (deep-dive, no adb)

An APK with `UsbManager` can claim the goggles' bulk/ACM interfaces with
zero phone root. To *do* something useful it must speak the **duss ROUTE**
framing (the same layer that carries duss_event/ps — `gui_user_status`
rides it). Open items before an APK makes sense:

1. ROUTE message framing (header, channel ids, checksum) — from
   `sys_route_control_*` + the duss transport lib (needs lib pull +
   decomp; the G3 lib64 pull is only partial).
2. Which channels are usable externally (Assistant 2 talks to some —
   the analog SDR channel we use is ours, on-device only).
3. Whether the duss layer would authenticate (DJI Assistant pairs/keys?).

Verdict: real but heavy. ADB-from-Termux (Tier 1) already delivers 95% of
the field workflow; Tier 3 is only worth it if adb is unavailable.

## 5. Power notes (OP5 as host)

- The goggles run from their own battery; USB is data + slow charge at
  best. OTG supplies 5 V ≈ 1.5 A (no QC in OTG mode): enough for data,
  marginal as a charger while the display+RF run.
- Expect the OP5's own battery to drain as the host. Sessions = hours, not
  all-day, without a power bank (bank on the phone's USB-C = keeps OTG
  alive).
- With `keep_awake.sh` armed (marker + otg_state hold) the link survives
  idle; the inactivity beep may still sound, but no suspend and no auto
  power-off.

## 6. OP5 checklist (run on the phone, paste back)

```
pkg update; pkg install android-tools git bash python3
adb devices          # accept any USB/rsa prompt on goggles screen
adb shell getprop ro.product.device   # expect e3t_zv902 (G3) / e3t_zv300 (N3)
adb root && adb shell id              # uid=0?
tools/odji-mobile.sh init
tools/odji-mobile.sh start            # full bringup + B8/ant3 defaults
tools/odji-mobile.sh keepawake
```

Open risks: Termux adb vs the goggles' ffs.adb function (adbd restarts via
`adb root` = seen working from the PC, should be identical); OTG power
brownout during bringup (if the unit reboots mid-bringup, power the phone
from a bank and retry).
