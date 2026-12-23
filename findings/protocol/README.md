# Protocols and USB

[All findings](../README.md) · [Controller USB notes](../../docs/guides/rc-and-motion-usb.md)

## DUML and DUSS

For Goggles 3, see the [USB observations](g3-mb-route-map.md#g3-usb-observations)
and [message route map](g3-mb-route-map.md).

| Document | Summary | Status |
|---|---|---|
| [`protocol/duml-and-duss.md`](duml-and-duss.md) | DUML v1 + iAP2/CAN demux, DUSS `logiid2packid`, service & `mb_route_table` map, `duss_event_shell` (`00/89`→`00/8a`), `setup_usb.sh`, AOA `0x53` | ✅ |
| [`protocol/duml-commands-reference.md`](duml-commands-reference.md) | 404 DUML commands extracted from DJI Fly 1.21.8 | ✅ |
| [`protocol/g2-headtracking.md`](g2-headtracking.md) | G2 (ZV900) head-tracking DUSS messages `0x15/0x02`, `0x15/0x08`, gimbal forwarding `0x04/0x0A`, enable flow, live M7 300 s disable window, PC bulk route `/bulk/pc` interface 4, decoded GFLY `0x4A4D`/`0x089C` 200/50 Hz IMU + unit quaternion logs, live root-ADB/TCP shim stream and 579 s `dji_glasses`-restart keepalive, external Issue #84 report and exhaustive condition sweep; `0x15/0x08`/handler validated live, static closure marks `0x15/0x02` as FC/UAV-gated aircraft-gimbal-only (not a VR pose stream), rootless survey finds stock MI04 `0x00/0x2A` file server blocked by plaintext allowlist + production LOGH encryption and snapshot-only | ✅ live GFLY decode + shim/keepalive proof (real 300 s timer crossing, optional tick pacing, physical axis/sign calibration); ✅ `0x15/0x02` closed/scoped for VR; ⚠️ rootless pose unsolved |

## Field hosts

The [mobile host notes](otg-host-and-field-control.md#mobile-field-hosts) cover the portable setup.
The [field controller](../../tools/field/README.md) has its own usage guide.

| Document | Summary | Status |
|---|---|---|
| [`protocol/otg-host-and-field-control.md`](otg-host-and-field-control.md) | USB-C dual-role hosting (debugfs `mode`, Type-C/TCPM, VBUS regulator), stock `2ca3:0020` composition (RNDIS + mass storage + DUML), rooted `acm,adb`, radio die `2ca3:1020`, and the `tools/field` controller | ⚠️ host-side |
