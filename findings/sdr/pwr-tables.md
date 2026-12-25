# Sparrow2 transmit power tables (`pwr.bin`)

[Receiver research](README.md) · [Transmit path](tx-path.md) · [Sparrow2 firmware map](sparrow2-firmware-map.md) · [Experiment queue](poc-backlog.md)

**Scope:** `pwr.bin` container format, stock variants, live read-only access on a rooted
Goggles N3 (`e3t_zv300`, build `38448`, 2026-10-19) and static consumer search.
No table writes, RF radiation or live transmit-power measurement were performed.
The companion tool is [`sdr/pwr_tables.py`](../../sdr/pwr_tables.py).

---

## 1. Summary

- **LIVE:** `/vendor/modem_firmware/sparrow2/pwr.bin` is readable from a rooted N3
  (`u:r:su:s0`) without stopping any service. The 1300-generation unit carries 123,248 B
  tables; the default file is `00329298b325e19d5d820b1c877c1616`. Only two distinct
  `pwr.bin` payloads exist across its eight variant directories: the default payload
  (`universal`, `wa020`, `wa030`, `wa521`, `wa530`, `za530_lite`, `za530_pro`, and the
  top-level hardlink to `za530_lite`) and `b7032c1cb51d33a820e0c5bc1e9b2142` (`wa520`).
- **STATIC:** `pwr.bin` is an SDRH container holding **15 tables × 8192 signed int8**
  loaded at `0x73000000 + k*0x2000`; `-100` (`0x9c`) is the disabled sentinel. The values
  are small indices (16..62 in the enabled high-power tables on the live unit), not dBm.
- **HYPOTHESIS / open:** the AP hook can write the table window through
  `CMD_W32_BATCH`, but no live re-point has been run. Whether L1C/CP/TX consumes
  rewritten bytes, which table index is active, and whether raising an entry raises
  radiated power are not established. Per-unit calibration is separate, in the `cali`
  partition (`amt.bin`, `rf_nvram.bin`, `cp_nvram.bin`).

---

## 2. Container format

**STATIC**, measured on stock N3 0900/1000/1300 and G3 1400/1600 files and on the live
N3 1300 pull. All stock `pwr.bin` files inspected have size **123,248 B** (`0x1e170`).

```text
0x000  "SDRH"  u32 0x000000fe  u32 0  u32 0x1e170          file header
0x010  "SDRH"  u32 0x22  u32 0x73000000  u32 0x1e000      section header
0x020  u32 0x0103cc55  u32 0x15  u32 0xffffffef  u32 0x140  u32 checksum
0x034  15 x record[20]:
         u32 (seq << 24) | 0x014a42  u32 load address
         u32 offset (k * 0x2000)     u32 length (0x2000)   u32 checksum
0x160  15 x 8192 bytes of signed int8 tables
+0x1e000  trailer: 16 bytes = "SDRH" + 12 zero bytes
```

- Both header checksums are XORs of the preceding words (`code ^ addr ^ off ^ len`).
  The 0x014a42 field is the low 24 bits of the record code word, not a per-table CRC.
  The header and record block are byte-identical across the stock files measured
  (md5 `b7260ac6b2bdfc49ce69bf7ec9e2997b`).
- The trailer is only `"SDRH"` plus 12 zero bytes. The two bytes immediately before it
  belong to table 14: they are `06 87` (`6`, `-121`) in the N3 0900 default file and
  `cd a5` (`-51`, `-91`) in the live N3 1300 file. There is no u16 trailer checksum.
- Table values are signed int8 with `-100` as the disabled sentinel. Sentinel density is
  about 30–45 % in tables 0–10 and 4 % in tables 11–14.

---

## 3. Live N3 1300 access

**LIVE**, 2026-12-25, `e3t_zv300` build `38448` (2026-10-19), root ADB `u:r:su:s0`.
Read-only `md5sum` and `adb pull` of `/vendor/modem_firmware/sparrow2/pwr.bin` and its
variant directories. No service was stopped and nothing was written to the unit.

| Path | md5 | Note |
|---|---|---|
| `pwr.bin` (top level) | `00329298b325e19d5d820b1c877c1616` | hardlinked to `za530_lite/pwr.bin` |
| `universal`, `wa020`, `wa030`, `wa521`, `wa530`, `za530_lite`, `za530_pro` | `00329298b325e19d5d820b1c877c1616` | same bytes as top level |
| `wa520` | `b7032c1cb51d33a820e0c5bc1e9b2142` | only other payload |

Default live file (md5 `00329298b325e19d5d820b1c877c1616`, 15 tables):

| Table | Address | md5 | Sentinel | Enabled range | Distinct |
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

`wa520` differs only in tables 0, 6, 8, 10 and 14; the other ten tables are byte-identical
to the default payload. Tables 0, 6 and 10 are identical to each other in the default
file; tables 11–13 are identical to each other.

### N3 release comparison

**STATIC** (archived N3 0900/1000 vendor trees) and **LIVE** (1300 pull):

| Build | Distinct payloads | Assignment |
|---|---:|---|
| N3 0900 / 1000 | 4 | default `02d8971c39a7bc55fab013272c79fed1`; A `00329298…` (`wa020`, `wa521`, `wa530`); B `b7032c1c…` (`wa520`); C `7f26df56…` (`za530_lite`, `za530_pro`) |
| N3 1300 live | 2 | A `00329298…` (default and all variants except `wa520`); B `b7032c1c…` (`wa520`) |

The live N3 1300 default payload is byte-identical to the 0900 Group A file; the 1300
tree reassigns `za530_lite`/`za530_pro` and the top-level default to Group A. The files
are regulatory/variant payloads, not per-unit calibration.

---

## 4. Consumer search

### L1C

**STATIC**, N3 0900 `l1c_bllk.bin` (322,636 B, md5 `2f5b169dbbf84897a6404b5408d639ff`):

- Exactly one literal reference to `0x73000000` exists in the image: the word at file
  offset `0x29718`, loaded at `0x7102951e` inside `fcn.710294d8`. No immediate encodes
  the `0x2000` table stride or the `0x1e000` area length.
- The function switches on an 8-way band index (`cmp r7, #8` plus a table branch). It
  reads signed int8 entries per band; the band start/count arrays sit at file offset
  `0x4b050` (starts `1001, 2084, 2184, 2284, 2539, 2689, 30, 590`; counts
  `83, 100, 100, 255, 150, 50, 551, 401`).
- The six 1 MHz-step bands occupy contiguous 10-row sections in each 8192-byte table,
  with row widths equal to their channel counts:

| Band | Row stride | Section offset | Rows |
|---|---:|---:|---:|
| 0 | 83 | `0x000` | 10 |
| 1 | 100 | `0x33e` | 10 |
| 2 | 100 | `0x726` | 10 |
| 3 | 255 | `0xb0e` | 10 |
| 4 | 150 | `0x1504` | 10 |
| 5 | 50 | `0x1ae0` | 10 |

The two sub-GHz bands use separate 18-byte-stride helpers (`0x1cd4`, `0x1d52`) and are
not decoded. The row selector is derived from the function's first argument; its exact
meaning and how tables 1–14 are selected are not established from this site.

### CP and AP

**STATIC**, N3 0900 `cp_bllk.bin` (431,892 B, md5 `29698ed852d46d147feb100166dec962`):

- CP BLLK is ARMv7-M Thumb (vector table SP `0x20068300`, reset `0x5d9`), not a CEVA-X
  image.
- Literal-pool scan finds 12 SHARERAM constants loaded by code, none in the
  `0x73000000..0x7301dfff` table bank. Two `mov.w #0x73000000` uses exist
  (`0x70003410`, `0x7001b9ac`): the first passes the address and region arguments to
  `0x700259cc` during memory/MPU setup; the second stores it as a base pointer in a
  56-byte object. Neither computes a `0x2000` table offset.
- Word-aligned byte hits such as `0x7001b4a8` (`0x730130b0`) and `0x70032284`
  (`0x73011184`) are Thumb opcode bytes (`strb r1,[r0,#12]`), not literal pointers; no
  literal load targets them.

AP `ap_bllk.bin` (330,212 B, md5 `2bf735095bc32df537dc399576adc7be`) has a word-aligned
`0x73000000` at file offset `0x46ba4` that is not referenced by a Thumb literal load.
The loader/selector role beyond the L1C site remains open.

---

## 5. Re-point path and what remains open

**STATIC**, from the AP hook and firmware geometry:

- The hook maps `0x73000000..0x733fffff` RW through MPU region R12
  ([`sdr/s2_ap_hook.c`](../../sdr/s2_ap_hook.c)). The table bank
  `0x73000000..0x7301dfff` lies inside that window and does not overlap the capture ring
  (`0x731d8000`), streaming ring (`0x73340000`), or `shminfo` (`0x731b6850`).
- `CMD_W32_BATCH` accepts 64 `(address, value)` pairs per request; one 8192-byte table
  is 2048 words = **32 requests**, and the full 15-table bank is **480 requests**. The
  main-branch write guard only refuses the CP/TX release window
  (`0x50013150..0x5001315f`), so the table window is not blocked.
  `python3 sdr/pwr_tables.py plan <pwr.bin> --table K` emits the exact requests.
- `write` and `lowest` produce byte-compatible SDRH containers (verified round-trip on
  all 118 stock files available offline and the two live N3 1300 pulls). `lowest` is a
  minimum-value bench choice; lower values are not proven to mean lower power.

**HYPOTHESIS / not run:** writing a modified table at `0x73000000 + k*0x2000` or staging
a modified `pwr.bin` through the LK `modem-sparrow-pwr` path. Full unlock requires at
least:

1. identify the active table index, row selector and band mapping used at runtime;
2. verify that L1C/CP reads the rewritten bytes rather than a copy or cached value;
3. measure PA output with a dummy load, attenuator and reference receiver, and check
   TXDFE per-path status;
4. account for per-unit calibration in `amt.bin`, `rf_nvram.bin` and `cp_nvram.bin`
   (the `pwr.bin` file itself is variant-wide, not per unit);
5. respect the separate transmit-path blockers in [tx-path.md](tx-path.md): CP owns
   TDD/airtime, FEM/PA GPIOs are held by `dji_sdrs_agent`, and live TX radiation has not
   been demonstrated.

No claim is made that editing `pwr.bin` unlocks full transmit power.

---

## 6. Tool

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
table-14 tail/trailer boundary, diff isolation, minimum-value table and the 32-request
re-point arithmetic.

---

## 7. Related

- [`tx-path.md`](tx-path.md) — TXDFE map, guard and live blockers.
- [`sparrow2-firmware-map.md`](sparrow2-firmware-map.md) — radio image census and L1C band table.
- [`poc-backlog.md`](poc-backlog.md) — POC 2.3 experiment entry.
- [`sparrow2-architecture.md`](sparrow2-architecture.md) — SDRH containers and boot chain.
