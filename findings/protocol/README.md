# Protocols and USB

[All findings](../README.md) · [Controller USB notes](../../docs/guides/rc-and-motion-usb.md)

## DUML and DUSS

For Goggles 3, see the [USB observations](g3-mb-route-map.md#g3-usb-observations)
and [message route map](g3-mb-route-map.md).

| Document | Summary | Status |
|---|---|---|
| [`protocol/duml-and-duss.md`](duml-and-duss.md) | DUML v1 + iAP2/CAN demux, DUSS `logiid2packid`, service & `mb_route_table` map, `duss_event_shell` (`00/89`→`00/8a`), `setup_usb.sh`, AOA `0x53` | ✅ |
| [`protocol/duml-commands-reference.md`](duml-commands-reference.md) | 404 DUML commands extracted from DJI Fly 1.21.8 | ✅ |
| [`protocol/g2-headtracking.md`](g2-headtracking.md) | G2 (ZV900) head-tracking DUSS messages `0x15/0x02`, `0x15/0x08`, gimbal forwarding `0x04/0x0A`, enable flow, live M7 300 s disable window, PC bulk route `/bulk/pc` interface 4, decoded GFLY `0x4A4D`/`0x089C` 200/50 Hz IMU + unit quaternion logs, live root-ADB/TCP shim stream and 579 s `dji_glasses`-restart keepalive, external Issue #84 report and exhaustive condition sweep; `0x15/0x08`/handler validated live, native `0x15/0x02` capture pending | ✅ live GFLY decode + shim/keepalive proof; ⚠️ `0x15/0x02` pending |
| [`protocol/motion3-usb-duml.md`](motion3-usb-duml.md) | RC Motion 3 (`2ca3:1021`): plain DUML from module `0x06` (`rc3221`) without handshake or root; answered polls `06/f5` and `06/40`; physical controls not yet mapped | LIVE (2026-12-16, unlinked) |

## Field hosts

The [mobile host notes](otg-host-and-field-control.md#mobile-field-hosts) cover the portable setup.
The [field controller](../../tools/field/README.md) has its own usage guide.

| Document | Summary | Status |
|---|---|---|
| [`protocol/otg-host-and-field-control.md`](otg-host-and-field-control.md) | USB-C dual-role hosting (debugfs `mode`, Type-C/TCPM, VBUS regulator), stock `2ca3:0020` composition (RNDIS + mass storage + DUML), rooted `acm,adb`, radio die `2ca3:1020`, and the `tools/field` controller | ⚠️ host-side |
