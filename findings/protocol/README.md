# Protocol & Firmware — Protocol

Category index for findings under `findings/protocol/`. Status badges follow [`findings/README.md`](../README.md).

| Document | Summary | Status |
|---|---|---|
| [`protocol/duml-and-duss.md`](duml-and-duss.md) | DUML v1 + iAP2/CAN demux, DUSS `logiid2packid`, service & `mb_route_table` map, `duss_event_shell` (`00/89`→`00/8a`), `setup_usb.sh`, AOA `0x53` | ✅ |
| [`protocol/duml-commands-reference.md`](duml-commands-reference.md) | 404 DUML commands extracted from DJI Fly 1.21.8 | ✅ |
| [`protocol/otg-host-and-field-control.md`](otg-host-and-field-control.md) | USB-C dual-role hosting (debugfs `mode`, Type-C/TCPM, VBUS regulator), stock `2ca3:0020` composition (RNDIS + mass storage + DUML), rooted `acm,adb`, radio die `2ca3:1020`, and the `tools/field` controller | ⚠️ host-side |
