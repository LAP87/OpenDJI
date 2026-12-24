# Transmit Path (TXDFE, pwr.bin, FEM)

**Status: 📄 register interface mapped statically; live exercise in progress.**
What the transmit side of Sparrow2 consists of, what the repository does with it, and
which links in the chain are being verified.

**Scope:** transmit path research is a core part of OpenDJI. The experiment queue lives in [poc-backlog.md](poc-backlog.md) §2.

---

## 1. The write guard is a build-time choice

`is_write_forbidden()` in [`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c) refuses writes to
`TXDFE` (`0x52080000..0x520a0000`) and to the CP/TX core release registers
(`0x50013150..0x5001315f`), answering `0xe0000001` instead. Everything else — all MMIO
reads, the receive path and the IQ engine — is unrestricted.

```sh
ODJI_TX_ENABLE=1 ./build.sh
# -> s2_ap_hook_tx.bin / s2_ap_hook_g3_tx.bin
#    TXDFE window writable; CP/TX release window still refused
```

The CP/TX release window stays refused in both builds: releasing the TX core while the CP
is running corrupts the die, and it is not what enables the transmit path.

## 2. The chain

| Element | Where | State |
|---|---|---|
| `TXDFE` block | `0x52080000..0x5209ffff` | register map below, from L1C disassembly |
| TX descriptor builder | L1C `0x71018298`, 1,676 B | bitfield-packs 13-bit fields per antenna into **4 TX paths** |
| TX DMA | `0x52081000` (single ref `0x71018b0c`) | stride `0x3000`, trigger `+0x64` |
| IRQ masks | `+0x10/+0x14`, `+0x24/+0x28`, `+0x38/+0x3c` | enable/disable per group |
| Per-path status | `+0x1c` | 4 nibbles, one per TX path |
| Power tables | `pwr.bin` → `0x73000000 + k*0x2000` | 15 tables × 8192 signed int8, per variant |
| FEM/PA enables | GPIO pins held by `dji_sdrs_agent` | mapped 2026-12-10: `fem_power_pin` G3/P0/I3, `sys_power_pin` G3/P0/I0 (`dji.json`, `sa_rf_power_pin_ctrl`) — see [sdrs-agent-surface.md](sdrs-agent-surface.md) §1 |
| CP/TX release | `0x50013150..0x5001315f` | guarded in both builds |

The four TX paths line up with the four RX chains (`RXDFE0..3`, `wa521` on G3).

## 3. Research questions

1. **Power calibration is per unit.** `pwr.bin` holds the factory tables, and the die loads
   them through CP at boot. Whether the AP can re-point the TX path at them without CP
   cooperation is an active research question.
2. **The CP schedules airtime.** The protocol core owns TDD framing, channel occupancy and
   PA enable timing — mapping the interaction between AP-driven TXDFE writes and CP scheduling
   is part of the research plan.
3. **FEM enables are agent-owned.** `dji_sdrs_agent` holds the front-end GPIOs; mapping and
   controlling them is documented in [sdrs-agent-surface.md](sdrs-agent-surface.md).
4. **Transmit calibration loop.** Receive-side measurements (`27.47 MB/s` bench, `15.36/30.72 MSPS`
   capture, 23 antenna modes) establish the baseline; transmit-side calibration is the next step.

The transmit path is documented and writable in the TX build; live exercise is tracked in the
[poc-backlog.md](poc-backlog.md) experiment queue.

## 4. Related

- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §5 — TXDFE functions and descriptor builder.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §6 — `pwr.bin` table format.
- [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) — the receive side this mirrors.
- [`radio-control-and-telemetry.md`](radio-control-and-telemetry.md) — `1403` GFSK control link.
