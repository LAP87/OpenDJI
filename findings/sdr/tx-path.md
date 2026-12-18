# Transmit Path (TXDFE, pwr.bin, FEM)

**Status: 📄 register interface mapped statically; ⚠️ not exercised live.**
What the transmit side of Sparrow2 consists of, what the repository does with it, and
which links in the chain are still unverified.

The experiment queue lives in [`poc-backlog.md`](poc-backlog.md) §2.

---

## 1. Write access

The AP hook's MMIO write commands (`CMD_W32` and `CMD_W32_BATCH` in
[`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c)) write the mapped address space directly,
including `TXDFE` (`0x52080000..0x5209ffff`) and the CP/TX core release registers
(`0x50013150..0x5001315f`). There is no address filter and no separate build variant.

Releasing the TX core while the CP is running can corrupt the die; this is a
hardware/CP-coexistence constraint, not a write filter.

## 2. The chain

| Element | Where | State |
|---|---|---|
| `TXDFE` block | `0x52080000..0x5209ffff` | register map below, from L1C disassembly |
| TX descriptor builder | L1C `0x71018298`, 1,676 B | bitfield-packs 13-bit fields per antenna into **4 TX paths** |
| TX DMA | `0x52081000` (single ref `0x71018b0c`) | stride `0x3000`, trigger `+0x64` |
| IRQ masks | `+0x10/+0x14`, `+0x24/+0x28`, `+0x38/+0x3c` | enable/disable per group |
| Per-path status | `+0x1c` | 4 nibbles, one per TX path |
| Power tables | `pwr.bin` → `0x73000000 + k*0x2000` | 15 tables × 8192 signed int8, per variant |
| FEM/PA enables | GPIO pins held by `dji_sdrs_agent` | mapped 2026-12-10: `fem_power_pin` G3/P0/I3, `sys_power_pin` G3/P0/I0 (`dji.json`, `sa_rf_power_pin_ctrl`) — see [sdrs-agent-surface.md](radio-control-and-telemetry.md#radio-service-observations) §1 |
| CP/TX release | `0x50013150..0x5001315f` | writable via `CMD_W32`/`CMD_W32_BATCH`; CP-coexistence caveat above |

The four TX paths line up with the four RX chains (`RXDFE0..3`, `wa521` on G3).

## 3. Open questions

1. **Power calibration is per unit.** `pwr.bin` holds the factory tables, and the die loads
   them through CP at boot. Whether the AP can re-point the TX path at them without CP
   cooperation is not established.
2. **The CP schedules airtime.** The protocol core owns TDD framing, channel occupancy and
   PA enable timing, so TXDFE writes from an idle CP have no defined effect.
3. **FEM enables are agent-owned.** `dji_sdrs_agent` holds the front-end GPIOs; they are
   not part of the documented MMIO surface.
4. **No transmit calibration loop has been observed.** Every live measurement in this
   repository (`27.47 MB/s` bench, `15.36/30.72 MSPS` capture, 23 antenna modes) is
   receive-side.

The transmit path is documented and writable through the AP hook; nothing here has been
shown to radiate yet.

## 4. Related

- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §5 — TXDFE functions and descriptor builder.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §6 — `pwr.bin` table format.
- [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) — the receive side this mirrors.
- [`radio-control-and-telemetry.md`](radio-control-and-telemetry.md) — `1403` GFSK control link.
