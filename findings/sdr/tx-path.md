# Transmit Path (TXDFE, pwr.bin, FEM)

**Status: 📄 register interface mapped statically; offline POC 2.1/POC 2.3 gates and
shared guard tests landed; ⚠️ live TX not exercised.**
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

## 3. Offline POC 2.1/POC 2.3 gates, hook bounds and live blockers

### POC 2.1 gate (HOST)

[`tools/field/n3_tx_poc21_gate.py`](../../tools/field/n3_tx_poc21_gate.py) is a host-only
preflight for a future live POC 2.1 run; it never opens a device and is not a TX trigger.
It reads the shared guard and `build.sh`, validates an operator attestation JSON and a
`safe_restore.py` backup manifest, and fails closed unless all of the following are true:

- `dry_run=true`, `hardware_access=false`, `radiation=false`, `execute=false`, and
  `tx_poc="2.1"` on an owned target (`n3-0900`, `n3-1000`, `n3-1300`, `g3-1400`, or
  `g3-1600`; `n3-1300` uses the shared `s2_ap_hook_n3_1000.bin`/`-DTARGET_N3_1000`
  build under the strict `e3t_zv300_1300` profile);
- explicit operator ownership/approval, dummy load, positive attenuator dB, reference
  receiver, lowest-power start, untouched CP/TX-release registers, validated
  descriptor/DMA, and a restore plan;
- the shared guard leaves TXDFE open and refuses `0x50013150..0x5001315f`, all default
  hook builds (N3 `0900`/`1000`/`1300`, G3 `1400`/`1600`) use the same source, no
  `_tx.bin`/`ODJI_TX_ENABLE`/`s2_ap_hook_tx` variant exists in the hook, guard or build,
  and `test_tx_guard.c` is run;
- the backup manifest contains `gpt`, `boot0`, `boot1` and `env` with valid 64-char
  lowercase SHA-256 digests, a timezone-aware `created` timestamp no older than 14 days
  (and not in the future), the target device (and `incremental` build when present) matches
  the profile, and — when image files or manifest `size` entries are present — the
  `<part>.img` files exist and match both size and SHA-256. A manifest-only synthetic kit
  remains accepted for offline fixtures.

Its tests are [`tools/field/tests/test_n3_tx_poc21_gate.py`](../../tools/field/tests/test_n3_tx_poc21_gate.py)
and the shared guard test is [`sdr/test_tx_guard.c`](../../sdr/test_tx_guard.c).

### POC 2.3 table-0 gate (HOST)

[`tools/field/n3_tx_poc23_gate.py`](../../tools/field/n3_tx_poc23_gate.py) is the
host-only, fail-closed preflight for a future POC 2.3 volatile-RAM re-point of only the
active `pwr.bin` block 0 at `0x73000000..0x73001fff`. It never opens a device, emits no
write/TX trigger, and does not authorize execution or radiation. It requires:

- `tx_poc="2.3"`, `dry_run=true`, `hardware_access=false`, `radiation=false`,
  `execute=false`, explicit ownership/approval, dummy load, positive attenuator,
  reference receiver, lowest-power start, untouched CP/TX release, `no_flash_writes=true`,
  verified restore, and a non-empty restore plan;
- exact target/device/profile attestation `n3-1300` / `e3t_zv300` / `e3t_zv300_1300`
  (the live-validated profile only; other targets fail closed);
- `table_index=0`, `table_base=0x73000000`, `table_length=8192` and exactly 32
  `CMD_W32_BATCH` requests of 64 pairs each, in ascending order covering every word
  `0x73000000..0x73001ffc` once (the `sdr/pwr_tables.py plan` `w32batch` text form is
  accepted too). Blocks 1–14 (`0x73002000..0x7301dfff`, overlapping `rf_nvram`/`amt`/L1C2),
  other mapped SHARAM, unmapped/normal RAM, CP/TX release, TXDFE, unaligned addresses,
  duplicate/reordered pairs and any wrong request command are rejected;
- baseline file md5, baseline table md5, target payload md5, scoped readback before/after
  md5s (`0x73000000`, 8192 B) and restore proof (`restore_status=0`, verified, restored
  table/file md5 equal to baseline), plus optional `--pwr-file` checks of a local SDRH
  file's md5, load base `0x73000000` and stock table-0 md5;
- the shared guard/build checks above and rejection of any `_tx.bin`, `ODJI_TX_ENABLE`,
  `s2_ap_hook_tx`, `CMD_TX`, `CMD_BENCH_TX`/TX-trigger claim, `0x52081000` or `0x50013000`
  token in the plan/hook/build, plus the strengthened fresh backup manifest and target
  coverage.

The gate is tested by
[`tools/field/tests/test_n3_tx_poc23_gate.py`](../../tools/field/tests/test_n3_tx_poc23_gate.py)
(schema/attestation negatives, exact request/order/address negatives including every
block 1–14, proof/readback/restore negatives, optional pwr-file and `pwr_tables.py`
interop, hook/build tamper negatives, backup image SHA-256/freshness negatives, and
host-only import/policy checks). Note that live N3 `1300` block 0 has sub-GHz records
normalized from `0x1cd4` (extending to `0x730023d3`), so the live pre-write baseline md5
can differ from the stock file table-0 md5; record the live readback md5 as
`baseline_table_md5` and keep `baseline_file_md5` for the stock file. Do not pass
`--pwr-file` when the live normalized baseline intentionally differs from stock table 0.

### `CMD_BENCH_TX` / `CMD_READ_MEM` static bounds finding (STATIC)

`CMD_BENCH_TX` (`sdr/s2_ap_hook.c:1729-1743`) is a **bulk-IN throughput benchmark**, not
RF TX, but the adv25 F4 header comment (`sdr/s2_ap_hook.c:19`) overstates its bounds. The
handler takes `total = req->a0 ? req->a0 : 0x00400000u` and
`src = req->a1 ? req->a1 : IQ_DUMP_DST` with **unbounded, unclamped** values, then sends
`<= 0x100000` chunks from `src` for `total` bytes; it does not check
alignment, `src+total`, or the mapped `0x73000000..0x733fffff`/`IQ_DUMP_MAX` window. On
quiet-ring builds `IQ_DUMP_DST` is `0x73340000`; on G3 `1400`/`wm1695` without D-cache it
is `0x731d8000`. Live N3 `1000` evidence (`n3-sdr-baseline.md` §11 caveat) confirmed an
out-of-range source reset the hooked AP (radio re-enumerated; no persistent change). The
same handler's `IQ_DUMP_MAX` (`0x1e8000`) is used only by `CMD_READ_MEM` (lines
1690–1695), which clamps `len` but not `addr`; the live-safe read limit is `0x1e000`
(`0x1e8000` produced a bulk-IN error and hook reset). These are **hardware-gated items**:
changing the hook binary would invalidate live-validated hook hashes/evidence and needs
fresh host tests plus an approved live revalidation, so this track documents the gap
instead of silently altering `s2_ap_hook.c`. Host static coverage is in
`test_n3_tx_poc23_gate.py::StaticHookContractTests`
(`test_cmd_bench_tx_static_bounds_finding_remains_documented`,
`test_write_guard_calls_and_batch_bounds`, `test_no_tx_trigger_or_variant_in_default_tree`)
and `test_n3_sdr_contract.py::test_tx_rx_write_guard_stays_stable`; the write guard itself
is covered by `sdr/test_tx_guard.c`.

No TX descriptor/DMA/power command has been added: the following live blockers remain
**unverified**, so these gates are checklists, not proof that a TX waveform exists:

1. Full TXDFE register semantics (enable, sample format, bandwidth, gain, antenna path,
   power) and the descriptor bit layout/header/ring/alignment.
2. TX DMA channel configuration, descriptor pointer, start/stop and completion semantics;
   AP↔CP/L1C sequencing and whether AP writes to `0x73000000` affect active TX.
3. Per-unit calibration in the `cali` partition (`amt.bin`/`rf_nvram.bin`/`cp_nvram.bin`)
   versus the 15 regulatory-domain `pwr.bin` EIRP tables, and the FEM/PA enable sequence
   (`dji_sdrs_agent` GPIOs; `sys_power_pin` GPIO96 can take the AP down — do not toggle
   without separate approval; GPIO99 is the intended front-end lever).
4. A tested restore path (`CMD_RESTORE_DIGITAL`, hook stop/power-cycle, stock
   `dji.sdrs_agent_service=1`) for a volatile one-shot TX test.
5. The `CMD_BENCH_TX`/`CMD_READ_MEM` source/length clamps above (hardware-gated), and
   the unguarded L1C2 writes to `0x50013000+0x30/+0x54/+0x58/+0xd8/+0xdc` (documented
   safety note only; not proposed writes and not a reason to weaken the release guard).

The live prerequisites are a fresh verified backup, dummy load + positive attenuator +
reference receiver, lowest power step, explicit user approval, and an operator-owned
volatile bench session. POC 2.3 additionally requires the exact 32-request block-0 plan,
baseline md5 capture, readback, RF/PA measurement (or a scoped negative result), and
byte-exact restore; its CP `0x802f` index test needs separate approval and restore. POC
2.2 is GPIO99 bench-half only with approval: never toggle GPIO96 (removes Sparrow2 from
USB and requires bring-up) or reset GPIO0 without separate approval. POC 2.4
(`C5VRX`-class receivers / community TX hardware) is not started and needs external bench
hardware plus the same approval/radiation boundary for any live TX.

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
