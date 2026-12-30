# nano-sim enclosure

[`nano-sim.3mf`](nano-sim.3mf) is the printable enclosure model for the XIAO nRF52840
FPV3 RC simulator. It was added to the repository on 2026-12-30 from the simulator
author's model library. The geometry, previews and print settings are unchanged; the
machine-specific `printer_select_mac` value in the two embedded config files was zeroed
before publication.

![Plate preview of the nano-sim enclosure](nano-sim-plate.png)

## Model contents

The project has one print plate with two parts:

| name | footprint as placed | height as placed |
|---|---|---|
| `nano45` | ≈ 30 × 40 mm | 3.0 mm (source mesh 4.0 mm, scaled 0.75 in Z when placed) |
| `nano42` | ≈ 30 × 40 mm | 7.96 mm |

The object names are `nano45` and `nano42`; the 3MF metadata does not label a base or lid
role. The source metadata refers to `nano45.3mf` and `nano42.3mf`, generated in
Creality_Print `V7.3.4.6465` on 2026-12-29.

## Embedded print profile

These are the slicer settings stored in the 3MF (not a guarantee for another printer):

| setting | value |
|---|---|
| printer | Creality K2 Pro |
| nozzle | 0.4 mm |
| layer height | 0.14 mm |
| wall loops | 3 |
| sparse infill | 100% |
| build plate | Textured PEI Plate |
| print sequence | by object |

Load the project in Creality Print (or a compatible slicer) and check the profile, plate
and supports for your own machine before printing. No printed-fit measurements are
recorded in this repository.

## File checksums

- `nano-sim.3mf` as published: 34,485 bytes, SHA-256
  `2d49897abaf63e67988669703c5eb53986760548255d3be0ca4cfc7ac3bfcdb8`
  (original source before zeroing the printer-selection MAC: 34,343 bytes, SHA-256
  `b0f2ab926d84ca8b4a41c9dd51bf3eb5027b7bdbda0a2b611b57839d0fb37c5c`; the model,
  previews and print settings are byte-identical)
- `nano-sim-plate.png` and `nano-sim-top.png` are the 300 × 300 preview images extracted
  from the 3MF's `Metadata/plate_1.png` and `Metadata/top_1.png`.

See the [simulator README](../README.md) for the firmware and the
[findings note](../../../findings/rc-gfsk-fpv3-sim.md) for the protocol details.
