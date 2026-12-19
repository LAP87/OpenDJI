# Transmit Path (TXDFE, pwr.bin, FEM)

**Status: 📄 register interface mapped statically; ⚠️ not exercised live.**
What the transmit side of Sparrow2 consists of, what the repository does with it, and
which links in the chain are still unverified.

The experiment queue lives in [`poc-backlog.md`](poc-backlog.md) §2. The offline halves
of POC 2.1 and 2.3 are landed (§4, §5, and [`pwr-tables.md`](pwr-tables.md)); every step
that needs the bench is marked **⏳ EJ KÖRT**.

---

## 1. Write access

The AP hook's MMIO write commands (`CMD_W32` and `CMD_W32_BATCH` in
[`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c)) write the mapped address space directly,
including `TXDFE` (`0x52080000..0x5209ffff`) and the CP/TX core release registers
(`0x50013150..0x5001315f`). There is no address filter and no separate build variant.

### 1.1 The CP/TX release window is a hardware risk, not a filter

`0x50013150..0x5001315f` is the CP/TX core release block. **Releasing the TX core while
the CP is running can corrupt the die.** That is a CP-coexistence constraint: it is
documented here, it is not enforced by an address filter, and no hook command touches
the window. Anyone writing it does so deliberately, with the CP state in mind.

The same applies to the rest of the chain: the CP owns TDD framing and airtime, and
`dji_sdrs_agent` owns the FEM/PA GPIOs, so an "idle CP" write has no defined effect
(§3). Writability says nothing about radiation.

## 2. The chain

| Element | Where | State |
|---|---|---|
| `TXDFE` block | `0x52080000..0x5209ffff` | register map below, re-decoded from L1C |
| TX descriptor builder | L1C `0x71018298`, 1,676 B | bitfield-packs 13-bit fields per antenna into 4 stack slots = **4 TX paths**; the destination pointers are still unidentified (§3) |
| TX DMA | `0x52081000` | stride `0x3000`, trigger `+0x64` (measured: §2.1) |
| IRQ masks | `+0x14/+0x28/+0x3c` enable, `+0x10/+0x24/+0x38` disable | measured: §2.1 |
| Per-path status | `+0x1c` | 4 nibbles, one per TX path |
| Power tables | `pwr.bin` → `0x73000000 + k*0x2000` | 15 tables × 8192 signed int8, per variant — [`pwr-tables.md`](pwr-tables.md) |
| FEM/PA enables | GPIO pins held by `dji_sdrs_agent` | mapped 2026-12-10: `fem_power_pin` G3/P0/I3, `sys_power_pin` G3/P0/I0 (`dji.json`, `sa_rf_power_pin_ctrl`) — see [sdrs-agent-surface.md](radio-control-and-telemetry.md#radio-service-observations) §1 |
| CP/TX release | `0x50013150..0x5001315f` | writable via `CMD_W32`/`CMD_W32_BATCH`; hardware caveat §1.1 |

The four TX paths line up with the four RX chains (`RXDFE0..3`, `wa521` on G3).

### 2.1 Re-decoded L1C sequences (2026-12-19)

Source: `l1c_bllk.bin`, md5 `2f5b169dbbf84897a6404b5408d639ff`, 322,636 B, load base
`0x71000000` (the plaintext G3-generation L1C BLLK in the local archive). Decoded with
capstone in Thumb mode; every line below is a transcription, not a guess.

| Address | Instructions | Effect |
|---|---|---|
| `0x71017b7c` | `ldr r0,=0x52080000` · `mvn r1,#0xf0000000` · `str r1,[r0,#0x14]` · `str r1,[r0,#0x28]` · `str r1,[r0,#0x3c]` · `bx lr` | IRQ **enable** masks (`0x0fffffff`) in all three groups |
| `0x7101827c` | same literal · `str r1,[r0,#0x10]` · `str r1,[r0,#0x24]` · `str r1,[r0,#0x38]` | all-ones into the mask-group **disable** offsets |
| `0x710185dc` | `ldr r0,=0x52080000` · `movs r1,#0` · `str r1,[r0,#0x10]` · `str r1,[r0,#0x24]` · `str r1,[r0,#0x38]` | mask groups cleared |
| `0x7101856c` | `ldr r0,=0x52080000` · `ldr r4,[r0,#0x1c]` · `and r6,r4,#0xf` · `ubfx r5,r4,#4,#4` · `ubfx r3,r4,#8,#4` · `ubfx r2,r4,#12,#4` · `bl 0x71017b7c` | per-path status → four nibbles, then enable |
| `0x7101828e` | `ldr r2,=0x52081000` · `add.w r0,r0,r0,lsl #1` (r0 = 3·ch) · `add.w r0,r2,r0,lsl #12` · `isb sy` · `dsb sy` · `str r1,[r0,#0x64]` · `bx lr` | TX DMA trigger, base + `ch*0x3000`, trigger `+0x64` |

Literal references in the same image (scan of every `ldr Rt,[pc,#imm]` and `ldr.w`):

- `0x52080000`: 4 sites — `0x71017b7c`, `0x7101827c`, `0x71018572`, `0x710185dc`.
- `0x52081000`: **1** site — `0x71018290` (pool `0x710182a8`).

The earlier map in [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §5 listed
`0x71018284` for the enable masks and `0x71018b0c` as the single TX DMA reference site;
neither matches this image. §5 now carries both rows and a note.

## 3. Open questions

1. **Power calibration is per unit.** `pwr.bin` holds the factory EIRP tables, and the
   die loads them through CP at boot. Whether the AP can re-point the TX path at them
   without CP cooperation is not established. What *is* established is the format, the
   variant differences and the write cost — [`pwr-tables.md`](pwr-tables.md).
2. **The CP schedules airtime.** The protocol core owns TDD framing, channel occupancy
   and PA enable timing, so TXDFE writes from an idle CP have no defined effect.
3. **FEM enables are agent-owned.** `dji_sdrs_agent` holds the front-end GPIOs; they are
   not part of the documented MMIO surface.
4. **The descriptor destination is unidentified.** The builder at `0x71018298` packs
   four 13-bit-per-antenna records into stack slots and stores them through pointers this
   repository has not resolved, so no descriptor layout is documented here.
5. **No transmit calibration loop has been observed.** Every live measurement in this
   repository (`27.47 MB/s` bench, `15.36/30.72 MSPS` capture, 23 antenna modes) is
   receive-side.

The transmit path is documented and writable through the AP hook; nothing here has been
shown to radiate yet.

## 4. POC 2.1 — the locked bring-up path (offline half landed)

Because (a) TXDFE is unfiltered and (b) nothing has radiated, the repository carries one
**scripted** path instead of an address filter: `CMD_TX_BRINGUP` (id 65) in
[`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c), driven by `--tx-bringup` in
[`sdr/s2_sdr_daemon.c`](../../sdr/s2_sdr_daemon.c) and gated by
[`sdr/tx_bringup_bench.sh`](../../sdr/tx_bringup_bench.sh).

Request: `a0` = descriptor pair count (≤64), `a1` = arming token `0x54584152`
(`"TXAR"`), `a2` = `op | channel<<8 | pwr_step<<16`, `a3` = 0. Pairs follow the request
as `(addr, value)` words, the same layout `CMD_W32_BATCH` uses.

| op | Behaviour |
|---|---|
| 0 query | reads `TXDFE+0x1c`, writes nothing |
| 1 run | order below, refuses without the token |
| 2 disarm | `+0x10/+0x24/+0x38 = 0` (the `0x710185dc` sequence), trigger `= 0` |

Run order, every write logged as `{step, addr, value, readback}`:

1. read `TXDFE+0x1c` and log it **before** anything is written
2. `+0x14`, `+0x28`, `+0x3c` ← `0x0fffffff` (`0x71017b7c`); if `+0x14` does not read
   back, refuse (`0xe0000005`) and stay off the DMA engine
3. descriptor/config words from the host, accepted only inside the addressed channel's
   own `0x80`-byte window `0x52081000 + ch*0x3000` — otherwise `0xe0000007`
4. read `TXDFE+0x1c` again and log it with the descriptor in place
5. trigger: `0x52081000 + ch*0x3000 + 0x64` ← 1

Refusals: `0xe0000002` bad op / `a3` != 0, `0xe0000003` channel > 3, `0xe0000004`
missing or wrong arming token, `0xe0000006` run with no descriptor word. The step log is
returned even on a refusal so the bench sees where it stopped.

`pwr_step` is **logged metadata only**: the table-load path is open (§3.1), so the hook
does not pretend to select a table.

**Verified offline (2026-12-19):** hook builds clean with `-Wall -Wextra` for the N3 and
both G3 targets (`odji_omc_hook` still at `0x00051000`, image 9,729 B); the aarch64
daemon builds clean and, under `qemu-aarch64`, exits 3 without `--arm-tx`, exits 2 on a
run with no descriptor, and reaches the USB open on `--tx-query`.

**⏳ EJ KÖRT — what remains on hardware:**

1. `odji_analog_start.sh` bring-up, hook `PING OK`, radio in analog mode on a known
   channel.
2. `--tx-bringup --tx-query`: record `TXDFE+0x1c` as stock leaves it. **First decision
   point** — if it reads 0 with the radio idle, nothing downstream is attributable.
3. Identify a descriptor: trace or diff `+0x00..+0x7f` of `0x52081000 + ch*0x3000`
   between an idle and a stock-transmitting state, and use those words as `--tx-desc`.
   Without this the run step will only confirm the refusal path.
4. Lowest `pwr.bin` step: `python3 sdr/pwr_tables.py lowest <pwr.bin> --table K --out low.bin`
   then `plan` to get the `CMD_W32_BATCH` lines (§5 of [`pwr-tables.md`](pwr-tables.md)).
5. One armed run per session, log kept, then disarm and power-cycle before the next.

## 5. Bench runbook

Prerequisites, all of them, before the first armed run:

- **Dummy load or attenuator on the antenna port.** Never a bare antenna; the goggles'
  own antennas come off for the run.
- **A reference receiver you can see**, named on the command line (`ODJI_TX_REF`), on the
  expected channel and bandwidth, with its own log.
- One goggle at a time, no second unit transmitting, no shared-spectrum activity in the
  room.
- Thermal and current watch: the PA has no documented duty limit in this repository.

Stop conditions — power the goggles off, do not retry in the session:

- any `CMD_TX_BRINGUP` status other than 0,
- a second carrier or an unexpected bandwidth on the reference receiver,
- unexpected heat, any current spike, or a `dji_sdrs_agent` restart,
- the `+0x1c` status nibbles changing between step 1 and step 4 in a way the log cannot
  explain.

Harness:

```sh
ODJI_TX_ARM=1 ODJI_TX_LOAD=dummy ODJI_TX_REF="<receiver, channel>" \
  ./sdr/tx_bringup_bench.sh
```

The script refuses without `ODJI_TX_ARM=1`, without `ODJI_TX_LOAD`, without
`ODJI_TX_REF`, and always runs the disarm step on exit (trap). **⏳ EJ KÖRT** — it has
only been checked for its refusal paths and `bash -n` syntax.

## 6. Related

- [`pwr-tables.md`](pwr-tables.md) — POC 2.3: table format, variant differences, re-point cost.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §5 — TXDFE functions and descriptor builder.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) §6 — `pwr.bin` table format.
- [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) — the receive side this mirrors.
- [`radio-control-and-telemetry.md`](radio-control-and-telemetry.md) — `1403` GFSK control link.
