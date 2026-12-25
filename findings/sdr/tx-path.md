# Transmit Path (TXDFE, pwr.bin, FEM)

**Status: 📄 register interface mapped statically; offline POC 2.1 gate and shared guard
tests landed; ⚠️ live TX not exercised.**
What the transmit side of Sparrow2 consists of, what the repository does with it, and
which links in the chain are still unverified.

**Scope note (2026-12-10):** transmit and receive are both supported; the earlier
single-direction framing is retired. Bench practice applies (lowest power first, dummy
load/attenuator, no shared-spectrum runs live). The experiment queue lives in
[poc-backlog.md](poc-backlog.md) §2.

---

## 1. The write guard

`odji_is_write_forbidden()` in [`sdr/s2_write_guard.h`](../../sdr/s2_write_guard.h),
included by [`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c), leaves the `TXDFE` window
(`0x52080000..0x5209ffff`) writable for both TX and RX and refuses writes only to the
CP/TX core release registers (`0x50013150..0x5001315f`), answering `0xe0000001`
instead. Everything else — all MMIO reads, the receive path and the IQ engine — is
unrestricted. Host test [`sdr/test_tx_guard.c`](../../sdr/test_tx_guard.c) checks every
release word and the TXDFE boundaries; the live guard evidence is one N3 same-value
write at `0x52080000` read back (`0xc4680000`), not TX operation.

```sh
./build.sh
# -> s2_ap_hook.bin / s2_ap_hook_n3_1000.bin / s2_ap_hook_g3.bin / s2_ap_hook_g3_wm1695.bin
#    TXDFE window writable; CP/TX release window refused
```

There is no separate TX build variant: the default hooks expose TXDFE writes directly.
The CP/TX release window stays refused in every build: releasing the TX core while the CP
is running corrupts the die, and it is not what enables the transmit path. The previous
default guard also refused `TXDFE` writes with `0xe0000001`.

## 2. The chain

| Element | Where | State |
|---|---|---|
| `TXDFE` block | `0x52080000..0x5209ffff` | writable by default; register map below, from L1C disassembly |
| TX descriptor builder | G3 `1400` L1C `0x71018298`; N3 `1000` L1C `0x71018518` (1,676 B; G3+0x280); N3 `0900` has an older field layout | bitfield-packs 13-bit fields per antenna into **4 TX paths** |
| TX DMA | `0x52081000`; G3 `1400` helper instruction `0x71018af4` (literal `0x71018b0c`), N3 `1000` helper `0x71018d74` (literal `0x71018d8c`) | stride `0x3000`, trigger `+0x64` |
| IRQ masks | `+0x10/+0x14`, `+0x24/+0x28`, `+0x38/+0x3c` | G3 `1400` writers `0x71018284`/`0x71018984`; N3 `1000` `0x71018504`/`0x71018c04`; N3 `1000` zero writer `0x710190c0` |
| Per-path status | `+0x1c` | G3 `1400` `0x71018dd0`; N3 `1000` `0x71019050`; 4 nibbles, one per TX path |
| Power tables | `pwr.bin` 15 selectable 8192-byte blocks → active block loaded at `0x73000000` | one selected block resident at a time (CP index IPC `0x802f`); live N3 1300 block 0 read/write/restore verified in volatile RAM; layout, selection path and re-point cost in [`pwr-tables.md`](pwr-tables.md). The N3 `1000` `za530_lite/pwr.bin` payload (123,248 B, SHA-256 `a3b6ba7e…`) differs from N3 `0900` (4,900 bytes) and G3 `1400` (13,673 bytes); the live N3 `1300` default (md5 `00329298b325e19d5d820b1c877c1616`) equals N3 0900 Group A. |
| L1C2 TX block | G3 `1400` `0x73018a30..`; N3 `1000` `0x73018a84..0x73018c36` (pool `0x73018c38..`), G3+0x54 | direct `0x52081000/0x52081500/0x52083900/0x52083f00/0x50013000` references; RAM pointers `0x7120b700`/`0x7120c900` (N3 `1000`) |
| FEM/PA enables | GPIO pins held by `dji_sdrs_agent` | mapped 2026-12-10: `fem_power_pin` G3/P0/I3, `sys_power_pin` G3/P0/I0 (`dji.json`, `sa_rf_power_pin_ctrl`) — same pins in N3 `1000` `dji.json`; see [sdrs-agent-surface.md](radio-control-and-telemetry.md#radio-service-observations) §1 |
| CP/TX release | `0x50013150..0x5001315f` | guarded in every build |

**N3 `1000` L1C2 TX-side detail (STATIC, 2026-12-23):** function S `0x73018a84` writes
`0xf8000` to `0x50013000+0x30` and `0x8f8000` to `+0x54/+0x58`; setup A `0x73018a94`
configures `0x52083900 + index*0x3000 + byte*0x200` (length `0x200`, partner pointer
`0x73193084`); setup B `0x73018af6` configures `0x52081500 + index*0x3000 + byte*0xc00 +
k*0x400` (length `0xc00`, partner pointer `0x73192c84`, clears six buffers at
`0x7300aba4/0x7300c3dc/0x7300dc14/0x7300f44c/0x73010c84/0x730124bc`); channel config C
`0x73018bb4` touches `0x52081000 + index*0x3000` fields `+0x50/+0x54/+0x58/+0x5c/+0x60/+0x78`
and `0x52083f00 + index*0x3000` and `0x50013000+0xd8/+0xdc`. The L1C2 writes to
`0x50013000+0x30/+0x54/+0x58/+0xd8/+0xdc` are **outside** the currently guarded
`0x50013150..0x5001315f` release range; this is a documentation/safety note only — no
writes are proposed and the CP/TX release guard must not be weakened. No new TXDFE
base/stride/trigger/IRQ/status constants were found relative to G3 `1400`; the same
`txdfe_int0`/`txbrp0_int0`/`txbrp1_int0`/`[DumpCfg] txdfe desc gen` strings are present at
N3 `1000` BLLK `0x7104a756..0x7104a820`.

The four TX paths line up with the four RX chains (`RXDFE0..3`, `wa521` on G3).

## 3. Offline POC 2.1 gate and live blockers

[`tools/field/n3_tx_poc21_gate.py`](../../tools/field/n3_tx_poc21_gate.py) is a host-only
preflight for a future live POC 2.1 run; it never opens a device and is not a TX trigger.
It reads the shared guard and `build.sh`, validates an operator attestation JSON and a
`safe_restore.py` backup manifest, and fails closed unless all of the following are true:

- `dry_run=true`, `hardware_access=false`, `radiation=false`, `execute=false`, and
  `tx_poc="2.1"` on an owned target (`n3-0900`, `n3-1000`, `g3-1400`, or `g3-1600`);
- explicit operator ownership/approval, dummy load, positive attenuator dB, reference
  receiver, lowest-power start, untouched CP/TX-release registers, validated
  descriptor/DMA, and a restore plan;
- the shared guard leaves TXDFE open and refuses `0x50013150..0x5001315f`, all default
  hook builds (N3 `0900`/`1000`, G3 `1400`/`1600`) use the same source, and the backup
  manifest contains `gpt`, `boot0`, `boot1` and `env` with SHA-256 entries.

Its tests are [`tools/field/tests/test_n3_tx_poc21_gate.py`](../../tools/field/tests/test_n3_tx_poc21_gate.py)
and the shared guard test is [`sdr/test_tx_guard.c`](../../sdr/test_tx_guard.c). No TX
descriptor/DMA/power command has been added: the following live blockers remain
**unverified**, so the gate is a checklist gate, not proof that a TX waveform exists:

1. Full TXDFE register semantics (enable, sample format, bandwidth, gain, antenna path,
   power) and the descriptor bit layout/header/ring/alignment.
2. TX DMA channel configuration, descriptor pointer, start/stop and completion semantics;
   AP↔CP/L1C sequencing and whether AP writes to `0x73000000` affect active TX.
3. Per-unit calibration in the `cali` partition (`amt.bin`/`rf_nvram.bin`/`cp_nvram.bin`)
   versus the 15 regulatory-domain `pwr.bin` EIRP tables, and the FEM/PA enable sequence
   (`dji_sdrs_agent` GPIOs; `sys_power_pin` GPIO96 can take the AP down — do not toggle
   without separate approval).
4. A tested restore path (`CMD_RESTORE_DIGITAL`, hook stop/power-cycle, stock
   `dji.sdrs_agent_service=1`) for a volatile one-shot TX test.

The live prerequisites are a fresh backup, dummy load + attenuator + reference receiver,
lowest power step, explicit user approval, and an operator-owned volatile bench session.

## 4. Open questions

1. **Power calibration is per unit.** `pwr.bin` holds variant regulatory blocks selected
   one at a time at `0x73000000`; per-unit calibration is separate in the `cali` partition
   (`amt.bin`/`rf_nvram.bin`/`cp_nvram.bin`). The AP hook maps the active block RW and
   live N3 1300 read/write/restore is verified, but whether rewriting it changes
   radiated TX power without CP/L1C policy changes is not established. Selection path,
   live evidence and open RF blockers are in [`pwr-tables.md`](pwr-tables.md).
2. **The CP schedules airtime.** The protocol core owns TDD framing, channel occupancy and
   PA enable timing, so TXDFE writes from an idle CP have no defined effect.
3. **FEM enables are agent-owned.** `dji_sdrs_agent` holds the front-end GPIOs; they are
   not part of the documented MMIO surface.
4. **A transmit calibration loop has not been observed yet.** Every live measurement in this
   repository (`27.47 MB/s` bench, `15.36/30.72 MSPS` capture, 23 antenna modes) is
   receive-side.

The transmit path is documented and writable in the default build; no live TX radiation
has been demonstrated yet.

## 5. Related

- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §5 — TXDFE functions and descriptor builder.
- [`pwr-tables.md`](pwr-tables.md) — `pwr.bin` format, live N3 1300 access and re-point cost.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §6 — `pwr.bin` table format.
- [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) — the receive side this mirrors.
- [`radio-control-and-telemetry.md`](radio-control-and-telemetry.md) — `1403` GFSK control link.
