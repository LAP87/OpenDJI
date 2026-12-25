# Sparrow2 transmit power tables (`pwr.bin`)

[Receiver research](README.md) · [Transmit path](tx-path.md) · [Sparrow2 firmware map](sparrow2-firmware-map.md) · [Experiment queue](poc-backlog.md)

**Scope:** `pwr.bin` container format, stock variants, live N3 1300 access and volatile
RAM write test, active-table selection path, L1C/CP/AP consumers, and what remains open
for transmit power control. No RF radiation or transmit-power measurement was performed.
The companion tool is [`sdr/pwr_tables.py`](../../sdr/pwr_tables.py).

---

## 1. Summary

- **LIVE:** `/vendor/modem_firmware/sparrow2/pwr.bin` is readable from a rooted N3
  (`u:r:su:s0`) without stopping any service. The 1300-generation unit (build `38448`)
  carries 123,248 B tables; the default file is `00329298b325e19d5d820b1c877c1616`. Only
  two distinct payloads exist across its eight variant directories: the default payload
  (`universal`, `wa020`, `wa030`, `wa521`, `wa530`, `za530_lite`, `za530_pro`, and the
  top-level hardlink to `za530_lite`) and `b7032c1cb51d33a820e0c5bc1e9b2142` (`wa520`).
- **STATIC:** `pwr.bin` is an SDRH container holding **15 selectable 8,192-byte blocks**.
  On N3 1000/1300 the AP loads **one selected block at a time** to `0x73000000`; the
  blocks are not 15 simultaneously resident tables. `-100` (`0x9c`) is the disabled
  sentinel. Values are small power/backoff codes (16..62 in the enabled high-power
  blocks), not dBm.
- **LIVE + STATIC:** the active block on the live N3 1300 is index `0`
  (`0x73000000`), matching stock table 0 for bands 0–5. AP/CP select the block through
  CP IPC message `0x802f`; AP loads it at `offset = index << 13` and writes
  `share_info` byte 13 to `index + 1`.
- **LIVE:** the AP hook can read and rewrite the active 8 KiB block in volatile RAM.
  No-op `w32`/`w32batch`, readback and byte-exact restore were verified. Disabling all
  rows for one channel (`nf = 0xa36`) in table 0 did not block RX `tune`/`restore`.
- **HYPOTHESIS / open:** editing table 0 has not been shown to change radiated output.
  The active table is not the only power control: CP applies fine-tune/subtraction and
  signed `/2` scaling and caches derived rows; L1C post-processes the lookup result; PA /
  FEM, TXDFE, CP-owned TDD/airtime and per-unit calibration are separate. Full unlock is
  not established.

---

## 2. Container format

**STATIC**, measured on stock N3 0900/1000/1100/1300 and G3 1400/1600 files and on
the live N3 1300 pull. All stock `pwr.bin` files inspected have size **123,248 B** (`0x1e170`).

```text
0x000  "SDRH"  u32 0x000000fe  u32 0  u32 0x1e170          file header
0x010  "SDRH"  u32 0x22  u32 0x73000000  u32 0x1e000      section header
0x020  u32 0x0103cc55  u32 0x15  u32 0xffffffef  u32 0x140  u32 checksum
0x034  15 x record[20]:
         u32 (seq << 24) | 0x014a42  u32 load address
         u32 offset (k * 0x2000)     u32 length (0x2000)   u32 checksum
0x160  15 x 8192 bytes of signed int8 blocks
+0x1e000  trailer: 16 bytes = "SDRH" + 12 zero bytes
```

- Both header checksums are XORs of the preceding words (`code ^ addr ^ off ^ len`).
  The 0x014a42 field is the low 24 bits of the record code word, not a per-block CRC.
  The header and record block are byte-identical across the stock files measured
  (md5 `b7260ac6b2bdfc49ce69bf7ec9e2997b`).
- The trailer is only `"SDRH"` plus 12 zero bytes. The two bytes immediately before it
  belong to block 14: they are `06 87` in the N3 0900 default file and `cd a5` in the
  live N3 1300 file. There is no u16 trailer checksum.
- Blocks 11–13 are identical in each stock file and contain only value `0` plus a fixed
  channel mask; block 14 is identical except its final two bytes (a per-payload u16).
  Blocks 0, 6 and 10 are identical in the N3 0900 default file but differ on N3 1300
  Group A; block 6 and block 10 are always identical.

---

## 3. Live N3 1300 access

**LIVE**, 2026-12-25, `e3t_zv300` build `38448` (2026-10-19), root ADB `u:r:su:s0`.

| Path | md5 | Note |
|---|---|---|
| `pwr.bin` (top level) | `00329298b325e19d5d820b1c877c1616` | hardlinked to `za530_lite/pwr.bin` |
| `universal`, `wa020`, `wa030`, `wa521`, `wa530`, `za530_lite`, `za530_pro` | `00329298b325e19d5d820b1c877c1616` | same bytes as top level |
| `wa520` | `b7032c1cb51d33a820e0c5bc1e9b2142` | only other payload |

Default live file (md5 `00329298b325e19d5d820b1c877c1616`, 15 blocks):

| Block | File address | md5 | Sentinel | Enabled range | Distinct |
|---:|---|---|---:|---:|---:|
| 0 | `0x73000000` | `c0554a1367095f1e27d4cb80fda192de` | 3061 | 16..62 | 42 |
| 1 | `0x73002000` | `e5d9fcfb4262a8c01a574472c9f3dce2` | 3372 | 25..43 | 3 |
| 2 | `0x73004000` | `e5d9fcfb4262a8c01a574472c9f3dce2` | 3372 | 25..43 | 3 |
| 3 | `0x73006000` | `e5d9fcfb4262a8c01a574472c9f3dce2` | 3372 | 25..43 | 3 |
| 4 | `0x73008000` | `81552f272ee62c4b34c4c92655097c20` | 3374 | 25..43 | 4 |
| 5 | `0x7300a000` | `e5d9fcfb4262a8c01a574472c9f3dce2` | 3372 | 25..43 | 3 |
| 6 | `0x7300c000` | `f4c43255524bc03e230734bf5dd4c406` | 3266 | 16..62 | 42 |
| 7 | `0x7300e000` | `e5d9fcfb4262a8c01a574472c9f3dce2` | 3372 | 25..43 | 3 |
| 8 | `0x73010000` | `370a6b4f0fc0ab72dba65187f80c31e2` | 3653 | 29..60 | 21 |
| 9 | `0x73012000` | `bac5038c699274bb6f136016374792b6` | 3689 | 25..37 | 2 |
| 10 | `0x73014000` | `f4c43255524bc03e230734bf5dd4c406` | 3266 | 16..62 | 42 |
| 11 | `0x73016000` | `0b9499c4dcce1b74be456aff967b8bd6` | 1142 | 0..0 | 1 |
| 12 | `0x73018000` | `0b9499c4dcce1b74be456aff967b8bd6` | 1142 | 0..0 | 1 |
| 13 | `0x7301a000` | `0b9499c4dcce1b74be456aff967b8bd6` | 1142 | 0..0 | 1 |
| 14 | `0x7301c000` | `1558586978cdac1790e45e402eae49e6` | 1140 | -91..0 | 3 |

`wa520` differs only in blocks 0, 6, 8, 10 and 14; the other ten blocks are
byte-identical to the default payload. In `wa520`, enabled values in bands 0 and 4 are
5 lower than the default (e.g. `58→53`, `62→57`).

### N3 release comparison

**STATIC** (archived N3 0900/1000 vendor trees) and **LIVE** (1300 pull):

| Build / source | Distinct payloads | Assignment |
|---|---:|---|
| N3 0900 static | 4 | default `02d8971c39a7bc55fab013272c79fed1`; A `00329298…` (`wa020`, `wa521`, `wa530`); B `b7032c1c…` (`wa520`); C `7f26df56…` (`za530_lite`, `za530_pro`) |
| N3 1000/1100 static OTA | 3 | default `02d8971c…`; A `00329298…`; B `b7032c1c…` (`wa520`) |
| N3 1300 static OTA | 3 | default `02d8971c…`; A `00329298…` (`universal`/`wa020`/`wa030`/`wa521`/`wa530`/`za530_lite`/`za530_pro`); B `b7032c1c…` (`wa520`) |
| N3 1000/1300 live pull | 2 | top-level/`za530_lite` normalized to A `00329298…`; B `b7032c1c…` (`wa520`) |

The live N3 1300 top-level pull is byte-identical to the 0900 Group A file; the
static 1300 OTA tree keeps `02d8971c…` at top-level and A in `za530_lite`/`za530_pro`
and the other variants (live normalization is recorded separately above). N3 `1100`
static OTA has the same three-payload layout; its live active block is untested. The
files are regulatory/variant payloads, not per-unit calibration.

### Live active-block read and write (N3 1300)

**LIVE**, 2026-12-25, volatile AP hook with the N3 1000/1300 plaintext layout:

- `read 0x73000000 0x1e000` returned 122,880 B. Bytes `0x0000..0x1cd3` equal stock
  block 0 (`00329298…`). From `0x1cd4` through `0x730023d3`, the two sub-GHz regions
  are normalized in RAM to 448 u32 records `00 00 00 9c` (`start=0, len=0, power=-100`)
  — 2 bands × 7 rows × 32 records × 4 B.
- The rest of the nominal 15-block range is not stock table data: `0x73018000`,
  `0x7301a000`, `0x7301c000` match `l1c_l1c2.bin` at offsets 0, `0x2000`, `0x4000`
  (L1C2 code); `rf_nvram` is loaded at `0x73002800` and `amt` at `0x73005000`. Only the
  active selected block at `0x73000000` is addressed by L1C/CP at runtime.
- `CMD_W32` and `CMD_W32_BATCH` (`w32batch`) wrote same-value words and read them back;
  ping remained healthy and full-block md5 was unchanged. A channel-disable test set
  all selector rows for `nf = 0xa36` in block 0 to `-100`, ran `tune 0xa36` (status 0),
  `restore` (status 0), then restored the original words byte-exactly (md5 equal to
  baseline). Basic RX tune does not depend on that table entry.
- Safety note: `CMD_READ_MEM` with length `0x1e8000` (above the safe `0x1e000` read)
  produced a bulk IN error and reset the AP hook; the radio re-enumerated stock and the
  hook was reloaded. Use reads ≤ `0x1e000`.

---

## 4. Active-block selection (CP → AP)

**STATIC** from N3 1300 AP/L1C/CP plaintext and **LIVE** confirmation:

1. CP sends message id `0x802f` with a one-byte `index` payload (`cp request change
   power table, index: %d`). On the live N3 1300 the AP log repeats
   `cp request change power table, index: 0` and AP RAM `0x20002bec` reads `0`.
2. AP receives it in the dispatcher at `0x2067c` (case `0x802f`) → handler `0x166e4`,
   which stores the index at `0x20002bec` and queues worker `0x5b90`. The worker
   requires `index < 15`, calls `0x2040c(index)` → `0x2c210(index)`, and logs
   `load pwr info device_type:(%d) result: %d`.
3. `0x2c210` issues `storage_ext_read(file=3, type=2, offset=index<<13,
   dest=0x73000000, len=0x2000)` via `0x2bd20`: the index selects the source 8 KiB
   block, always copied to `0x73000000`.
4. On success AP writes `index + 1` to byte 13 of the SBHJ `share_info` record via
   `0x2af14`. Live `/cali/sdr/nvram/share_info.bin` has byte 13 = `01` (byte 12 =
   `01`); the stock archive has byte 13 = `06`.
5. At AP boot, `0x1c1b0` reads `share_info[13] - 1` and loads that block (stock
   `share_info` would attempt index `5`). CP then overrides the selection: CP function
   `0x7003f260()` returns `5` if `*(u8*)0x61000829 == 0`, `0` if
   `*(u8*)0x7003dc58() == 1`, otherwise maps the device type to indices `0,4,6,…`.
   The live unit settles on index `0`.
6. CP's `rrm_pwr_table` full-table getter `0x7000fd38` reads CP-local `0x20000bbc`
   (scatter value `0x73000000` on N3 1300). L1C reads the same `0x73000000` base.
   No N3 1000/1300 consumer computes `0x73000000 + k*0x2000` at runtime.

---

## 5. Consumer layout

### L1C, N3 1000/1300

**STATIC**, `l1c_bllk.bin` (314,476 B, md5 `99238098df74f8905437de275448bc29`):

- `0x7102b604` is the main power lookup. It is called from L1C2 through veneer
  `0x730623aa`; callers include `0x7302ee74`, `0x730403e8`/`0x73040416`/`0x73040540`/
  `0x7304055c`/`0x7304057e`/`0x73040636`, `0x73055492`/`0x7305566a`/`0x73056442`/
  `0x73056558`. Arguments: `r0` link/context `0..1`, `r1` row selector, `r2` channel
  `nf`, `r3` mode word, plus adjustment flags/offset/output pointer on the stack.
- Row selector: `10 → row 0`; `0..8 → rows 1..9`; `9` is invalid (L1C logs/falls back
  to row 0; CP skips selector 9 and returns `-100` for bands 0–5).
- Band table at low aliases `0x49798` (starts) / `0x497aa` (counts): starts
  `1001, 2084, 2184, 2284, 2539, 2689, 30, 590`, counts
  `83, 100, 100, 255, 150, 50, 551, 401`. Bands 0–5 are 10 rows × band-width signed
  int8:

| Band | Row stride | Section offset | Rows |
|---|---:|---:|---:|
| 0 | 83 | `0x000` | 10 |
| 1 | 100 | `0x33e` | 10 |
| 2 | 100 | `0x726` | 10 |
| 3 | 255 | `0xb0e` | 10 |
| 4 | 150 | `0x1504` | 10 |
| 5 | 50 | `0x1ae0` | 10 |

- Bands 6–7 (sub-GHz) on N3 1000/1300 are **7 rows × 32 packed u32 records**
  `{start_off:12, len:12, power:s8}` at `0x1cd4` (band 6) and `0x2054` (band 7),
  row stride `0x80`; the second band starts at `0x1cd4 + 7*0x80`. This spans into
  `0x73002000..0x730023d3` at runtime (see live note above).
- If the entry is `-100`, the lookup either returns a context fallback byte or sets the
  output flag and calls `0x7102ca20`, which scans neighbor channels (+1/−1 direction)
  for the first non-sentinel entry. A second lookup `0x7102b864` exists for a compact
  per-link table at `0x733c3238 + link*0x1410` (bands 0,1,4,6,7 only).
- The older N3 0900 `l1c_bllk.bin` (322,636 B, md5 `2f5b169dbbf84897a6404b5408d639ff`)
  has the 0900 layout: one `0x73000000` literal at file offset `0x29718` / vaddr
  `0x7102951e` in `fcn.710294d8`, same bands 0–5, and sub-GHz bands as 18-byte blocks
  (`0x1cd4`/`0x1d52`, 7 rows × 3 × 6-byte range records per band).

### CP and AP

**STATIC**:

- CP BLLK is ARMv7-M Thumb (N3 0900 vector SP `0x20068300`, reset `0x5d9`), not CEVA-X.
  Its `rrm_pwr_table.c` helpers use the same band offsets/strides and selector mapping
  as L1C (`0x7003f294` for bands 0–5, `0x7003f338` for bands 6–7); `0x70035c88` builds
  per-band max arrays over selectors 0..10 and skips selector 9 for bands 0–5.
- CP applies a signed `/2` (`0x7003c1ee`) and fine-tune clamps/subtractions before
  returning power values; the exact physical unit (possibly 0.5 dB) is not proven.
  CP also builds compact per-link caches (`0x7004a028`/`0x7004bfd4`).
- AP `eirp_power_tab` is a separate 3-byte-entry IPC message parsed at `0x2aa88`
  (`eirp_power_level`, `fine_tune_min`, `fine_tune_max`), not stored in `pwr.bin`.
  AP `pwr_cfg` handlers (`0x1a084`/`0x1a1cc`, string `hd_user_eirp_pwr_cfg_push`)
  exchange it with the SDR side.
- The N3 0900 literal-pool scan finds 12 SHARERAM constants loaded by code, none in
  the table range; the two `mov.w #0x73000000` uses (`0x70003410`, `0x7001b9ac`) are
  shared-memory/MPU setup bases. AP's word `0x73000000` at 0900 file offset `0x46ba4`
  is unreferenced data.

---

## 6. Table semantics and calibration files

- **STATIC/measured** across the 9 unique stock payloads: bands 0–5 enabled values form
  channel/row masks plus power/backoff codes. Common plateaus are 25/37/43/51/62;
  values are non-monotonic across rows/channels, so they are not a single linear power
  ladder. Blocks 11–13 are zero-valued channel masks; block 14 is the same mask plus a
  per-payload trailing u16.
- Per-unit calibration is separate and loaded/overlapped in SHARERAM: `rf_nvram.bin`
  (10,336 B, md5 `87e17ead…`, loads `0x73002800`, dense calibration rows at payload
  `0x354 + band*0xb8`), `amt.bin` (428,128 B, md5 `b45fa6a1…`, loads `0x73005000`,
  sparse per-band tables in the first `0x1260`), `cp_nvram.bin` (1,120 B, md5
  `703b3861…`, loads `0x61000800`, almost all zero in vendor defaults). L1C reads
  `amt` via `0x7100e320` and `rf_nvram` via `0x7100e34e`.
- Archived vendor `amt`/`rf_nvram`/`cp_nvram` are identical across N3 0900/1300 and G3
  1400 variants; they are vendor defaults, not proof of per-unit live calibration.

---

## 7. Re-point path and what remains open

**LIVE-verified mechanics:**

- The AP hook maps `0x73000000..0x733fffff` RW through MPU region R12
  ([`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c)). The active table block is `0x2000` B;
  `CMD_W32_BATCH` accepts 64 `(address, value)` pairs per request → **32 requests per
  block**. The write guard only refuses the CP/TX release window
  (`0x50013150..0x5001315f`), not the table.
- Full-block write/restore through `w32batch` is available; `sdr/pwr_tables.py plan`
  emits the exact requests, and `write`/`lowest` produce byte-compatible containers
  (round-trip verified on 118 stock files plus both live N3 1300 pulls).

**HYPOTHESIS / open:**

1. **Radiated effect not measured.** No transmit-path measurement was made with a
   dummy load, attenuator and reference receiver. Raising a code above 62, enabling a
   sentinel or changing a row has not been shown to raise PA output; PA limits, CP
   scaling/fine-tune and L1C post-processing may clamp or reinterpret values.
2. **Stock block 0 is the highest stock profile** (max 62) among the 15 source blocks;
   switching index to another stock block is regulatory/lower-power selection, not a
   higher-power unlock. Index selection is controlled by CP (`0x7003f260`) and
   `share_info[13]`, not by a user-visible power setting.
3. **Full unlock needs more than the table:** CP/L1C policy patches (row selection,
   fine-tune subtraction, `/2` scaling, caches, L1C adjustments), TXDFE/PA/FEM/GPIO and
   CP-owned TDD/airtime remain separate blockers in [tx-path.md](tx-path.md); per-unit
   calibration lives in `cali` (`amt.bin`/`rf_nvram.bin`/`cp_nvram.bin`).
4. **Do not write blocks 1–14 in RAM:** they are overlapped at runtime by `rf_nvram`
   (`0x73002800`), `amt` (`0x73005000`) and L1C2 (`0x73018000`). Only the active block
   at `0x73000000` is safe to experiment on (still volatile RAM only).

---

## 8. Tools

[`sdr/pwr_tables.py`](../../sdr/pwr_tables.py) is stdlib-only and never touches a device:

```sh
python3 sdr/pwr_tables.py info     <pwr.bin> [...]
python3 sdr/pwr_tables.py diff     <a> <b> [--table K]
python3 sdr/pwr_tables.py variants <pwr.bin> [...]
python3 sdr/pwr_tables.py plan     <pwr.bin> --table K [--from TABLE.bin | --all-min]
python3 sdr/pwr_tables.py lowest   <pwr.bin> --table K --out TABLE.bin
python3 sdr/pwr_tables.py write    <pwr.bin> --table K --from TABLE.bin --out custom.bin
python3 sdr/pwr_tables.py selftest
```

`selftest` covers parsing, checksum validation, exact container round-trip, the
block-14 tail/trailer boundary, diff isolation, minimum-value block and the 32-request
re-point arithmetic.

### Host-only POC 2.3 gate

[`tools/field/n3_tx_poc23_gate.py`](../../tools/field/n3_tx_poc23_gate.py) is the
fail-closed host-only preflight for a future POC 2.3 table-0 RAM re-point. It never opens
a device or emits a write/TX trigger and never authorizes radiation/execution. It accepts
only `tx_poc="2.3"`, target/device/profile `n3-1300` / `e3t_zv300` / `e3t_zv300_1300`,
`dry_run=true` with `hardware_access`/`radiation`/`execute=false`, explicit approval and
RF-bench attestations (dummy load, positive attenuator, reference receiver, lowest-power
start, `no_flash_writes=true`, restore plan), and table index 0 at
`0x73000000..0x73001fff` with an exact 32-request `CMD_W32_BATCH` plan (64 pairs each,
2048 words in order; `sdr/pwr_tables.py plan` lines are accepted). It rejects blocks 1–14,
other mapped/unmapped addresses, CP/TX-release and TXDFE addresses, reordered/duplicate
requests, wrong commands/values, baseline/readback/restore md5 mismatches, and any
`_tx.bin`/`ODJI_TX_ENABLE`/`s2_ap_hook_tx`/TX-trigger claim or source token. Baseline
table md5, baseline file md5 and target payload md5 are checked against scoped readback
and byte-exact restore proof; `--pwr-file` optionally verifies a local SDRH file md5,
load base and stock table-0 md5. The backup manifest receives the same strengthened
freshness/SHA-256/target checks as the POC 2.1 gate. Tests are in
[`tools/field/tests/test_n3_tx_poc23_gate.py`](../../tools/field/tests/test_n3_tx_poc23_gate.py).

A live N3 `1300` note: sub-GHz records are normalized in RAM from `0x1cd4` through
`0x730023d3`, so the live pre-write 8 KiB readback baseline can differ from the stock file
table-0 md5; record the live baseline readback md5 for restore proof and keep the stock
file md5 separately (do not pass `--pwr-file` if the normalized baseline intentionally
differs from stock table 0). The gate remains a checklist, not RF proof: writing table 0
has not been shown to change radiated output, and no flash/other block write is allowed.

---

## 9. Related

- [`tx-path.md`](tx-path.md) — TXDFE map, guard and live blockers.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) — radio image census and L1C band table.
- [`poc-backlog.md`](poc-backlog.md) — POC 2.3 experiment entry.
- [`sparrow2-architecture.md`](sparrow2-architecture.md) — SDRH containers and boot chain.
- [`n3-sdr-baseline.md`](n3-sdr-baseline.md) — N3 1000/1300 volatile hook and radio dump.
