# Superseded findings

[Research index](../findings/README.md)

Use the successor for the corrected result. The archived report preserves
the earlier observations and their original scope.

| Original observation | Archived evidence | Successor | Superseded on |
|---|---|---|---|
| 2026-12-11 | [TEST20 first attempt](sdr/test20-first-attempt-2026-12-11.md) | [Corrected TEST20](../findings/sdr/dump-engine-decimation.md#corrected-test20) | 2026-12-12 |

Source at `ca5b28d0c87f5766e056f2ae87c87f619e4b3797` — `findings/sdr/analog-intake-chroma-snr.md`, §17.

## Original receiver scope

> Superseded by [Goggles 2 analog video bench](../docs/g2-analog.md) (2026-12-13).

The change concerns which internal receiver each model uses. The [receiver
design history](../findings/sdr/rejected-external-routes.md) records the
original decision about external hardware.

From `SECURITY.md`, §1, item 6 at `ecf57eb`:

> 6. **External analog routes rejected.** All analog SDR reception runs internally on the goggles' own Sparrow2 die + E3T SoC (see [`findings/sdr/rejected-external-routes.md`](../findings/sdr/rejected-external-routes.md)).
