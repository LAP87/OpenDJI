# O3 and O4 Air Unit compatibility

[Build matrices](README.md) · [O4 research](../o4/README.md) · [Digital video](../digital-video/README.md)

## Manufacturer support

| Goggles | Radio | O3 Air Unit | O4 Air Unit / Pro |
|---|---|---|---|
| G2 · ZV900 | Pigeon | Listed | Listed |
| G3 · ZV902 | Sparrow2 | Listed | Listed |
| N3 · ZV300 | Sparrow2 | Absent from DJI's list | Listed |

Sources checked 17 December 2026 against DJI's [O3 product specifications](https://www.dji.com/o3-air-unit)
and [O4 support table](https://www.dji.com/support/product/o4-air-unit).
The table concerns the named FPV Air Units. Aircraft carrying similar transmission
branding have their own pairing requirements. These are manufacturer listings,
with no new pairing tests by OpenDJI.

## Firmware evidence

DJI's [Goggles 3 release notes, page 3](https://dl.djicdn.com/downloads/DJI_Goggles_3/20241018/DJI_Goggles_3_Release_Notes_EN.pdf#page=3)
date G3 O3 support to **01.00.0300 on 25 July 2024**. The earlier
[compatibility survey](https://github.com/LAP87/OpenDJI/blob/7c8c744/findings/firmware/o3-compat-on-goggles.md)
inferred 01.00.0200 from cached release metadata. Prefer the dated DJI release note.

The survey found no O3 announcement in the ten N3 releases it examined.
A shared [Sparrow2 architecture](../sdr/sparrow2-architecture.md) cannot establish
that two builds support the same discovery, pairing, video or control modes.
The precise limitation on N3 remains unresolved. Neither an N3 hardware
incompatibility nor a software-only solution has been demonstrated.

Local **STATIC** plaintext comparison (2026-12-25) adds the firmware side:

- G3 `01.00.0300` is the first local G3 plaintext build whose `system/etc/dji.json`
  `multi_type_compatibility.multi_type_list` includes `wm1695` (O3 Air Unit) and
  whose `vendor/modem_firmware/sparrow2/` includes a `wm1695/` variant; `0100` and
  `0200` lack it. G3 `1400`/`1600` keep it in the 9-entry table.
- N3 `0900`, `1000`, `1100` and `1300` all carry the 6-entry Sparrow2 list
  (`wa020`, `wa520`, `wa521`, `wa530`, `za530_lite`, `za530_pro`) with no `wm1695`
  entry or variant folder, and no `O3AU`/`ocusync` string in the inspected
  `system`+`vendor` trees.
- G2 all 15 builds list `wm162` (Mini 3 Pro) from `01.06` onward but never list
  `wm1695`; G3 `1400`/`1600` list `wm1695` but not `wm162` (Mini 3 Pro) or
  `wa150` (Mini 5 Pro). This is a static binding-table/variant difference, not a
  pairing-stage proof.
- The local `opendji-archive/reference/repos/dji-goggles-o3-compat` cached
  Assistant metadata labels `01.00.0200` as O3 support and `01.00.0300` as Neo;
  the local plaintext table and the dated release-note version above point to
  `0300`. The discrepancy is tracked in the
  [cross-device static audit](cross-device-static-audit.md#4-o3-compatibility).
  That reference archive also reports no aircraft-name whitelist strings in G3
  userland and no demonstrated N3–O3 connection; it is **EXTERNAL** evidence.

For a new observation, record the exact headset and Air Unit builds, product
selection, pairing outcome, sustained live image and recording result separately.
Compare against the [N3 firmware matrix](zv300-firmware-matrix.md).

The G3 non-binding aircraft scope (Mini 3 Pro O3, Mini 5 Pro O4+, Lito) and
the O4+/Avata 360 radio-firmware comparison are tracked in
[`../o4/scope-additions.md`](../o4/scope-additions.md).
