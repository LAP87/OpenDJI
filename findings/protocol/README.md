# Protocols and USB

[All findings](../README.md) · [Controller USB notes](../../docs/guides/rc-and-motion-usb.md)

## DUML and DUSS

For Goggles 3, see the [USB observations](g3-mb-route-map.md#g3-usb-observations)
and [message route map](g3-mb-route-map.md).

| Document | Summary | Status |
|---|---|---|
| [`protocol/motion3-link-fsm.md`](motion3-link-fsm.md) | Motion 3 (RC221) link peculiarities vs Neo 2/RC3: `rc221`→type 5, stick mode 6 vs 3, GFSK peer-record notation trap, ~198 Hz cadence, freq mode 14, signal-percent fields; offline log/frame validator + explicit FSM with observed/inferred/unknown labels | ⚠️ STATIC + REPLAY (offline tool, 40 tests; hardware gates listed) |
| [`protocol/duml-and-duss.md`](duml-and-duss.md) | DUML v1 + iAP2/CAN demux, DUSS `logiid2packid`, service & `mb_route_table` map, `duss_event_shell` (`00/89`→`00/8a`), `setup_usb.sh`, AOA `0x53` | ✅ |
| [`protocol/duml-commands-reference.md`](duml-commands-reference.md) | 404 DUML commands extracted from DJI Fly 1.21.8 | ✅ |
| [`protocol/zv901-integra-upgrade-walk.md`](zv901-integra-upgrade-walk.md) | Integra (ZV901) unauthenticated FileTrans + upgrade-service verbs driving the complete stock update ceremony over USB; `signimgs/` mv-wipe behavior, IM*H/RSA-3072 signature boundary, verify-fail janitor | ✅ live fw 01.11 |
| [`protocol/n3-assistant-update-flow.md`](n3-assistant-update-flow.md) | N3 (ZV300) update by DJI Assistant 2 over USB: verb sequence, file sizes and MD5 for `0900` and `1500`, 980 B chunks, gap recovery, `0x42` progress | ✅ live, one unit |
| [`controllers/rcn3-usb-evidence-matrix.md`](../controllers/rcn3-usb-evidence-matrix.md) | RC-N3 / RC151 USB-DUML offline validator: verified identities/states vs unknown input polling, fixture coverage, write risks | ⚠️ offline fixtures + LIVE probe cross-references |
| [`firmware/zv901-firmware-matrix.md`](../firmware/zv901-firmware-matrix.md) | Integra (ZV901) live-unit identity, module containers, Pigeon chunk maps, TBIE key status, ZV900 deltas | ⚠ live unit + cache headers; download catalog pending |
| [`protocol/neo2-rc3-spoof.md`](neo2-rc3-spoof.md) | Motion 3/RC3 identity, DUSS stick/parameter frames, GFSK peer/pairing, Neo 2 Manual-mode path and goggles-side spoof gates | mixed: live baseline + static RE + open relay |
| [`protocol/controller-gfsk-public-refs.md`](controller-gfsk-public-refs.md) | Public survey: Motion 3/RC-N3/RC 2 USB and DUML stick commands, Motion 3 FCC GFSK facts, product codes, OTA/`IM*H` references and notation traps | research note (public sources + internal cross-check) |
| [`protocol/n3-gfsk-motion3-re.md`](n3-gfsk-motion3-re.md) | Static RE of N3 `dji_gfsk_agent`/`dji_wlm`: SPI/WL/RM/v1 framing, `gfsk_stick_fwd` modes 3/4/6, `0x0102`/`0x0605`, pairing/peer cache, config/frequency modes, loader flow | static RE (N3 build 38448) |
| [`protocol/rcn3-radio-spoof-feasibility.md`](rcn3-radio-spoof-feasibility.md) | Offline gap model and feasibility review for RC-N3 as FPV RC3/Motion 3 over radio: identities, DUSS, mode 3/4/6, pairing/auth unknowns, safety gates and DO NOT ATTEMPT recommendation | STATIC/offline model + adversarial review; no radio claim |
| [`protocol/rcn3-idle-beep.md`](rcn3-idle-beep.md) | RC-N3 inactivity beep/mute analysis: manual buzzer facts, 5/6 min family analogy as HYPOTHESIS, safe read-only measurement plan, Tier A vs forbidden writes and owner gates | offline analysis/read-only plan; live measurements pending |

## Field hosts

The [mobile host notes](otg-host-and-field-control.md#mobile-field-hosts) cover the portable setup.
The [field controller](../../tools/field/README.md) has its own usage guide.

| Document | Summary | Status |
|---|---|---|
| [`protocol/otg-host-and-field-control.md`](otg-host-and-field-control.md) | USB-C dual-role hosting (debugfs `mode`, Type-C/TCPM, VBUS regulator), stock `2ca3:0020` composition (RNDIS + mass storage + DUML), rooted `acm,adb`, radio die `2ca3:1020`, and the `tools/field` controller; N3 goggles-side host role/control corrected in [N3 USB host/OTG baseline](../digital-video/n3-usb-host-otg-baseline.md) | ⚠️ host-side + ✅ live N3 host baseline |

## USB HID controllers

| Document | Summary | Status |
|---|---|---|
| [`protocol/neo2-bumblebee-hid-host-validation.md`](neo2-bumblebee-hid-host-validation.md) | Host-side HID report descriptor parser (signed semantics, Push/Pop, padding), strict input report decoder, Bumblebee profile check and evdev stream validator with independent synthetic descriptors/event streams (axes 0..2048 center 1024, SB 3-position mode, SF arm state only, aux/dial decoupling, malformed reports, disconnect/reconnect, inactivity diagnostics that never fail safe); HID/hardware evidence matrix — no raw Bumblebee descriptor capture is tracked, N3 capture remains a hardware gate | ⚠️ host-side **REPLAY** + **EXTERNAL** (untracked Alioth note) |
